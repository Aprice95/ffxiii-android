# FFXIII (BLUS30416 / MRTC00003): M1 Analysis Report

- **Date:** 2026-11-30
- **Source:** the owner's US/Canada disc, extracted folder
- **Tools:** ps3recomp @ `e85647a3` (`ppu_loader.py`, `extract_spu_images.py`,
  `prx_analyzer.py`, `gen_hle_nids.py`), RPCS3 0.0.43-20680 (EBOOT decryption)
- **Reproduce:** `scripts/analyze_game.sh game game/PS3_GAME/USRDIR/EBOOT.elf`

This report holds statistics, Sony API names and hashes only. No game code,
disassembly or assets.

---

## 1. Identity

| Field | Value |
|---|---|
| Case ID | BLUS-30416 |
| Disc serial (`PARAM.SFO` `TITLE_ID`, `PS3_DISC.SFB`) | `MRTC00003` |
| `APP_VER` / `VERSION` | 01.00 / 01.00 |
| `PS3_SYSTEM_VER` | 03.1500 |
| `EBOOT.BIN` SHA-256 | `4cb9c90a4aa5bb23870e0f98b4deb9e2feba79077b24ea0dd01a664750f749af` |
| Decrypted `EBOOT.elf` SHA-256 | `40e7b69a22830b737dd0018a40fec0ffbc0abf2948136a461d3979526e589076` |
| Verification manifest | `games/BLUS30416/manifest.json` (56 files) |

The decrypted-ELF hash is the post-decrypt check for spec §5.1 step 4.

## 2. Executable

| Metric | Value |
|---|---|
| Decrypted ELF size | 18,432,856 bytes |
| Executable segment | 17,157,984 bytes (~4.3 M PowerPC instructions) |
| Functions (from `.opd`) | 23,476 |
| Median function size | 56 bytes |
| Largest function span | 5,089,496 bytes (almost certainly data or a merged region, not one function) |
| Functions over 64 KiB | 7 |
| Load segments | 3 (code, data + 2.4 MB BSS, a 263 KB segment at `0x10000000`) |
| `.sprx` modules on disc | 0 (everything is in the EBOOT) |

## 3. Firmware imports vs ps3recomp coverage

**196 of 262 imported functions (75%)** already have a ps3recomp handler.

| Library | Imports | Implemented | Missing |
|---|---|---|---|
| cellSpurs | 47 | 39 | 8 |
| cellGcmSys | 36 | 33 | 3 |
| cellSail | 36 | 16 | 20 |
| sysPrxForUser | 31 | 17 | 14 |
| cellSysutil | 20 | 20 | 0 |
| sys_io | 19 | 17 | 2 |
| sys_fs | 18 | 13 | 5 |
| cellFiber | 14 | 10 | 4 |
| sceNpTrophy | 13 | 12 | 1 |
| cellAudio | 10 | 10 | 0 |
| sys_net | 9 | 1 | 8 |
| cellGame | 4 | 3 | 1 |
| cellSysmodule | 3 | 3 | 0 |
| cellSync | 1 | 1 | 0 |
| cellSysutilAvconfExt | 1 | 1 | 0 |

### What the 66 gaps are

| Group | Missing | What it means for the port |
|---|---|---|
| **Movie playback** (`cellSail`) | 20 | Player and graphics/sound adapter calls. FFXIII's 19 `.wmp` movie files go through this. **Required** for cutscenes. 9 of the 20 are unnamed NIDs. |
| **Core runtime helpers** (`sysPrxForUser`) | 14 | `sys_ppu_thread_create/exit/get_id`, spinlocks, `sys_initialize_tls`, `sys_time_get_system_time`, `sys_spu_image_close`, `sys_prx_register_library`, process-exit hooks, SPU printf. **Required to boot.** Several may already be implemented under the kernel-syscall layer and only need registering under this library. Confirm in M2. |
| **Networking** (`sys_net`) | 8 | BSD socket calls. Very likely optional (online features). Plan: stub as "offline". |
| **SPURS** (`cellSpurs`) | 8 | Trace start/stop/init/finalize (can be no-ops), the LF-queue push and detach, job-chain halt-on-error, 1 unnamed. |
| **Filesystem** (`sys_fs`) | 5 | `cellFsSdataOpen` (**required**: the game ships `.sdat` encrypted data files), `cellFsFsync`, `cellFsGetDirectoryEntries`, 2 unnamed. |
| **Fibers** (`cellFiber`) | 4 | All unnamed NIDs. Need identifying. |
| **GCM** (`cellGcmSys`) | 3 | `cellGcmInitSystemMode`, `_cellGcmInitBody`, `_cellGcmFunc15`. **Required** for graphics init. |
| **Keyboard** (`sys_io`) | 2 | `cellKbRead`, `cellKbSetLEDStatus`. Stub. |
| **Other** | 2 | `cellGame` (1 unnamed), `sceNpTrophyAbortHandle` (stub). |

