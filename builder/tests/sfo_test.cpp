#include "ffx/sfo.h"

#include "fixtures/make_sfo.h"

#include <gtest/gtest.h>

using ffx::test::make_sfo;

namespace {

std::vector<std::byte> sample() {
    return make_sfo({
        {"APP_VER", std::string("01.00")},
        {"PARENTAL_LEVEL", std::uint32_t{5}},
        {"TITLE", std::string("FINAL FANTASY XIII")},
        {"TITLE_ID", std::string("BLUS30416")},
    });
}

}  // namespace

TEST(SfoTest, ParsesStringsAndInts) {
    const auto bytes = sample();
    auto sfo = ffx::parse_sfo(bytes);
    ASSERT_TRUE(sfo) << sfo.error();
    EXPECT_EQ(sfo->string("TITLE_ID"), "BLUS30416");
    EXPECT_EQ(sfo->string("TITLE"), "FINAL FANTASY XIII");
    EXPECT_EQ(sfo->string("APP_VER"), "01.00");
    EXPECT_EQ(sfo->u32("PARENTAL_LEVEL"), 5u);
    EXPECT_EQ(sfo->entries.size(), 4u);
    EXPECT_FALSE(sfo->string("PARENTAL_LEVEL").has_value());  // wrong type
    EXPECT_FALSE(sfo->u32("NOT_THERE").has_value());
}

TEST(SfoTest, RejectsBadMagic) {
    auto bytes = sample();
    bytes[1] = std::byte{'X'};
    auto sfo = ffx::parse_sfo(bytes);
    ASSERT_FALSE(sfo);
    EXPECT_NE(sfo.error().find("magic"), std::string::npos);
}

TEST(SfoTest, RejectsTruncatedAndOutOfRangeOffsets) {
    const auto bytes = sample();
    for (std::size_t len = 0; len < bytes.size(); ++len) {
        auto sfo = ffx::parse_sfo(std::span(bytes.data(), len));
        EXPECT_FALSE(sfo) << "prefix of length " << len << " was accepted";
    }

    using namespace ffx::test;
    auto bad_data = bytes;
    put_u32(bad_data, kSfoHeaderSize + kIndexDataOffset, 0xFFFFFF00u);
    EXPECT_FALSE(ffx::parse_sfo(bad_data));

    auto bad_key = bytes;
    put_u16(bad_key, kSfoHeaderSize + kIndexKeyOffset, 0xFFF0);
    EXPECT_FALSE(ffx::parse_sfo(bad_key));

    auto huge_count = bytes;
    put_u32(huge_count, 16, 0x7FFFFFFFu);
    EXPECT_FALSE(ffx::parse_sfo(huge_count));
}

TEST(SfoTest, UnknownFormatIsSkippedNotFatal) {
    auto bytes = sample();
    using namespace ffx::test;
    // Entry 0 is APP_VER; give it an unknown format.
    put_u16(bytes, kSfoHeaderSize + kIndexFmt, 0x9999);
    auto sfo = ffx::parse_sfo(bytes);
    ASSERT_TRUE(sfo) << sfo.error();
    EXPECT_FALSE(sfo->string("APP_VER").has_value());
    EXPECT_EQ(sfo->string("TITLE_ID"), "BLUS30416");
    EXPECT_EQ(sfo->entries.size(), 3u);
}
