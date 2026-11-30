#include "ffx/sha256.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::span<const std::byte> as_bytes(std::string_view s) {
    return std::as_bytes(std::span(s.data(), s.size()));
}

fs::path temp_file(const char* name) {
    return fs::temp_directory_path() / (std::string("ffx_sha256_") + name);
}

}  // namespace

TEST(Sha256Test, KnownVectors) {
    EXPECT_EQ(ffx::to_hex(ffx::sha256_bytes(as_bytes(""))),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(ffx::to_hex(ffx::sha256_bytes(as_bytes("abc"))),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST(Sha256Test, FileMatchesBytes) {
    std::vector<std::byte> data(3 * 1024 * 1024);
    for (size_t i = 0; i < data.size(); ++i) data[i] = std::byte(i * 31 % 251);
    const auto path = temp_file("pattern");
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    }
    auto result = ffx::sha256_file(path);
    ASSERT_TRUE(result) << result.error();
    EXPECT_EQ(*result, ffx::sha256_bytes(data));
    fs::remove(path);
}

TEST(Sha256Test, StreamsLargeFileInChunks) {
    constexpr std::uint64_t kSize = 64ull * 1024 * 1024;
    const auto path = temp_file("large");
    {
        std::ofstream out(path, std::ios::binary);
    }
    fs::resize_file(path, kSize);  // sparse: no 64 MiB write needed

    int calls = 0;
    std::uint64_t last_done = 0, last_total = 0;
    auto result = ffx::sha256_file(path, [&](std::uint64_t done, std::uint64_t total) {
        ++calls;
        last_done = done;
        last_total = total;
    });
    ASSERT_TRUE(result) << result.error();
    EXPECT_GE(calls, 64);
    EXPECT_EQ(last_done, kSize);
    EXPECT_EQ(last_total, kSize);
    fs::remove(path);
}

TEST(Sha256Test, MissingFileIsError) {
    const auto path = temp_file("does_not_exist");
    auto result = ffx::sha256_file(path);
    ASSERT_FALSE(result);
    EXPECT_NE(result.error().find(path.string()), std::string::npos);
}

TEST(Sha256Test, HexRoundTrip) {
    const auto d = ffx::sha256_bytes(as_bytes("round trip"));
    auto back = ffx::from_hex(ffx::to_hex(d));
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(*back, d);
    EXPECT_FALSE(ffx::from_hex("zz").has_value());
}
