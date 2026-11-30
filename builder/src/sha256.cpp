#include "ffx/sha256.h"

#include <mbedtls/sha256.h>

#include <cstdio>
#include <memory>
#include <system_error>
#include <vector>

namespace ffx {
namespace {

constexpr std::size_t kChunk = 1024 * 1024;

struct Sha256Ctx {
    mbedtls_sha256_context ctx;
    Sha256Ctx() {
        mbedtls_sha256_init(&ctx);
        mbedtls_sha256_starts(&ctx, /*is224=*/0);
    }
    ~Sha256Ctx() { mbedtls_sha256_free(&ctx); }
    void update(const void* data, std::size_t len) {
        mbedtls_sha256_update(&ctx, static_cast<const unsigned char*>(data), len);
    }
    Digest finish() {
        Digest out{};
        mbedtls_sha256_finish(&ctx, out.data());
        return out;
    }
};

struct FileCloser {
    void operator()(std::FILE* f) const { std::fclose(f); }
};

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

std::expected<Digest, std::string> sha256_file(const std::filesystem::path& path,
                                               const ProgressFn& progress) {
    std::error_code ec;
    const std::uint64_t total = std::filesystem::file_size(path, ec);
    if (ec) return std::unexpected("cannot read " + path.string() + ": " + ec.message());

    std::unique_ptr<std::FILE, FileCloser> file(std::fopen(path.c_str(), "rb"));
    if (!file) return std::unexpected("cannot open " + path.string());

    Sha256Ctx sha;
    std::vector<unsigned char> buffer(kChunk);
    std::uint64_t done = 0;
    for (;;) {
        const std::size_t n = std::fread(buffer.data(), 1, buffer.size(), file.get());
        if (n > 0) {
            sha.update(buffer.data(), n);
            done += n;
            if (progress) progress(done, total);
        }
        if (n < buffer.size()) {
            if (std::ferror(file.get())) return std::unexpected("read error in " + path.string());
            break;
        }
    }
    if (done != total) {
        return std::unexpected("file changed size while hashing: " + path.string());
    }
    return sha.finish();
}

Digest sha256_bytes(std::span<const std::byte> data) {
    Sha256Ctx sha;
    sha.update(data.data(), data.size());
    return sha.finish();
}

std::string to_hex(const Digest& digest) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(digest.size() * 2);
    for (std::uint8_t b : digest) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0xF]);
    }
    return out;
}

std::optional<Digest> from_hex(std::string_view hex) {
    Digest out{};
    if (hex.size() != out.size() * 2) return std::nullopt;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int hi = hex_value(hex[2 * i]);
        const int lo = hex_value(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        out[i] = static_cast<std::uint8_t>(hi << 4 | lo);
    }
    return out;
}

}  // namespace ffx
