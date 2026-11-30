# FFXIII Android Port: Design

- **Date:** 2026-11-30
- **Status:** Draft for approval
- **Game:** Final Fantasy XIII, PS3, USA/Canada disc (case ID BLUS-30416; the disc itself identifies as serial `MRTC00003` in `PARAM.SFO` and `PS3_DISC.SFB`)
- **Reference device:** Samsung Galaxy Z Fold 8

---

## 1. Intent

Build a native Android port of the PS3 version of Final Fantasy XIII that anyone
who owns the game can install from GitHub and play on their own phone. The port
is built by **static recompilation**: the game's PowerPC (PPU) and SPU machine
code is translated to C++ and compiled for ARM64, running on a runtime that
reimplements the PS3's system libraries and translates the PS3 GPU (RSX) to Vulkan.

The project is **fully open source** so other people can contribute to it.

### Why it is shaped this way

- Players get a **ready-made APK** from GitHub Releases and a **guided setup**
  that walks them through adding their own game files. No computer is needed.
- The APK contains **no Square Enix code, no game assets and no prebuilt game
  binaries**. The game's code is decrypted and compiled **on the player's phone**,
  from the player's own files, during setup. This follows the current Android
  recomp model (Wind Waker HD Recomp, Link's Awakening Recomp). It also avoids
  the argument behind the November 2026 takedowns (Nintendo's recomp DMCAs,
  Take-Two/Leonida): that shipping auto-translated game code is distributing a
  derivative of the game.

---

## 2. Goals, non-goals, anti-goals

### Goals (v1)
1. FFXIII is playable start to finish on the Galaxy Z Fold 8, on both the cover
   screen and the inner screen.
2. A one-APK install with a guided setup: pick the game folder → verify → decrypt
   → build for this phone → play. It is resumable, and it explains every failure
   in plain language.
3. A fully customizable on-screen control layer.
4. Bluetooth and USB controllers are mapped automatically, with easy per-controller
   remapping.
5. A public GitHub repo, a Codeberg mirror, contributor documentation, and CI that
   runs without any game files.
6. A macOS desktop build of the same port, for fast development and debugging.

### Non-goals (v1; may come later)
- Other regions, the PSN/digital release, game updates beyond what the US disc
  needs, the Xbox 360 and PC versions.
- Enhancements (60 fps, higher internal resolution, widescreen tweaks), a mod
  loader, texture packs.
- PSN features, trophies, online.
- iOS. Android devices other than ARM64.
- Encrypted Blu-ray images that need a disc key (`.iso` + `.dkey`). v1 takes an
  extracted disc folder or a decrypted ISO (see §5.1).

### Anti-goals (this would be a failure even if it ran)
- Any release artifact that contains game code, game assets, or code compiled
  from the game. The same goes for documentation pointing people to download sites.
- Any PR that commits game files or game-derived generated code.
- Copying GPL-2.0-only code (e.g. RPCS3) into this GPL-3.0 project. The licenses
  are incompatible. RPCS3 may be used as a behavioural reference only.
- Requiring root, a custom ROM, or a computer for normal players.
- Supporting modified or leaked game files.

---

## 3. Constraints

| Area | Constraint |
|---|---|
| Legal | Players must own the game. We distribute only original code. The repo **will** contain the public PS3 decryption keys needed to decrypt the player's EBOOT on the phone. This was a deliberate choice, and the risks are in §9. |
| Licenses | Project: **GPL-3.0-or-later** (§7.1). Dependencies must be compatible: ps3recomp (MIT), SDL (zlib), LLVM/Clang (Apache-2.0 WITH LLVM-exception), glslang/SPIRV-Cross (BSD/Apache). No GPL-2.0-only code. |
| Platform | Android 13+ (API 33), arm64-v8a, Vulkan 1.3. These match the most similar recomp (Wind Waker HD) and cover the Fold 8 comfortably. |
| Hardware | The PS3 ran a 3.2 GHz PPU, 6 usable SPUs, 256 MB XDR and 256 MB VRAM. The port must hold 30 fps (the PS3 version's target) within phone thermals. |
| Storage | Game data plus the build workspace plus the compiled game library. The exact size is measured in M1. Setup checks free space before every step. |
| Upstream | ps3recomp is fast-moving (v0.20 in Nov 2026). It is pinned as a git submodule and upgraded deliberately. Generic fixes go upstream. |

---

## 4. Approaches considered

### 4.1 How the game's code reaches the player

| | Approach | Trade-off | Decision |
|---|---|---|---|
| A | Ship an APK that contains the recompiled game code. Players add only the data files. | Simplest for players and for us. The APK contains a translation of Square Enix's code, which is exactly what this month's takedowns targeted. | Rejected |
| B | Players build their own APK on a computer from their EBOOT. | Nothing of the game is distributed, but players need a computer and a long build. | Rejected |
| **C** | **Ready-made APK with runtime + builder only; the phone decrypts and compiles the game's code from the player's files during setup.** | Best player experience and the cleanest distribution. Costs real engineering: the lifter must run on Android and a compiler ships in the APK. The first setup takes minutes. | **Chosen** |

### 4.2 Who decrypts EBOOT.BIN

| | Approach | Trade-off | Decision |
|---|---|---|---|
| **1** | **The app decrypts on the phone.** | Phone-only setup. The repo and APK carry the PS3 decryption keys (the same public keys RPCS3 ships). Increases legal exposure (circumvention argument). | **Chosen by the owner** |
| 2 | The player decrypts on a computer with RPCS3 and imports `EBOOT.elf`. | No keys in the project, but players need a computer. | Rejected |

### 4.3 Overall porting technique

Hand decompilation (rewriting the game as readable source) was rejected: a
retail AAA game takes years that way. Static recompilation with ps3recomp gets
to a running game far sooner. Individual systems can still be replaced with
readable native code later where it helps performance.

---

## 5. Design

### 5.0 Component map

```
FFXIII-Android/                       (this repo, GPL-3.0)
├── ps3recomp/        submodule: runtime (HLE, RSX, SPU) + Python lifter  [upstream, MIT]
├── builder/          C++ "builder core": game-agnostic pipeline that runs on Android AND desktop
│   ├── self/         clean-room SELF/SCE decryptor (from psdevwiki docs) + keys data file
│   ├── analyze/      ELF loader, OPD function discovery, imports (port of ppu_loader.py)
│   ├── lift/         PPU/SPU → C++ (port of ppu_lifter.py / spu_lifter.py, output-identical)
│   ├── compile/      in-process Clang/LLVM driver, chunked + resumable + parallel
│   └── cli/          `ffx-build` desktop CLI using the same library
├── port/             FFXIII-specific: game patches, HLE overrides, config, boot glue
├── platform/
│   ├── desktop/      macOS (and Linux) host: window, input, audio
│   └── android/      Android app (Kotlin + Jetpack Compose UI, native host via SDL)
├── input/            InputRouter: touch overlay + controllers → virtual DualShock 3
├── tests/            unit + golden tests (no game files); opt-in local game tests
└── docs/             specs, plans, contributor guide, player guide
```

**Key structural decision:** the builder core is **one C++ library** used by both
the Android app and a desktop CLI. Every build step can be developed, tested and
diffed on the Mac, and the phone produces identical output.

### 5.1 Setup flow (Android)

```
┌ FFXIII Port ──────────────────────────┐
│ 1. Add your game                       │
│    [Choose game folder]                │
│    ✓ Final Fantasy XIII · BLUS-30416   │
│ 2. Check files        ✓ verified       │
│ 3. Copy game data     ██████░ 81%      │
│ 4. Build for this phone                │
│    ████████░░░░ 62% · ~9 min left      │
│    [Pause]   (auto-pauses if hot)      │
│ 5. ▶ Play                              │
└────────────────────────────────────────┘
```

Setup is a **persisted state machine**. Each step is idempotent and resumable
after the app is killed, the phone reboots or storage runs low:

1. **Pick game.** The Storage Access Framework folder picker, with a persistable
   URI permission. Accepted inputs:
   (a) an extracted disc folder (contains `PS3_GAME/` and `PS3_DISC.SFB`);
   (b) a decrypted (plain) ISO (read through a small ISO9660/UDF reader).
   The app reads `PS3_GAME/PARAM.SFO` and `PS3_DISC.SFB`. If the disc serial is
   not `MRTC00003` (the US disc's internal serial; `BLUS-30416` is only printed on
   the case) it says so ("This is a different game or region").
2. **Verify.** Compute the SHA-256 of `EBOOT.BIN` and compare it with the known
   retail hash. Check that the data files listed in a committed manifest
   (path, size, SHA-256) are present and match. Hashes are not copyrightable
   expression. The manifest is generated in M1 from a known-good disc. Fast mode
   checks sizes and the hashes of key files; full mode hashes everything. Errors
   are specific: wrong region, modified file, missing file, truncated copy.
3. **Copy.** Copy the game data into app-specific storage so the runtime gets
   fast POSIX random access (SAF is too slow for streaming). Check free space
   first, and resume per file.
4. **Decrypt.** The `builder/self` decryptor turns `EBOOT.BIN` (SELF) into
   `EBOOT.elf`, then checks the ELF's SHA-256 against the known value. It also
   decrypts any `.sprx` the game loads.
5. **Build.** analyze → lift (PPU + SPU) → generate HLE table → compile chunks in
   parallel → link `libffxiii_game.so` into app-private storage. Progress comes
   from the chunk count. Builds pause automatically when battery temperature
   crosses a threshold (Android thermal status API) and resume afterwards.
   Intermediate C++ is deleted once compiled. The output is stamped with the
   builder version, runtime version and ELF hash. Any mismatch after an app update
   triggers a rebuild of steps 4–5 only.
6. **Prepare shaders (optional).** Warm the Vulkan pipeline cache. Otherwise this
   happens lazily during play.
7. **Play.**

Settings later offer: re-verify, rebuild, delete game data, export or import saves.

### 5.2 On-device build (the hardest new piece)

- **Lifter port.** ps3recomp's lifter is Python. We port the stages we need
  (loader, function discovery, PPU lifter, SPU lifter, NID table generation) to
  C++ in `builder/`. Golden tests run the Python lifter and the C++ port on the
  same ELF and require byte-identical C++ output. This keeps us in lockstep with
  upstream and gives contributors an objective "done". (Embedding CPython in the
  APK was rejected: it is heavier, harder to ship, and slower.)
- **Compiler.** Clang + LLD built for Android arm64 as libraries, linked into a
  `libbuilder.so` and driven in-process (no `exec`, which Android forbids for
  files in app storage). This adds roughly 60–120 MB to the APK, to be measured.
- **Loading the result.** The runtime `dlopen`s `libffxiii_game.so` from
  app-private storage. **M4 spike must prove this works on Android 16** for an
  app targeting the current SDK. Fallback: build the code into memory and map it
  executable with `memfd` + `mmap`, the same mechanism a JIT uses.
- **Speed.** The ps3recomp lifter already emits batched `ppu_recomp_NNN.cpp`
  files. Compile them in parallel on the performance cores at `-O2`. Measure total
  time on the Fold 8 in the spike. Target: under 30 minutes. If it is far over,
  the fallback is lifting straight to LLVM IR (skipping C++ parsing). That
  fallback must still match the desktop build's behaviour.

### 5.3 Decryption

`builder/self` is a **clean-room** implementation of the SCE/SELF container
(header, metadata decryption with the app loader keys, section decrypt and
decompress), written from the public psdevwiki documentation. No RPCS3, scetool
or other GPL-2.0-only code is copied. The keys live in one data file,
`builder/self/keys/appldr.toml`, isolated so it could be removed or replaced
later without touching code. Tested against fSELF samples (no keys needed) and,
locally, against the player's own EBOOT using the known output hash.

### 5.4 Runtime on Android

- **Host.** One Activity built on SDL's Android support, with a `SurfaceView` for
  Vulkan. The Compose UI (setup, settings, overlay editor) and the in-game touch
  overlay are standard Android views layered above it.
- **Graphics.** ps3recomp's Vulkan RSX backend, brought to Android:
  Android surface/swapchain, a persistent pipeline cache, and Adreno driver
  workarounds behind feature flags. Shader translation uses ps3recomp's
  NV4097 → GLSL/SPIR-V path (glslang/SPIRV-Cross).
- **Fold support.** The swapchain is recreated on fold/unfold and rotation. The
  game renders at 16:9 and is letterboxed or pillarboxed, with optional "fill"
  later. The inner screen is close to square, so overlay buttons sit in the bars
  where possible.
- **Audio.** cellAudio → SDL audio (AAudio underneath).
- **Saves.** cellSaveData HLE writes into app-specific storage, with export/import
  as a zip.
- **Threads.** PPU threads map to host threads. SPU threads/SPURS use ps3recomp's
  SPU runtime. Thread affinity and priorities are tuned for big.LITTLE cores.

### 5.5 Controls

Every source drives one **virtual DualShock 3** that the game reads through the
cellPad HLE, so the game never knows the difference.

```
Touch overlay ─┐
SDL controller ┼─► InputRouter (native) ─► virtual DS3 state ─► cellPad HLE ─► game
Keyboard (dev) ┘          ▲
                 remap profiles + layouts (JSON)
```

**On-screen overlay**
- All DS3 inputs: both sticks, D-pad, ×○△□, L1/R1/L2/R2, L3/R3, Start, Select.
- Stick styles: **flexible** (the stick spawns where the thumb lands) or **fixed**.
  Per-stick dead zone and sensitivity.
- Editor (hold the 🎮 button): drag, resize (50–150 %), opacity, hide or show per
  button, snap to grid, reset to default.
- **Two layouts**, one per Fold screen (cover and inner), keyed by display
  configuration and swapped automatically on fold/unfold. Each has its own default.
- Save named layouts and export/import them as `.ffxlayout` JSON files to share.
  The schema is versioned.
- Haptic tap on press (strength slider, off switch).
- The overlay auto-hides when a controller connects (setting: keep visible).

**Controllers**
- SDL GameController with the community `gamecontrollerdb` for automatic mapping
  (DualSense/DS4, Xbox, Switch Pro, 8BitDo, Backbone, Kishi and others).
  Android's own key layout is the fallback for unknown pads.
- Remap screen: "Press the button you want for ×", plus sticks and triggers, with
  a test view that shows live input. Profiles are stored per controller GUID, so
  each pad remembers its own mapping.
- Rumble: cellPad actuator → SDL rumble (controller) or phone vibration (touch).
- The game shows PlayStation prompts, so the remap UI uses PlayStation icons.

**Persistence.** `layouts/*.ffxlayout` and `controllers/<guid>.json` live in
app-specific storage and are included in settings export.

### 5.6 Desktop development target

The same `port/` and `input/` code runs on macOS (Apple Silicon) via
`platform/desktop`. It uses Metal (ps3recomp's most complete Mac backend) or
Vulkan via MoltenVK, which exercises the same backend Android uses. The desktop
CLI `ffx-build` runs the identical builder pipeline. Developers and contributors
iterate here, then confirm on Android.

---

## 6. Testing strategy

- **No game files in CI, ever.** CI runs:
  - unit tests (decryptor against fSELF fixtures, ISO reader, SFO parser,
    manifest verifier, InputRouter, layout schema);
  - lifter golden tests on synthetic and homebrew PPC/SPU ELFs, comparing C++
    output against the Python lifter byte for byte;
  - Android instrumented tests on an emulator for the setup state machine,
    using a fake "game" fixture made of generated files;
  - a build of the APK.
- **Local game tests (opt-in, `FFX_GAME_DIR` set):** full pipeline on the real
  disc; boot to title screen; scripted input replays; screenshot comparisons
  against RPCS3 captures for regressions.
- **Device matrix:** Galaxy Z Fold 8 (cover and inner). Later, community-reported
  devices tracked in a compatibility table.

---

## 7. Open source and distribution

### 7.1 License
**GPL-3.0-or-later** (my call). It keeps forks of the port open, matches the norm
in the recomp scene (Unleashed Recompiled and Zelda64Recomp are GPL-3.0), and is
compatible with every planned dependency. The ps3recomp submodule keeps its own
MIT license.

### 7.2 Repository and releases
- A public GitHub repo, with a **push mirror to Codeberg from day one**. A DMCA
  notice can disable a GitHub repo and its whole fork network.
- **Releases:** an APK signed with a project release key held by the maintainer.
  Publish the APK's SHA-256 and the signing-certificate fingerprint on every
  release. Versioning is SemVer; the builder and runtime versions are stamped
  into the APK.
- **CI:** GitHub Actions builds and tests on every PR and builds the release APK
  on tags.
- **Repo safeguards:** `.gitignore` for game, firmware and generated content; a
  CI job that fails on blocked extensions (`.BIN`, `.elf`, `.self`, `.sprx`,
  `.PUP`, `.iso`), on files over 5 MB, and on generated `ppu_recomp_*.cpp`; and
  an optional pre-commit hook doing the same locally.

### 7.3 Contributor experience
- `CONTRIBUTING.md`: environment setup (a `scripts/bootstrap.sh` that fetches the
  tools this repo's README lists), build and test commands, the **legal rules**
  (no game data, no game-derived code, no RPCS3/GPL-2.0-only code, no links to
  download sites), commit sign-off (DCO), and code style.
- Issue templates (bug report with device, setup step and log; compatibility
  report) and a PR template with a legal checklist.
- Labels for good first issues: HLE stubs, Vulkan fixes, UI work.
- `docs/architecture.md` explaining §5 for newcomers.

### 7.4 Player-facing README
An unofficial fan project, not affiliated with Square Enix or Sony. Requires
your own disc of the US release. "Any APK that already contains the game is not
from this project." Includes setup steps and a supported-devices table.

---

## 8. Milestones

| # | Milestone | Done when |
|---|---|---|
| M0 | Repo and infrastructure | GitHub + Codeberg mirror, license, CI skeleton, safeguards, contributor docs |
| M1 | Game analysis | EBOOT decrypted (RPCS3 for now) and analyzed: imports vs HLE coverage, SPU programs, middleware, `.sprx` list. Hash manifest generated. RPCS3 baseline recorded. |
| M2 | Boots on Mac | ps3recomp pipeline produces a macOS build that reaches the title screen |
| M3 | Playable on Mac | The first hours of the game play correctly at full speed |
| M4 | Android shell + spikes | APK hosts the runtime. **Dev-only** loading of a desktop-built `libffxiii_game.so` (never distributed). Spikes: in-process Clang on Android, `dlopen` from app storage, compile time on the Fold 8. |
| M5 | On-device setup | SAF import, verify, copy, clean-room decrypt, C++ builder port, on-phone build: a fresh phone goes from APK to title screen |
| M6 | Controls | Overlay, editor, dual-screen layouts, controller auto-map and remap |
| M7 | Performance and polish | Stable 30 fps on the Fold 8 in demanding scenes, thermals, pipeline cache, fold transitions |
| M8 | Public beta | Signed release, player docs, compatibility table |

M2–M3 are the long pole. ps3recomp's own guide estimates "months to years" for
a complex AAA title.

---

## 9. Risks

| Risk | Impact | Mitigation |
|---|---|---|
| Crystal Tools is SPU-heavy (SPURS jobs, audio, animation) | Long M2/M3 | M1 measures it early. Lean on ps3recomp's SPU runtime and upstream fixes. |
| RSX → Vulkan maturity (ps3recomp's Vulkan backend trails D3D12) | Rendering bugs | Develop on the Mac against MoltenVK/Vulkan. Compare screenshots with RPCS3. Upstream fixes. |
| On-device compile too slow, too memory-hungry, or blocked by Android | Breaks the distribution model | M4 spikes before M5 investment. Fallbacks: LLVM-IR lifting, memfd mapping, chunk scheduling. |
| Legal: takedown (keys in repo, derivative-work arguments) | Repo or releases removed | Never ship game code or assets. Codeberg mirror. Keys isolated in one data file. Clear ownership requirement. Takedown response plan documented. |
| Phone thermals and 30 fps | Unplayable or hot | Profile on device early (M4). Optimize hot paths natively. Resolution scaling. |
| Upstream ps3recomp churn | Breakage | Pinned submodule. Deliberate upgrades with golden tests. Contribute fixes upstream. |
| Single maintainer, large scope | Stalls | Contributor-friendly docs, good-first-issue pipeline, milestone-based releases. |

---

## 10. Decided by the owner
- Native Android port of the PS3 version of FFXIII via static recompilation.
- Ready-made APK distributed on GitHub, with a GUI that guides players to provide
  their own files.
- Game code is built on the phone during setup. The APK ships no game code.
- The app decrypts EBOOT.BIN on the phone.
- Fully open source so others can contribute.
- Customizable on-screen controls and auto-mapped, remappable controllers, as
  described in §5.5.

## 11. My calls (correct any of these)
- License GPL-3.0-or-later; DCO sign-off; Codeberg mirror.
- Minimum Android 13, arm64, Vulkan 1.3.
- v1 inputs: extracted folder or decrypted ISO. Encrypted ISO + dkey later.
- Copy game data into app storage rather than streaming through SAF.
- Port the Python lifter to C++ with golden tests, rather than embed Python.
- In-process Clang/LLD, with `dlopen` and a `memfd` fallback.
- The overlay is an Android view layer above the game's Vulkan surface.
- Controller remaps stored per controller GUID. Two overlay layouts per Fold
  screen state.
- `.ffxlayout` JSON for sharing layouts.

## 12. Left to the builder
- Exact thermal thresholds, chunk sizes and parallelism.
- UI visuals (colors, typography, icons) beyond the flows above.
- Specific Adreno workarounds as they're found.
- File-level structure inside each component.
