// ffx-build: desktop front end for the builder core (spec §5.0).
//
//   ffx-build sfo <PARAM.SFO>
//   ffx-build manifest create <disc_root> -o <manifest.json>
//   ffx-build manifest verify <manifest.json> <disc_root> [--full]
//
// Exit codes: 0 ok, 1 verification issues, 2 usage or I/O error.
#include "ffx/manifest.h"
#include "ffx/sfo.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int kOk = 0;
constexpr int kIssues = 1;
constexpr int kError = 2;

int usage() {
    std::fputs(
        "usage:\n"
        "  ffx-build sfo <PARAM.SFO>\n"
        "  ffx-build manifest create <disc_root> -o <manifest.json>\n"
        "  ffx-build manifest verify <manifest.json> <disc_root> [--full]\n",
        stderr);
    return kError;
}

int fail(const std::string& message) {
    std::fprintf(stderr, "error: %s\n", message.c_str());
    return kError;
}

fs::path utf8_path(std::string_view s) { return fs::path(std::u8string(s.begin(), s.end())); }

// Progress to stderr, at most once per second, plus a final line.
ffx::ProgressFn stderr_progress(const char* label) {
    auto last = std::make_shared<std::chrono::steady_clock::time_point>();
    return [label, last](std::uint64_t done, std::uint64_t total) {
        const auto now = std::chrono::steady_clock::now();
        if (done != total && now - *last < std::chrono::seconds(1)) return;
        *last = now;
        const double pct = total ? 100.0 * double(done) / double(total) : 100.0;
        std::fprintf(stderr, "%s: %5.1f%% (%llu / %llu MiB)\n", label, pct,
                     static_cast<unsigned long long>(done >> 20),
                     static_cast<unsigned long long>(total >> 20));
    };
}

const char* issue_name(ffx::IssueKind kind) {
    switch (kind) {
        case ffx::IssueKind::Missing: return "missing";
        case ffx::IssueKind::SizeMismatch: return "size-mismatch";
        case ffx::IssueKind::HashMismatch: return "hash-mismatch";
    }
    return "unknown";
}

int cmd_sfo(const std::vector<std::string_view>& args) {
    if (args.size() != 1) return usage();
    auto sfo = ffx::read_sfo(utf8_path(args[0]));
    if (!sfo) return fail(sfo.error());
    for (const auto& [key, value] : sfo->entries) {  // std::map: already sorted
        if (const auto* s = std::get_if<std::string>(&value)) {
            std::printf("%s=%s\n", key.c_str(), s->c_str());
        } else {
            std::printf("%s=%u\n", key.c_str(), std::get<std::uint32_t>(value));
        }
    }
    return kOk;
}

int cmd_manifest_create(const std::vector<std::string_view>& args) {
    if (args.size() != 3 || args[1] != "-o") return usage();
    auto manifest = ffx::create_manifest(utf8_path(args[0]), stderr_progress("hashing"));
    if (!manifest) return fail(manifest.error());
    std::ofstream out(utf8_path(args[2]), std::ios::binary);
    out << ffx::to_json(*manifest);
    if (!out) return fail("cannot write " + std::string(args[2]));
    std::fprintf(stderr, "wrote %zu files for %s\n", manifest->files.size(), manifest->title_id.c_str());
    return kOk;
}

int cmd_manifest_verify(const std::vector<std::string_view>& args) {
    if (args.size() < 2 || args.size() > 3) return usage();
    const bool full = args.size() == 3;
    if (full && args[2] != "--full") return usage();

    std::ifstream in(utf8_path(args[0]), std::ios::binary);
    if (!in) return fail("cannot read " + std::string(args[0]));
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto manifest = ffx::manifest_from_json(text);
    if (!manifest) return fail(manifest.error());

    const auto report = ffx::verify_manifest(*manifest, utf8_path(args[1]),
                                             full ? ffx::VerifyMode::Full : ffx::VerifyMode::Fast,
                                             stderr_progress("verifying"));
    if (report.ok()) {
        std::puts("OK");
        return kOk;
    }
    for (const auto& issue : report.issues) {
        std::printf("%s: %s\n", issue_name(issue.kind), issue.path.c_str());
    }
    return kIssues;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args(argv + 1, argv + argc);
    if (args.empty()) return usage();
    const auto cmd = args.front();
    const std::vector<std::string_view> rest(args.begin() + 1, args.end());

    if (cmd == "sfo") return cmd_sfo(rest);
    if (cmd == "manifest" && !rest.empty()) {
        const std::vector<std::string_view> sub(rest.begin() + 1, rest.end());
        if (rest.front() == "create") return cmd_manifest_create(sub);
        if (rest.front() == "verify") return cmd_manifest_verify(sub);
    }
    return usage();
}
