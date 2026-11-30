#include "ffx/manifest.h"

#include "fixtures/make_sfo.h"

#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {

void write_file(const fs::path& path, std::size_t size, int seed) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    for (std::size_t i = 0; i < size; ++i) out.put(static_cast<char>((i * 7 + seed) % 256));
}

void write_bytes(const fs::path& path, const std::vector<std::byte>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
}

void flip_byte(const fs::path& path, std::streamoff at) {
    std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
    f.seekg(at);
    char c = 0;
    f.get(c);
    f.seekp(at);
    f.put(static_cast<char>(c ^ 0x5A));
}

// A fake disc: PARAM.SFO, a 4 KiB EBOOT.BIN and two data files.
class DiscFixture : public ::testing::Test {
protected:
    fs::path root;

    void SetUp() override { make_disc("disc"); }
    void TearDown() override { fs::remove_all(base_); }

    void make_disc(const std::string& name) {
        static std::atomic<int> counter{0};
        base_ = fs::temp_directory_path() /
                ("ffx_manifest_" + std::to_string(::getpid()) + "_" + std::to_string(counter++));
        root = base_ / fs::path(reinterpret_cast<const char8_t*>(name.c_str()));
        write_bytes(root / "PS3_GAME/PARAM.SFO",
                    ffx::test::make_sfo({{"TITLE_ID", std::string("BLUS30416")}}));
        write_file(root / "PS3_GAME/USRDIR/EBOOT.BIN", 4096, 1);
        write_file(root / "PS3_GAME/USRDIR/data/a.dat", 10 * 1024, 2);
        write_file(root / "PS3_GAME/USRDIR/data/b.dat", 6 * 1024, 3);
    }

    ffx::Manifest create() {
        auto m = ffx::create_manifest(root);
        EXPECT_TRUE(m) << (m ? "" : m.error());
        return m ? *m : ffx::Manifest{};
    }

private:
    fs::path base_;
};

std::vector<std::pair<std::string, ffx::IssueKind>> issues(const ffx::VerifyReport& r) {
    std::vector<std::pair<std::string, ffx::IssueKind>> out;
    for (const auto& i : r.issues) out.emplace_back(i.path, i.kind);
    return out;
}

}  // namespace

TEST_F(DiscFixture, CreateIsSortedRelativeWithTitleId) {
    const auto m = create();
    EXPECT_EQ(m.schema, 1);
    EXPECT_EQ(m.title_id, "BLUS30416");
    ASSERT_EQ(m.files.size(), 4u);
    EXPECT_EQ(m.files[0].path, "PS3_GAME/PARAM.SFO");
    EXPECT_EQ(m.files[1].path, "PS3_GAME/USRDIR/EBOOT.BIN");
    EXPECT_EQ(m.files[2].path, "PS3_GAME/USRDIR/data/a.dat");
    EXPECT_EQ(m.files[3].path, "PS3_GAME/USRDIR/data/b.dat");
    EXPECT_TRUE(m.files[0].key);
    EXPECT_TRUE(m.files[1].key);
    EXPECT_FALSE(m.files[2].key);
    EXPECT_EQ(m.files[2].size, 10u * 1024);
}

TEST_F(DiscFixture, JsonRoundTrip) {
    const auto m = create();
    auto back = ffx::manifest_from_json(ffx::to_json(m));
    ASSERT_TRUE(back) << back.error();
    EXPECT_EQ(*back, m);
    EXPECT_FALSE(ffx::manifest_from_json("{not json"));
    EXPECT_FALSE(ffx::manifest_from_json(R"({"schema":2,"title_id":"X","files":[]})"));
}

TEST_F(DiscFixture, ClassifiesIssues) {
    const auto m = create();
    EXPECT_TRUE(ffx::verify_manifest(m, root, ffx::VerifyMode::Full).ok());

    fs::remove(root / "PS3_GAME/USRDIR/data/a.dat");
    fs::resize_file(root / "PS3_GAME/USRDIR/data/b.dat", 1000);
    flip_byte(root / "PS3_GAME/USRDIR/EBOOT.BIN", 100);

    const auto report = ffx::verify_manifest(m, root, ffx::VerifyMode::Fast);
    EXPECT_FALSE(report.ok());
    using K = ffx::IssueKind;
    EXPECT_EQ(issues(report), (std::vector<std::pair<std::string, K>>{
                                  {"PS3_GAME/USRDIR/EBOOT.BIN", K::HashMismatch},
                                  {"PS3_GAME/USRDIR/data/a.dat", K::Missing},
                                  {"PS3_GAME/USRDIR/data/b.dat", K::SizeMismatch},
                              }));
}

