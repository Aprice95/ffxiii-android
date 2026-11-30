# Architecture

This is the newcomer's tour. The authoritative design is the
[spec](superpowers/specs/2026-11-30-ffxiii-android-port-design.md).

## The big idea

The PS3 ran FFXIII as PowerPC (PPU) and SPU machine code. Instead of emulating
that hardware at runtime, we **translate the code ahead of time** into C++,
compile it for ARM64, and run it on a runtime that reimplements the PS3's system
libraries and translates its GPU commands to Vulkan. This is static
recompilation, and the [ps3recomp](https://github.com/sp00nznet/ps3recomp)
toolkit does most of the heavy lifting.

The twist: the translation happens **on the player's phone**, from the player's
own disc files, during setup. Our APK never contains the game.

## Components

```
FFXIII-Android/
├── ps3recomp/   submodule: runtime (HLE, RSX → Vulkan/Metal, SPU) + Python lifter
├── builder/     C++ builder core: same library on Android and in the ffx-build CLI
│   ├── self/      clean-room SELF decryptor + keys data file        (planned)
│   ├── analyze/   ELF loader, function discovery, imports           (planned)
│   ├── lift/      PPU/SPU → C++, byte-identical to the Python lifter (planned)
│   ├── compile/   in-process Clang/LLVM, chunked and resumable      (planned)
│   └── today:     sha256, PARAM.SFO parser, game-file manifest, ffx-build CLI
├── port/        FFXIII-specific patches and configuration          (planned)
├── platform/    desktop (macOS) host and the Android app           (planned)
├── input/       touch overlay + controllers → virtual DualShock 3  (planned)
└── docs/
```

**Why one builder library?** Every build step can be developed and tested on a
Mac with `ffx-build`, and the phone runs exactly the same code. Golden tests
compare our C++ lifter's output with the upstream Python lifter's, byte for byte.

## Player setup flow

1. **Pick game.** Android's folder picker. `PARAM.SFO` must say `MRTC00003` (the US disc's internal serial; `BLUS-30416` is the case ID).
2. **Verify.** Sizes and SHA-256 against `games/BLUS30416/manifest.json`, with
   specific errors: missing, truncated, modified.
3. **Copy** game data into app storage for fast file access.
4. **Decrypt** `EBOOT.BIN` → `EBOOT.elf`, then check the result's hash.
5. **Build:** analyze → lift → compile in parallel → `libffxiii_game.so`. It
   pauses when the phone gets hot and resumes after restarts.
6. **Play.**

## Input

Every source (touch overlay, Bluetooth/USB controllers via SDL's controller
database, keyboard for development) feeds one virtual DualShock 3. The game
reads it through the PS3 pad library, so it never knows the difference. Touch
layouts are per Fold screen (cover and inner) and shareable as `.ffxlayout`
files. Controller remaps are stored per controller.

## Development loop

Work on the Mac first: the same port runs there with Metal or Vulkan
(MoltenVK). Compare behaviour and screenshots with RPCS3. Then confirm on Android.