**Unnamed NIDs: 16.** Identify them with ps3recomp's `nid_database.py` and
RPCS3's module tables (read for reference only, never copied).

## 4. SPU

- **20 SPU programs** are embedded in the EBOOT, 533,380 bytes total
  (1,856 B to 129,964 B each).
- SPURS is heavily used: 47 imports and 165 SPURS string matches.
- Implication: ps3recomp's SPU lifter and SPURS runtime are on the critical
  path, as the spec expected for Crystal Tools.

## 5. Middleware

No signatures found for Havok, Bink, Scaleform, CRI, PhyreEngine, FMOD, Wwise,
Edge, SpeedTree or NaturalMotion. The engine is Square Enix's in-house Crystal
Tools on top of Sony's libraries. Movies use a custom `.wmp` container played
through `cellSail`. That means no third-party black boxes to reimplement, but no
community knowledge of those formats to lean on either.

## 6. Disc contents

56 files, **43,900,573,911 bytes (~41 GiB)**, under `PS3_GAME/USRDIR/white_data/`:

| Kind | Files | Notes |
|---|---|---|
| `.bin` archives | 29 | Zone image archives and file lists |
| `.wmp` movies | 19 | One per story zone |
| `.sdat` | 2 | NPDRM "SDATA" encrypted containers (needs `cellFsSdataOpen`) |
| `.dat` | 2 | |
| other | 4 | `PARAM.SFO`, `PS3_DISC.SFB`, `ICON0.PNG`, trophy pack |

## 7. Difficulty assessment for M2–M3

**Scale: complex AAA.** 23k functions and about 17 MB of PPU code, versus
ps3recomp's guide of "10,000+ for AAA". Expect months for M2 (title screen)
and longer for M3.

Ordered by how much they block progress:

1. **Boot path:** the `sysPrxForUser` gaps, the 3 GCM init calls and
   `cellFsSdataOpen` must work before the title screen. They are small, bounded
   jobs and good first upstream contributions to ps3recomp.
2. **SPU/SPURS:** 20 SPU programs plus heavy SPURS job use. This is the largest
   unknown. Lift all 20 early and run them against RPCS3 captures.
3. **Movies:** 20 `cellSail` calls and the `.wmp` container. They're not needed
   for the title screen but are needed for M3. The FMV decode path also matters
   for phone performance.
4. **Graphics:** GCM coverage is high (33/36). The real work is RSX command
   and shader correctness, which only the M2 boot will reveal.
5. **Networking, trophies, keyboard:** stubs.

## 8. Impact on the spec

1. **On-device build size (spec §5.2, M4 spike).** About 4.3 M PPU
   instructions will lift to a very large amount of C++. The M4 spike must
   measure the lifted output size and the Mac compile time first, then
   extrapolate to the Fold 8 before we invest in the C++ builder port.
   This is now the **top technical risk** for the build-on-phone design.
2. **Game data is about 41 GiB (spec §5.1 step 3).** Copying it into app
   storage doubles the footprint while the source is still on the phone. M5
   should decide between: a copy that offers to delete the source afterwards,
   reading in place via the folder picker with a cache, or a mix (copy the
   small hot files, stream the big archives). Free-space checks become critical.
3. **No `.sprx` modules.** The decryptor in M5 only needs the EBOOT and the
   `.sdat` files (the latter at runtime).

