# FFXIII → Android (static recompilation)

Goal: a native Android ARM64 port of Final Fantasy XIII (PS3, USA — BLUS-30416),
built by statically recompiling the PS3 executable with ps3recomp, getting it
running on macOS first, then adding an Android (NDK + SDL + Vulkan) target.
Test device: Samsung Galaxy Z Fold 8.

## Layout

| Path | What |
|---|---|
| `game/` | Put the extracted game here (`game/PS3_GAME/...`, `PS3_DISC.SFB`). Never commit or redistribute. |
| `firmware/PS3UPDAT.PUP` | Sony PS3 system software 4.93, from Sony's official update server. Already installed into RPCS3. |
| `ps3recomp/` | Recompiler + runtime (MIT). Python venv at `ps3recomp/.venv`, runtime built in `ps3recomp/build`. |
| `tools/rpcs3/RPCS3.app` | RPCS3 (macOS arm64 build 0.0.43-20680). Used to decrypt the EBOOT and as the behaviour reference. |
| `tools/ghidra.sh` | Launches Ghidra 12.2 with JDK 25 (Ghidra 12.2 needs Java 25; the system default is 21). |
| `tools/ghidra_12.2_PUBLIC/` | Ghidra, with the **Ps3GhidraScripts** extension (PS3 ELF + syscall/NID naming) and the **SPU** processor module (from GhidraSPU, compiled). |
| `tools/agi/AGI.app` | Android GPU Inspector 3.3.3, for Vulkan frame captures on the Fold. |
| `tools/_dl/` | Original downloaded archives (safe to delete). |

## Installed via Homebrew
cmake, ninja, sdl2, ffmpeg, python@3.12, glslang, spirv-cross, sevenzip,
molten-vk, vulkan-loader, vulkan-tools, openjdk@25.

## Already on this Mac
Xcode + Apple Clang, Android Studio, Android SDK (platforms 34–36.1, build-tools
up to 37), NDK 28.2.13676358, SDK licences already accepted, adb.

## Next steps
1. Extract the game into `game/` once the download finishes.
2. Open RPCS3 → File → Add Games → `game/`, and confirm it boots (baseline).
3. RPCS3 → Utilities → Decrypt PS3 Binaries → `game/PS3_GAME/USRDIR/EBOOT.BIN`
   → produces `EBOOT.elf`.
4. Load `EBOOT.elf` in Ghidra (`tools/ghidra.sh`), run *AnalyzePs3Binary*, auto
   analysis, then *DefinePs3Syscalls*. Survey the imports (which cell* libraries),
   SPU/SPURS usage and middleware.
5. Run the ps3recomp pipeline (see `ps3recomp/docs/GETTING_STARTED.md` and
   `GAME_PORTING_GUIDE.md`) and boot on macOS with `ps3recomp_boot_smoke`.
6. Add the Android target (NDK toolchain, SDL2 for Android, Vulkan RSX backend).

## Handy commands
```bash
source ps3recomp/.venv/bin/activate
tools/ghidra.sh
open tools/rpcs3/RPCS3.app
```