TEST_F(DiscFixture, NonKeyCorruptionOnlyCaughtInFullMode) {
    const auto m = create();
    flip_byte(root / "PS3_GAME/USRDIR/data/a.dat", 5);
    EXPECT_TRUE(ffx::verify_manifest(m, root, ffx::VerifyMode::Fast).ok());
    const auto full = ffx::verify_manifest(m, root, ffx::VerifyMode::Full);
    EXPECT_EQ(issues(full), (std::vector<std::pair<std::string, ffx::IssueKind>>{
                                {"PS3_GAME/USRDIR/data/a.dat", ffx::IssueKind::HashMismatch}}));
}

TEST_F(DiscFixture, IgnoresJunkFiles) {
    write_file(root / ".DS_Store", 10, 4);
    write_file(root / "PS3_GAME/USRDIR/._EBOOT.BIN", 10, 5);
    write_file(root / "PS3_GAME/Thumbs.db", 10, 6);
    const auto m = create();
    EXPECT_EQ(m.files.size(), 4u);
    EXPECT_TRUE(ffx::verify_manifest(m, root, ffx::VerifyMode::Full).ok());
}

TEST_F(DiscFixture, HandlesAwkwardPaths) {
    make_disc("Final Fantasy XIII (USA, Canada) (En,Fr,De,Es,It)");
    write_file(root / fs::path(u8"PS3_GAME/USRDIR/été data.bin"), 50, 7);
    const auto m = create();
    ASSERT_EQ(m.files.size(), 5u);
    bool found = false;
    for (const auto& f : m.files) found |= f.path == "PS3_GAME/USRDIR/été data.bin";
    EXPECT_TRUE(found);
    auto back = ffx::manifest_from_json(ffx::to_json(m));
    ASSERT_TRUE(back);
    EXPECT_TRUE(ffx::verify_manifest(*back, root, ffx::VerifyMode::Full).ok());
}

TEST_F(DiscFixture, MissingSfoIsError) {
    fs::remove(root / "PS3_GAME/PARAM.SFO");
    auto m = ffx::create_manifest(root);
    ASSERT_FALSE(m);
    EXPECT_NE(m.error().find("PARAM.SFO"), std::string::npos);
}

TEST(ManifestRules, KeyAndJunkFiles) {
    EXPECT_TRUE(ffx::is_key_file("PS3_GAME/USRDIR/EBOOT.BIN"));
    EXPECT_TRUE(ffx::is_key_file("PS3_GAME/PARAM.SFO"));
    EXPECT_TRUE(ffx::is_key_file("PS3_DISC.SFB"));
    EXPECT_TRUE(ffx::is_key_file("PS3_GAME/USRDIR/libfoo.sprx"));
    EXPECT_FALSE(ffx::is_key_file("PS3_GAME/USRDIR/data/a.dat"));
    EXPECT_TRUE(ffx::is_junk_file(".DS_Store"));
    EXPECT_TRUE(ffx::is_junk_file("PS3_GAME/._EBOOT.BIN"));
    EXPECT_TRUE(ffx::is_junk_file("x/desktop.ini"));
    EXPECT_FALSE(ffx::is_junk_file("PS3_GAME/USRDIR/EBOOT.BIN"));
}

// A manifest's paths are joined onto the player's game folder, so they must
// never be able to name anything outside it.
TEST(ManifestRules, RejectsUnsafePaths) {
    const std::string hash(64, 'a');
    auto with_path = [&](std::string_view path) {
        return R"({"schema":1,"title_id":"MRTC00003","files":[{"path":")" + std::string(path) +
               R"(","size":1,"sha256":")" + hash + R"(","key":false}]})";
    };
    for (const char* bad : {"../outside.bin", "PS3_GAME/../../outside", "/etc/passwd", "",
                            "PS3_GAME\\\\USRDIR\\\\EBOOT.BIN", "PS3_GAME//x", "./PS3_GAME/x",
                            "PS3_GAME/USRDIR/"}) {
        EXPECT_FALSE(ffx::manifest_from_json(with_path(bad))) << "accepted: " << bad;
    }
    EXPECT_TRUE(ffx::manifest_from_json(with_path("PS3_GAME/USRDIR/white_data/a b (c).bin")));

    const std::string dup = R"({"schema":1,"title_id":"X","files":[)"
                            R"({"path":"a","size":1,"sha256":")" + hash + R"(","key":false},)"
                            R"({"path":"a","size":1,"sha256":")" + hash + R"(","key":false}]})";
    EXPECT_FALSE(ffx::manifest_from_json(dup)) << "accepted a duplicate path";
}
