#include "ffx/manifest.h"

#include "ffx/sfo.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <system_error>

namespace fs = std::filesystem;

namespace ffx {
namespace {

std::string to_utf8(const fs::path& p) {
    const std::u8string u = p.generic_u8string();
    return std::string(u.begin(), u.end());
}

fs::path from_utf8(std::string_view s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string_view basename(std::string_view rel) {
    const auto slash = rel.rfind('/');
    return slash == std::string_view::npos ? rel : rel.substr(slash + 1);
}

bool iequals(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) ==
                      std::tolower(static_cast<unsigned char>(y));
           });
}

bool iends_with(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && iequals(s.substr(s.size() - suffix.size()), suffix);
}

// Combines per-file progress into progress over the whole job.
ProgressFn offset_progress(const ProgressFn& progress, std::uint64_t base, std::uint64_t total) {
    if (!progress) return {};
    return [&progress, base, total](std::uint64_t done, std::uint64_t) { progress(base + done, total); };
}

}  // namespace

bool is_key_file(std::string_view rel) {
    return rel == "PS3_GAME/USRDIR/EBOOT.BIN" || rel == "PS3_GAME/PARAM.SFO" ||
           rel == "PS3_DISC.SFB" || iends_with(rel, ".sprx");
}

bool is_junk_file(std::string_view rel) {
    const auto name = basename(rel);
    return name == ".DS_Store" || name.starts_with("._") || iequals(name, "Thumbs.db") ||
           iequals(name, "desktop.ini");
}

std::expected<Manifest, std::string> create_manifest(const fs::path& disc_root,
                                                     const ProgressFn& progress) {
    auto sfo = read_sfo(disc_root / "PS3_GAME" / "PARAM.SFO");
    if (!sfo) return std::unexpected("not a PS3 disc folder (PS3_GAME/PARAM.SFO): " + sfo.error());
    auto title_id = sfo->string("TITLE_ID");
    if (!title_id) return std::unexpected("PS3_GAME/PARAM.SFO has no TITLE_ID");

    Manifest m;
    m.title_id = *title_id;

    std::error_code ec;
    for (fs::recursive_directory_iterator it(disc_root, ec), end; it != end; it.increment(ec)) {
        if (ec) return std::unexpected("cannot list " + to_utf8(disc_root) + ": " + ec.message());
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = to_utf8(fs::relative(it->path(), disc_root));
        if (is_junk_file(rel)) continue;
        m.files.push_back({rel, it->file_size(ec), {}, is_key_file(rel)});
        if (ec) return std::unexpected("cannot stat " + rel + ": " + ec.message());
    }
    if (ec) return std::unexpected("cannot list " + to_utf8(disc_root) + ": " + ec.message());
    std::sort(m.files.begin(), m.files.end(),
              [](const auto& a, const auto& b) { return a.path < b.path; });

    std::uint64_t total = 0;
    for (const auto& f : m.files) total += f.size;
    std::uint64_t done = 0;
    for (auto& f : m.files) {
        auto digest = sha256_file(disc_root / from_utf8(f.path), offset_progress(progress, done, total));
        if (!digest) return std::unexpected(digest.error());
        f.sha256 = *digest;
        done += f.size;
    }
    return m;
}

VerifyReport verify_manifest(const Manifest& m, const fs::path& disc_root, VerifyMode mode,
                             const ProgressFn& progress) {
    VerifyReport report;
    std::uint64_t total = 0;
    for (const auto& f : m.files) {
        if (mode == VerifyMode::Full || f.key) total += f.size;
    }

    std::uint64_t done = 0;
    for (const auto& f : m.files) {
        const fs::path path = disc_root / from_utf8(f.path);
        const bool hash_it = mode == VerifyMode::Full || f.key;
        std::error_code ec;
        const bool exists = fs::is_regular_file(path, ec);
        const std::uint64_t size = exists ? fs::file_size(path, ec) : 0;

        if (!exists || ec) {
            report.issues.push_back({f.path, IssueKind::Missing});
        } else if (size != f.size) {
            report.issues.push_back({f.path, IssueKind::SizeMismatch});
        } else if (hash_it) {
            auto digest = sha256_file(path, offset_progress(progress, done, total));
            if (!digest) {
                report.issues.push_back({f.path, IssueKind::Missing});  // unreadable
            } else if (*digest != f.sha256) {
                report.issues.push_back({f.path, IssueKind::HashMismatch});
            }
        }
        if (hash_it) done += f.size;
    }
    if (progress) progress(total, total);
    return report;
}

std::string to_json(const Manifest& m) {
    nlohmann::ordered_json files = nlohmann::ordered_json::array();
    for (const auto& f : m.files) {
        files.push_back({{"path", f.path}, {"size", f.size}, {"sha256", to_hex(f.sha256)}, {"key", f.key}});
    }
    nlohmann::ordered_json j = {{"schema", m.schema}, {"title_id", m.title_id}, {"files", files}};
    return j.dump(2) + "\n";
}

std::expected<Manifest, std::string> manifest_from_json(std::string_view text) {
    const auto j = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (j.is_discarded() || !j.is_object()) return std::unexpected("manifest is not valid JSON");
    try {
        Manifest m;
        m.schema = j.at("schema").get<int>();
        if (m.schema != 1) return std::unexpected("unsupported manifest schema " + std::to_string(m.schema));
        m.title_id = j.at("title_id").get<std::string>();
        for (const auto& f : j.at("files")) {
            ManifestEntry e;
            e.path = f.at("path").get<std::string>();
            e.size = f.at("size").get<std::uint64_t>();
            e.key = f.at("key").get<bool>();
            auto digest = from_hex(f.at("sha256").get<std::string>());
            if (!digest) return std::unexpected("bad sha256 for " + e.path);
            e.sha256 = *digest;
            m.files.push_back(std::move(e));
        }
        return m;
    } catch (const nlohmann::json::exception& e) {
        return std::unexpected(std::string("manifest is missing a field: ") + e.what());
    }
}

}  // namespace ffx