## 9. RPCS3 baseline

One session of the opening, about 13 minutes from boot, in RPCS3 0.0.43-20680
on the owner's Mac. Boot took under a second. The log file captured Notice
level and above; the GUI's Trace setting did not reach the file, so there are
no per-call trace counts.

**FPS:** about 30 most of the time, as watched by the owner in RPCS3's window
title (not logged). That matches the 30 FPS the PS3 version targets, so a Mac
running RPCS3 already holds full speed in the opening.

### Firmware libraries RPCS3 loads (LLE)

RPCS3 runs this game with 16 of Sony's own firmware modules loaded from
`dev_flash` instead of its built-in reimplementations:

| Area | Modules |
|---|---|
| SPURS, fibers | `libsre`, `libfiber` |
| Movies | `libsail`, `libdmux`, `libdmuxpamf`, `libpamf`, `libvdec`, `libavcdec` |
| Graphics, files, input | `libgcm_sys`, `libfs`, `libio` |
| System utilities | `libsysutil`, `libsysutil_game`, `libsysutil_avconf_ext`, `libsysutil_np_trophy`, `libsysmodule` |

These overlap almost exactly with the biggest gaps in §3 (`cellSail`,
`cellSpurs`, `cellFiber`, `cellGcmSys`, `sys_fs`).

### Movies

The game reads PAMF streams (`cellPamfReader*`, 42 calls) through the demuxer
and video decoder, with `libavcdec` loaded. The `.wmp` movies are therefore
very likely H.264 (AVC) video in PAMF, which Android can decode in hardware
(MediaCodec). `cellDmux` returned `CELL_EPERM` 18 times without visible effect.

### SPU and SPURS

- 1 system SPURS instance (1 kernel) and 1 user SPURS instance with 5 kernels;
  7 SPU thread groups.
- RPCS3 compiled 7,043 SPU blocks during the session.
- 324 SPU TODOs, all one kind: reciprocal estimates (`spu_re`, `spu_rsqrte`)
  inside fused multiply-adds that RPCS3 could not pattern-match. Our SPU
  lifter must reproduce these estimate instructions exactly, or lighting and
  animation math may drift.

### Most frequent system calls (whole session)

| Call | Count |
|---|---|
| `sys_timer_usleep` | 4,774,881 |
| `_sys_lwmutex_lock` | 1,210,280 |
| `sys_mutex_lock` | 897,044 |
| `sys_mutex_unlock` | 760,993 |
| `sys_event_queue_receive` | 539,918 |
| `sys_cond_wait` | 296,881 |
| `sys_cond_signal` | 224,007 |
| `sys_cond_signal_all` | 136,054 |

The game leans very hard on locks, condition variables and short sleeps. The
runtime's versions of these must be cheap on ARM64, where every extra
microsecond is multiplied by millions.

### Errors and warnings

- 66 errors, none fatal: movie-demuxer `CELL_EPERM`s, thread/lock `ESRCH`s
  around thread exit, 3 lookups of patch-list files that are not on the disc
  (expected), and 6 RSX cache misses.
- 18,733 warnings, 93% of them SPU recompiler notes. RSX notes include 210
  fragment programs that read registers they never wrote, which our shader
  translator must handle the same way.
- 66 PPU threads created. Host CPU averaged 17% (peak 48%).

### What this changes

1. **A second way to close the §3 gaps.** Instead of reimplementing
   `cellSail`, `cellSpurs` and `cellFiber` by hand, we could recompile Sony's
   own modules from the player's firmware file, as RPCS3 does at runtime.
   That adds a setup step (the player supplies `PS3UPDAT.PUP`) and more code
   to compile on the phone, so it is a decision for M2, not made here.
2. **Movies can use hardware H.264 decoding** on the phone, which removes most
   of the FMV performance worry in §7.
3. **Lock and sleep performance** belongs in the M2 runtime work, not only in
   later optimization.

**Still to capture:** trace-level HLE call counts (needs per-module log levels
in RPCS3's config and a restart of the game) and a logged FPS trace for
heavier scenes than the opening.
