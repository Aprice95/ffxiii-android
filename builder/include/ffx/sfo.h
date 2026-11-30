// PARAM.SFO parser: reads a PS3 disc's metadata (title ID, version, ...).
// Every offset is bounds-checked; malformed input returns an error, never UB.
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace ffx {

struct Sfo {
    std::map<std::string, std::variant<std::string, std::uint32_t>, std::less<>> entries;

    std::optional<std::string> string(std::string_view key) const;
    std::optional<std::uint32_t> u32(std::string_view key) const;
};

std::expected<Sfo, std::string> parse_sfo(std::span<const std::byte> data);
std::expected<Sfo, std::string> read_sfo(const std::filesystem::path& path);

}  // namespace ffx
