// Game-file manifest: the list of a retail disc's files with sizes and SHA-256
// hashes, used to verify a player's copy (spec §5.1 step 2). Contains no game
// data, only hashes.
#pragma once

#include "ffx/sha256.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ffx {

struct ManifestEntry {
    std::string path;  // relative to the disc root, '/' separators, UTF-8
    std::uint64_t size = 0;
    Digest sha256{};
    bool key = false;  // hashed even in VerifyMode::Fast
    bool operator==(const ManifestEntry&) const = default;
};

struct Manifest {
    int schema = 1;
    std::string title_id;
    std::vector<ManifestEntry> files;  // sorted byte-wise by path
    bool operator==(const Manifest&) const = default;
};

enum class VerifyMode { Fast, Full };  // Fast: all sizes + key-file hashes. Full: all hashes.
enum class IssueKind { Missing, SizeMismatch, HashMismatch };

struct FileIssue {
    std::string path;
    IssueKind kind;
};

struct VerifyReport {
    std::vector<FileIssue> issues;  // in manifest (path) order
    bool ok() const { return issues.empty(); }
};

// Title ID comes from PS3_GAME/PARAM.SFO, which must exist.
std::expected<Manifest, std::string> create_manifest(const std::filesystem::path& disc_root,
                                                     const ProgressFn& progress = {});

VerifyReport verify_manifest(const Manifest& manifest, const std::filesystem::path& disc_root,
                             VerifyMode mode, const ProgressFn& progress = {});

std::string to_json(const Manifest& manifest);
std::expected<Manifest, std::string> manifest_from_json(std::string_view json);

// EBOOT.BIN, PARAM.SFO, PS3_DISC.SFB and any .sprx.
bool is_key_file(std::string_view rel_path);
// .DS_Store, ._* (AppleDouble), Thumbs.db, desktop.ini: never part of a disc.
bool is_junk_file(std::string_view rel_path);

}  // namespace ffx
