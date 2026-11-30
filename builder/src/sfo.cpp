#include "ffx/sfo.h"

#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

namespace ffx {
namespace {

// Format (little-endian), per the public PSF/SFO documentation:
//   header: magic "\0PSF", u32 version, u32 key_table_start, u32 data_table_start, u32 count
//   index:  count × {u16 key_offset, u16 fmt, u32 len, u32 max_len, u32 data_offset}
constexpr std::size_t kHeaderSize = 20;
constexpr std::size_t kIndexEntrySize = 16;
constexpr std::uint16_t kFmtUtf8Special = 0x0004;
constexpr std::uint16_t kFmtUtf8 = 0x0204;
constexpr std::uint16_t kFmtU32 = 0x0404;
constexpr std::uint64_t kMaxSfoSize = 64 * 1024;  // real SFOs are a few KiB

std::uint16_t rd16(std::span<const std::byte> d, std::size_t at) {
    return static_cast<std::uint16_t>(std::to_integer<unsigned>(d[at]) |
                                      std::to_integer<unsigned>(d[at + 1]) << 8);
}

std::uint32_t rd32(std::span<const std::byte> d, std::size_t at) {
    std::uint32_t v = 0;
    for (int i = 3; i >= 0; --i) v = v << 8 | std::to_integer<std::uint32_t>(d[at + i]);
    return v;
}

}  // namespace

std::optional<std::string> Sfo::string(std::string_view key) const {
    auto it = entries.find(key);
    if (it == entries.end()) return std::nullopt;
    if (const auto* s = std::get_if<std::string>(&it->second)) return *s;
    return std::nullopt;
}

std::optional<std::uint32_t> Sfo::u32(std::string_view key) const {
    auto it = entries.find(key);
    if (it == entries.end()) return std::nullopt;
    if (const auto* v = std::get_if<std::uint32_t>(&it->second)) return *v;
    return std::nullopt;
}

std::expected<Sfo, std::string> parse_sfo(std::span<const std::byte> d) {
    if (d.size() < kHeaderSize) return std::unexpected("SFO too small for header");
    if (d[0] != std::byte{0} || d[1] != std::byte{'P'} || d[2] != std::byte{'S'} ||
        d[3] != std::byte{'F'}) {
        return std::unexpected("SFO has bad magic (expected \\0PSF)");
    }
    const std::uint64_t key_start = rd32(d, 8);
    const std::uint64_t data_start = rd32(d, 12);
    const std::uint64_t count = rd32(d, 16);

    const std::uint64_t index_end = kHeaderSize + count * kIndexEntrySize;
    if (index_end > d.size()) return std::unexpected("SFO index runs past end of file");
    if (key_start < index_end || key_start > data_start || data_start > d.size()) {
        return std::unexpected("SFO table offsets are out of range");
    }

    Sfo sfo;
    for (std::uint64_t i = 0; i < count; ++i) {
        const std::size_t at = kHeaderSize + static_cast<std::size_t>(i) * kIndexEntrySize;
        const std::uint64_t key_off = key_start + rd16(d, at);
        const std::uint16_t fmt = rd16(d, at + 2);
        const std::uint64_t len = rd32(d, at + 4);
        const std::uint64_t max_len = rd32(d, at + 8);
        const std::uint64_t data_off = data_start + rd32(d, at + 12);

        // Key: NUL-terminated, entirely inside the key table.
        if (key_off >= data_start) return std::unexpected("SFO key offset out of range");
        std::string key;
        std::uint64_t p = key_off;
        while (p < data_start && d[p] != std::byte{0}) key.push_back(static_cast<char>(d[p++]));
        if (p >= data_start) return std::unexpected("SFO key is not terminated");

        // Data: each entry occupies max_len bytes inside the data table.
        if (len > max_len || data_off + max_len > d.size()) {
            return std::unexpected("SFO data for '" + key + "' is out of range");
        }

        switch (fmt) {
            case kFmtUtf8:
            case kFmtUtf8Special: {
                std::string value(reinterpret_cast<const char*>(d.data() + data_off),
                                  static_cast<std::size_t>(len));
                while (!value.empty() && value.back() == '\0') value.pop_back();
                sfo.entries.emplace(std::move(key), std::move(value));
                break;
            }
            case kFmtU32:
                if (len != 4) return std::unexpected("SFO integer '" + key + "' has bad length");
                sfo.entries.emplace(std::move(key), rd32(d, static_cast<std::size_t>(data_off)));
                break;
            default:
                break;  // unknown formats are skipped, not fatal
        }
    }
    return sfo;
}

std::expected<Sfo, std::string> read_sfo(const std::filesystem::path& path) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return std::unexpected("cannot read " + path.string() + ": " + ec.message());
    if (size > kMaxSfoSize) return std::unexpected(path.string() + " is too large to be a PARAM.SFO");

    std::ifstream in(path, std::ios::binary);
    if (!in) return std::unexpected("cannot open " + path.string());
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (!in) return std::unexpected("short read on " + path.string());

    auto sfo = parse_sfo(bytes);
    if (!sfo) return std::unexpected(path.string() + ": " + sfo.error());
    return sfo;
}

}  // namespace ffx
