# FFXIII Android Port

A native Android port of the PlayStation 3 version of **Final Fantasy XIII**,
built by statically recompiling the game's code for ARM64 phones.

> **Unofficial fan project. Not affiliated with Square Enix or Sony.**
>
> **You need your own disc of the US release (BLUS-30416).** This project ships
> no game code, no game assets and no prebuilt game binaries. During setup the
> app decrypts and compiles the game's code on *your* phone, from *your* files.
> Any APK that already contains the game is not from this project.

## Status

**Pre-alpha.** Nothing is playable yet. We are at milestones M0–M1: repository
infrastructure and analysis of the game. See the
[design spec](docs/superpowers/specs/2026-11-30-ffxiii-android-port-design.md)
for the full plan and [docs/architecture.md](docs/architecture.md) for how the
pieces fit together.

## How it will work (for players)

1. Install the APK from GitHub Releases. Check its SHA-256 against the release notes.
2. Choose your game folder. The app checks that it is an unmodified US disc.
3. The app copies the game data, then decrypts and builds the game's code for
   your phone (once, a few minutes).
4. Play with a controller or fully customizable touch controls.

Target devices: Android 13+, 64-bit, Vulkan 1.3. Reference device: Galaxy Z Fold 8.

## For developers

```bash
git clone --recurse-submodules <this repo>
cd ffxiii-android
git config core.hooksPath .githooks   # blocks game files from being committed
scripts/bootstrap.sh                  # installs pinned tools, verified by SHA-256
scripts/bootstrap.sh --check          # report anything missing
```

`bootstrap.sh` installs the Homebrew packages (cmake, ninja, sdl2, ffmpeg,
python@3.12, glslang, spirv-cross, sevenzip, molten-vk, vulkan-loader,
vulkan-tools, openjdk@25, actionlint), plus the pinned RPCS3, Ghidra (with PS3
scripts and the SPU module), Android GPU Inspector and PS3 firmware, and the
ps3recomp Python venv.

### Build and test the builder core

```bash
cmake -S builder -B build/builder -G Ninja -DFFX_ASAN=ON
cmake --build build/builder
ctest --test-dir build/builder --output-on-failure
python3 -m pytest tests/scripts -q
```

### Layout

| Path | What |
|---|---|
| `builder/` | C++ builder core shared by the Android app and the `ffx-build` desktop CLI |
| `ps3recomp/` | Submodule: the recompiler and runtime ([sp00nznet/ps3recomp](https://github.com/sp00nznet/ps3recomp), MIT) |
| `scripts/` | Repo tooling: forbidden-file safeguard, bootstrap |
| `games/BLUS30416/` | Verification manifest: file sizes and hashes only |
| `docs/` | Design spec, plans, architecture, analysis reports |
| `game/`, `firmware/`, `tools/` | Local only, git-ignored: your disc files, Sony firmware, downloaded tools |

Read [CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request. It
includes the legal rules every contribution must follow.

## Mirrors

- GitHub (primary): https://github.com/Aprice95/ffxiii-android
- Codeberg: _to be added_

## License

[GPL-3.0-or-later](LICENSE). The ps3recomp submodule keeps its own MIT license.
