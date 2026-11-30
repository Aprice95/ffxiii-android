// Streaming SHA-256 for verifying game files (spec §5.1 step 2).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ffx {

using Digest = std::array<std::uint8_t, 32>;

// Called as work advances: bytes done so far and total bytes.
using ProgressFn = std::function<void(std::uint64_t done, std::uint64_t total)>;

// Hashes a file in 1 MiB reads, so multi-GB files use bounded memory.
std::expected<Digest, std::string> sha256_file(const std::filesystem::path& path,
                                               const ProgressFn& progress = {});

Digest sha256_bytes(std::span<const std::byte> data);

// Lowercase hex, 64 characters.
std::string to_hex(const Digest& digest);

// Accepts 64 hex characters (either case); anything else is nullopt.
std::optional<Digest> from_hex(std::string_view hex);

}  // namespace ffx
