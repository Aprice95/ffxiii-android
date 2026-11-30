// Test-only: builds PARAM.SFO bytes in memory so no binary fixtures are committed.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace ffx::test {

using SfoValue = std::variant<std::string, std::uint32_t>;

// Layout constants, exposed so tests can corrupt specific fields.
inline constexpr std::size_t kSfoHeaderSize = 20;
inline constexpr std::size_t kSfoIndexEntrySize = 16;
inline constexpr std::size_t kIndexKeyOffset = 0;   // u16
inline constexpr std::size_t kIndexFmt = 2;         // u16
inline constexpr std::size_t kIndexDataOffset = 12; // u32

inline void put_u16(std::vector<std::byte>& b, std::size_t at, std::uint16_t v) {
    b[at] = std::byte(v & 0xFF);
    b[at + 1] = std::byte(v >> 8);
}

inline void put_u32(std::vector<std::byte>& b, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b[at + i] = std::byte((v >> (8 * i)) & 0xFF);
}

inline std::size_t align4(std::size_t n) { return (n + 3) & ~std::size_t(3); }

inline std::vector<std::byte> make_sfo(
    const std::vector<std::pair<std::string, SfoValue>>& entries) {
    const std::size_t index_end = kSfoHeaderSize + entries.size() * kSfoIndexEntrySize;

    std::vector<std::byte> keys;
    std::vector<std::byte> data;
    std::vector<std::byte> index(entries.size() * kSfoIndexEntrySize);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& [key, value] = entries[i];
        const std::size_t at = i * kSfoIndexEntrySize;
        put_u16(index, at + kIndexKeyOffset, std::uint16_t(keys.size()));
        for (char c : key) keys.push_back(std::byte(c));
        keys.push_back(std::byte{0});

        std::uint32_t len, max_len;
        const std::size_t data_offset = data.size();
        if (const auto* s = std::get_if<std::string>(&value)) {
            put_u16(index, at + kIndexFmt, 0x0204);
            len = std::uint32_t(s->size() + 1);
            max_len = std::uint32_t(align4(len));
            for (char c : *s) data.push_back(std::byte(c));
            data.resize(data_offset + max_len, std::byte{0});
        } else {
            put_u16(index, at + kIndexFmt, 0x0404);
            len = max_len = 4;
            data.resize(data_offset + 4);
            put_u32(data, data_offset, std::get<std::uint32_t>(value));
        }
        put_u32(index, at + 4, len);
        put_u32(index, at + 8, max_len);
        put_u32(index, at + kIndexDataOffset, std::uint32_t(data_offset));
    }
    keys.resize(align4(keys.size()), std::byte{0});

    const std::size_t key_table_start = index_end;
    const std::size_t data_table_start = key_table_start + keys.size();

    std::vector<std::byte> out(kSfoHeaderSize);
    out[0] = std::byte{0};
    out[1] = std::byte{'P'};
    out[2] = std::byte{'S'};
    out[3] = std::byte{'F'};
    put_u32(out, 4, 0x00000101);
    put_u32(out, 8, std::uint32_t(key_table_start));
    put_u32(out, 12, std::uint32_t(data_table_start));
    put_u32(out, 16, std::uint32_t(entries.size()));
    out.insert(out.end(), index.begin(), index.end());
    out.insert(out.end(), keys.begin(), keys.end());
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

}  // namespace ffx::test
