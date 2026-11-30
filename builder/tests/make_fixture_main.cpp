// Test-only: writes a fake PS3 disc tree (no real game data) for CLI tests.
// Usage: ffx_make_fixture <dir>
#include "fixtures/make_sfo.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static void write_pattern(const fs::path& path, std::size_t size, int seed) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    for (std::size_t i = 0; i < size; ++i) out.put(static_cast<char>((i * 7 + seed) % 256));
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: ffx_make_fixture <dir>\n");
        return 2;
    }
    const fs::path root = argv[1];
    fs::remove_all(root);
    const auto sfo = ffx::test::make_sfo({
        {"APP_VER", std::string("01.00")},
        {"TITLE", std::string("FINAL FANTASY XIII")},
        {"TITLE_ID", std::string("BLUS30416")},
    });
    fs::create_directories(root / "PS3_GAME");
    std::ofstream(root / "PS3_GAME/PARAM.SFO", std::ios::binary)
        .write(reinterpret_cast<const char*>(sfo.data()), std::streamsize(sfo.size()));
    write_pattern(root / "PS3_GAME/USRDIR/EBOOT.BIN", 4096, 1);
    write_pattern(root / "PS3_GAME/USRDIR/data/a.dat", 10 * 1024, 2);
    write_pattern(root / "PS3_GAME/USRDIR/data/b.dat", 6 * 1024, 3);
    return 0;
}
