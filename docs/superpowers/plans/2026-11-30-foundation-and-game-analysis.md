# Foundation and Game Analysis (M0 + M1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Stand up the open-source repo (safeguards, CI, contributor docs, mirrors), start the shared C++ builder core with the first pieces the phone setup will reuse (SHA-256, PARAM.SFO parser, game-file manifest), and produce the FFXIII analysis report that sizes M2–M3.

**Architecture:** `builder/` is a C++23 static library (`ffx_builder`) plus a desktop CLI (`ffx-build`). The same library is later linked into the Android app. Python is used only for repo tooling. ps3recomp stays a pinned submodule, and its Python tools drive the M1 analysis. Nothing derived from the game is ever committed. Only hashes and summary statistics are.

**Tech Stack:** C++23 (Apple Clang / Clang 19+, NDK r28), CMake ≥ 3.20, Ninja, GoogleTest v1.17.0, Mbed TLS v3.6.2 (SHA-256 now, AES later), nlohmann/json v3.11.3, Python 3.12 + pytest, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-11-30-ffxiii-android-port-design.md`

## Global Constraints

- License: GPL-3.0-or-later for this repo. Dependencies must be GPL-3.0-compatible. **No GPL-2.0-only code (RPCS3, scetool) may be copied.**
- Never commit game files, firmware, keys other than `builder/self/keys/appldr.toml` (added in a later plan), or generated `ppu_recomp_*.cpp`/`spu_recomp_*` code.
- Blocked extensions (case-insensitive): `.bin .elf .self .sprx .prx .pup .iso .7z .rap .dkey .sfo .trp`. Max committed file size: 5 MB.
- Target title: `BLUS30416` on the case (Final Fantasy XIII, USA/Canada disc); the disc's `PARAM.SFO`/`PS3_DISC.SFB` serial is `MRTC00003`. Repo paths use `BLUS30416`; manifest `title_id` is `MRTC00003`.
- Manifest paths are relative to the disc root, use `/` separators, and are sorted byte-wise.
- Commits are signed off (DCO): `git commit -s`.
- ps3recomp is pinned at `e85647a33ce5f9391788f0e3f52ab395a7fe6a89`.

## Review Focus

1. **Paths with spaces, parentheses, commas and non-ASCII**, like the owner's own `Final Fantasy XIII (USA, Canada) (En,Fr,De,Es,It)`. Every script and CLI must handle them. *Tests: Task 4 `ManifestTest.HandlesAwkwardPaths`, Task 9 quoting check.*
2. **Multi-GB game files** must hash in bounded memory and report progress. *Test: Task 2 `Sha256Test.StreamsLargeFileInChunks`.*
3. **A truncated copy, a modified file and a missing file are different problems** and must produce different, specific verdicts. Extra files such as `.DS_Store` and macOS `._*` AppleDouble files are ignored, not errors. *Tests: Task 4 `ManifestTest.ClassifiesIssues`, `ManifestTest.IgnoresJunkFiles`.*
4. **Malformed or truncated PARAM.SFO** returns an error and never reads out of bounds. *Test: Task 3 `SfoTest.RejectsTruncatedAndOutOfRangeOffsets` (run under ASan).*
5. **Forbidden files sneaking in**: uppercase extensions, nested directories, and files force-added past `.gitignore`. *Test: Task 1 `test_catches_case_nesting_and_force_added`.*

---

## File Structure

```
.githooks/pre-commit                     runs the forbidden-file checker on staged files
.github/workflows/ci.yml                 safeguards + builder build/test (ubuntu, macos)
.github/ISSUE_TEMPLATE/{bug,compat}.yml
.github/pull_request_template.md
scripts/check_forbidden_files.py         repo safeguard (CLI + importable)
scripts/bootstrap.sh                     fetch pinned dev tools into tools/ with sha256 checks
scripts/analyze_game.sh                  local M1 analysis wrapper around ps3recomp tools
builder/CMakeLists.txt                   ffx_builder lib + ffx-build CLI + tests
builder/include/ffx/sha256.h             streaming SHA-256
builder/include/ffx/sfo.h                PARAM.SFO parser
builder/include/ffx/manifest.h           create/verify/load/save manifests
builder/src/{sha256,sfo,manifest}.cpp
builder/cli/main.cpp                     ffx-build
builder/tests/{sha256,sfo,manifest}_test.cpp
builder/tests/fixtures/make_sfo.h        builds synthetic SFO bytes in tests (no binary fixtures)
games/BLUS30416/manifest.json            hashes + sizes only (Task 10)
docs/analysis/BLUS30416-m1-report.md     summary statistics only (Tasks 10–11)
LICENSE, README.md, CONTRIBUTING.md, docs/architecture.md
tests/scripts/test_check_forbidden_files.py
```

---

### Task 1: Forbidden-file safeguard

**Files:**
- Create: `scripts/check_forbidden_files.py`, `.githooks/pre-commit`
- Test: `tests/scripts/test_check_forbidden_files.py`

**Interfaces:**
- Produces: `find_violations(paths: list[pathlib.Path], root: pathlib.Path) -> list[Violation]`, where `Violation = NamedTuple(path: str, reason: Literal["extension","size","generated"])`. CLI: `python scripts/check_forbidden_files.py [--staged | --all | PATH...]`, exit 0 when clean and 1 on violations (one `path: reason` line each). `--staged` reads `git diff --cached --name-only --diff-filter=AM`; `--all` reads `git ls-files`.

- [ ] **Step 1: Write the failing tests**

```python
def test_flags_blocked_extensions(tmp_path):        # EBOOT.BIN, data.sfo → "extension"
def test_flags_files_over_5_mb(tmp_path):           # 5*1024*1024+1 bytes → "size"; exactly 5 MiB passes
def test_flags_generated_recomp_code(tmp_path):     # ppu_recomp_012.cpp, spu_recomp_3.c → "generated"
def test_allows_normal_source(tmp_path):            # main.cpp, README.md, layout.ffxlayout → []
def test_catches_case_nesting_and_force_added(tmp_path):
    # a/b/c/Eboot.Elf, X.PuP → both flagged; in a git repo, `git add -f game/EBOOT.BIN`
    # then CLI --staged exits 1 and prints "game/EBOOT.BIN: extension"
```

- [ ] **Step 2: Run them and confirm they fail.** Run `python3 -m pytest tests/scripts -q`. Expected: FAIL with `ModuleNotFoundError`.
- [ ] **Step 3: Implement `find_violations` and the CLI.** Use the extension set and limit from Global Constraints, and the regex `^(ppu|spu)_recomp_\d+\.(c|cpp|h)$` for generated code. Write `.githooks/pre-commit` (`exec python3 scripts/check_forbidden_files.py --staged`), make it executable, and document `git config core.hooksPath .githooks`.
- [ ] **Step 4: Run the tests and confirm they pass.** Run `python3 -m pytest tests/scripts -q`. Expected: `5 passed`.
- [ ] **Step 5: Commit.** `git add scripts/check_forbidden_files.py .githooks tests/scripts && git commit -s -m "chore: add forbidden-file safeguard and pre-commit hook"`

### Task 2: Builder library skeleton + streaming SHA-256

**Files:**
- Create: `builder/CMakeLists.txt`, `builder/include/ffx/sha256.h`, `builder/src/sha256.cpp`, `builder/tests/sha256_test.cpp`

**Interfaces:**
- Produces:
  - `using Digest = std::array<std::uint8_t, 32>;`
  - `using ProgressFn = std::function<void(std::uint64_t done, std::uint64_t total)>;`
  - `std::expected<Digest, std::string> ffx::sha256_file(const std::filesystem::path&, const ProgressFn& = {});`
  - `Digest ffx::sha256_bytes(std::span<const std::byte>);`
  - `std::string ffx::to_hex(const Digest&);` and `std::optional<Digest> ffx::from_hex(std::string_view);`
  - CMake targets `ffx_builder` (static), `ffx_builder_tests`. Option `FFX_ASAN` (default OFF) adds `-fsanitize=address,undefined`.

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(Sha256Test, KnownVectors) {          // "" → e3b0c442...b855 ; "abc" → ba7816bf...15ad
TEST(Sha256Test, FileMatchesBytes)        // temp file of 3 MiB pattern == sha256_bytes
TEST(Sha256Test, StreamsLargeFileInChunks) // 64 MiB sparse temp file: progress called ≥ 64 times,
                                           // last call (done==total==64 MiB)
TEST(Sha256Test, MissingFileIsError)      // !result && error contains the path
TEST(Sha256Test, HexRoundTrip)            // from_hex(to_hex(d)) == d; from_hex("zz") == nullopt
```

- [ ] **Step 2: Run them and confirm they fail.** Run `cmake -S builder -B build/builder -G Ninja -DFFX_ASAN=ON && cmake --build build/builder`. Expected: compile error (headers missing).
- [ ] **Step 3: Implement.** Use CMake FetchContent for GoogleTest `v1.17.0` and Mbed TLS `v3.6.2` (only `mbedcrypto`, with `ENABLE_PROGRAMS=OFF ENABLE_TESTING=OFF`). Hash files in 1 MiB reads with `mbedtls_sha256_*`, never loading the whole file.
- [ ] **Step 4: Run the tests and confirm they pass.** Run `cmake --build build/builder && ctest --test-dir build/builder --output-on-failure`. Expected: `5 tests passed`, no sanitizer reports.
- [ ] **Step 5: Commit.** `git add builder && git commit -s -m "feat(builder): add library skeleton and streaming SHA-256"`

### Task 3: PARAM.SFO parser

**Files:**
- Create: `builder/include/ffx/sfo.h`, `builder/src/sfo.cpp`, `builder/tests/sfo_test.cpp`, `builder/tests/fixtures/make_sfo.h`

**Interfaces:**
- Consumes: none.
- Produces:
  - `struct ffx::Sfo { std::map<std::string, std::variant<std::string, std::uint32_t>> entries; std::optional<std::string> string(std::string_view key) const; std::optional<std::uint32_t> u32(std::string_view key) const; };`
  - `std::expected<Sfo, std::string> ffx::parse_sfo(std::span<const std::byte>);`
  - `std::expected<Sfo, std::string> ffx::read_sfo(const std::filesystem::path&);`
  - Test helper `std::vector<std::byte> make_sfo(std::vector<std::pair<std::string, std::variant<std::string,std::uint32_t>>>)`.

Format (little-endian): header `magic "\0PSF"`, `u32 version`, `u32 key_table_start`, `u32 data_table_start`, `u32 count`, then `count` 16-byte index entries `{u16 key_offset, u16 fmt, u32 len, u32 max_len, u32 data_offset}`. Formats: `0x0204` UTF-8 (NUL-terminated, strip trailing NULs), `0x0004` UTF-8 special (same handling), `0x0404` u32.

- [ ] **Step 1: Write the failing tests**

```cpp
TEST(SfoTest, ParsesStringsAndInts)  // TITLE_ID "BLUS30416", TITLE "FINAL FANTASY XIII", APP_VER "01.00",
                                      // PARENTAL_LEVEL 5 → all read back exactly
TEST(SfoTest, RejectsBadMagic)       // error contains "magic"
TEST(SfoTest, RejectsTruncatedAndOutOfRangeOffsets)
    // every prefix length 0..size-1 of a valid SFO → error, no crash;
    // data_offset pointing past end → error; key_offset past end → error
TEST(SfoTest, UnknownFormatIsSkippedNotFatal) // fmt 0x9999 entry ignored, others parsed
```

- [ ] **Step 2: Run them and confirm they fail.** Run `cmake --build build/builder`. Expected: compile error.
- [ ] **Step 3: Implement `parse_sfo` / `read_sfo`.** Bounds-check every offset and length against the span before reading.
- [ ] **Step 4: Run the tests and confirm they pass.** Run `ctest --test-dir build/builder --output-on-failure -R Sfo`. Expected: all pass under ASan.
- [ ] **Step 5: Commit.** `git add builder && git commit -s -m "feat(builder): add PARAM.SFO parser"`

### Task 4: Game-file manifest (create / verify / load / save)

**Files:**
- Create: `builder/include/ffx/manifest.h`, `builder/src/manifest.cpp`, `builder/tests/manifest_test.cpp`

**Interfaces:**
- Consumes: `ffx::sha256_file`, `ffx::to_hex/from_hex`, `ProgressFn` (Task 2); `ffx::read_sfo` (Task 3).
- Produces:
  - `struct ffx::ManifestEntry { std::string path; std::uint64_t size; Digest sha256; bool key; };`
  - `struct ffx::Manifest { int schema = 1; std::string title_id; std::vector<ManifestEntry> files; };`
  - `enum class ffx::VerifyMode { Fast, Full };` (Fast: every size plus the hashes of `key` files; Full: every hash)
  - `enum class ffx::IssueKind { Missing, SizeMismatch, HashMismatch };`
  - `struct ffx::FileIssue { std::string path; IssueKind kind; };`
  - `struct ffx::VerifyReport { std::vector<FileIssue> issues; bool ok() const; };`
  - `std::expected<Manifest, std::string> ffx::create_manifest(const std::filesystem::path& disc_root, const ProgressFn& = {});` (`title_id` from `PS3_GAME/PARAM.SFO`)
  - `VerifyReport ffx::verify_manifest(const Manifest&, const std::filesystem::path& disc_root, VerifyMode, const ProgressFn& = {});`
  - `std::string ffx::to_json(const Manifest&);` and `std::expected<Manifest, std::string> ffx::manifest_from_json(std::string_view);`
  - `bool ffx::is_key_file(std::string_view rel_path);`: true for `PS3_GAME/USRDIR/EBOOT.BIN`, `PS3_GAME/PARAM.SFO`, any `*.sprx`, and `PS3_DISC.SFB`.
  - `bool ffx::is_junk_file(std::string_view rel_path);`: true for `.DS_Store`, `._*`, `Thumbs.db`, `desktop.ini`.

JSON shape: `{"schema":1,"title_id":"BLUS30416","files":[{"path":"…","size":N,"sha256":"hex","key":true}]}`

- [ ] **Step 1: Write the failing tests** (fixture: a temp disc tree with `PS3_GAME/PARAM.SFO` from `make_sfo`, `PS3_GAME/USRDIR/EBOOT.BIN` of 4 KiB, two data files)

```cpp
TEST(ManifestTest, CreateIsSortedRelativeWithTitleId) // title_id=="BLUS30416"; paths sorted, '/' separated,
                                                     // EBOOT.BIN key==true, data files key==false
TEST(ManifestTest, JsonRoundTrip)                    // manifest_from_json(to_json(m)) == m
TEST(ManifestTest, ClassifiesIssues)                 // delete one → Missing; truncate one → SizeMismatch;
                                                     // flip a byte in EBOOT.BIN → HashMismatch in Fast;
                                                     // flip a byte in a non-key file → ok() in Fast,
                                                     // HashMismatch in Full
TEST(ManifestTest, IgnoresJunkFiles)                 // .DS_Store and ._EBOOT.BIN present → not in created
                                                     // manifest, and verify ok()
TEST(ManifestTest, HandlesAwkwardPaths)              // root "Final Fantasy XIII (USA, Canada) (En,Fr,De,Es,It)"
                                                     // and a file "USRDIR/été data.bin" → create + verify ok()
TEST(ManifestTest, MissingSfoIsError)                // create on a tree without PARAM.SFO → error mentions it
```

- [ ] **Step 2: Run them and confirm they fail.** Run `cmake --build build/builder`. Expected: compile error.
- [ ] **Step 3: Implement.** Walk with `recursive_directory_iterator`, skip junk files, and use `generic_u8string()` for relative paths. Progress counts bytes across all files. Use nlohmann/json `v3.11.3` via FetchContent.
- [ ] **Step 4: Run the tests and confirm they pass.** Run `ctest --test-dir build/builder --output-on-failure`. Expected: all pass under ASan.
- [ ] **Step 5: Commit.** `git add builder && git commit -s -m "feat(builder): add game-file manifest create/verify"`

### Task 5: `ffx-build` desktop CLI

**Files:**
- Create: `builder/cli/main.cpp`; Modify: `builder/CMakeLists.txt` (target `ffx-build`)
- Test: `builder/tests/cli_test.cmake` (CTest script tests)

**Interfaces:**
- Consumes: Tasks 2–4.
- Produces the commands:
  - `ffx-build sfo <PARAM.SFO>`: prints `KEY=value` lines, sorted.
  - `ffx-build manifest create <disc_root> -o <manifest.json>`
  - `ffx-build manifest verify <manifest.json> <disc_root> [--full]`: prints `OK` or one `<kind>: <path>` line per issue (`missing`, `size-mismatch`, `hash-mismatch`). Progress goes to stderr, at most once per second.
  - Exit codes: `0` ok, `1` verification issues, `2` usage or I/O error.

- [ ] **Step 1: Write the failing CTest cases.** These are `add_test` entries that generate the Task 4 fixture tree via a small test-only helper executable `ffx_make_fixture <dir>`, then assert: `sfo` output contains `TITLE_ID=BLUS30416`; create + verify exits 0 and prints `OK`; after truncating a file, verify exits 1 and prints `size-mismatch: PS3_GAME/USRDIR/…`; no args exits 2.
- [ ] **Step 2: Run them and confirm they fail.** Run `ctest --test-dir build/builder -R cli`. Expected: FAIL (target missing).
- [ ] **Step 3: Implement `main.cpp`.** Hand-rolled argument parsing (no dependency), routed to the Task 2–4 APIs.
- [ ] **Step 4: Run all tests and confirm they pass.** Run `ctest --test-dir build/builder --output-on-failure`. Expected: all pass.
- [ ] **Step 5: Commit.** `git add builder && git commit -s -m "feat(builder): add ffx-build CLI (sfo, manifest)"`

### Task 6: Continuous integration

**Files:**
- Create: `.github/workflows/ci.yml`

**Interfaces:**
- Consumes: Task 1 CLI, Task 2 CMake targets.
- Produces the required checks `safeguards`, `builder (ubuntu-latest)` and `builder (macos-14)`.

- [ ] **Step 1: Write the workflow.** Job `safeguards`: checkout with `submodules: false`, run `python3 scripts/check_forbidden_files.py --all` and `python3 -m pytest tests/scripts -q`. Job `builder` (matrix ubuntu-latest, macos-14): install ninja, configure with `-DFFX_ASAN=ON`, build, run ctest. Trigger on `push` and `pull_request`.
- [ ] **Step 2: Validate locally.** Run `actionlint .github/workflows/ci.yml` (`brew install actionlint`). Expected: no output.
- [ ] **Step 3: Prove the safeguard job fails on a violation.** On a scratch branch, `git add -f` an empty file `x.BIN`, run the safeguard command, and expect exit 1. Delete the scratch branch.
- [ ] **Step 4: Commit.** `git add .github/workflows/ci.yml && git commit -s -m "ci: add safeguards and builder jobs"`

### Task 7: Dev-tool bootstrap script

**Files:**
- Create: `scripts/bootstrap.sh`; Modify: `README.md` (replace the manual tool list with `scripts/bootstrap.sh`)

**Interfaces:**
- Produces: `scripts/bootstrap.sh [--check]`. It installs the Homebrew formulae `cmake ninja sdl2 ffmpeg python@3.12 glslang spirv-cross sevenzip molten-vk vulkan-loader vulkan-tools openjdk@25 actionlint`, then downloads, verifies and unpacks the pinned tools into `tools/`. It also creates `ps3recomp/.venv` from `requirements.txt`, compiles the SPU sleigh spec, and writes `tools/ghidra.sh`. `--check` only reports what is missing (exit 1 if anything is). It is idempotent: verified files that already exist are skipped. A SHA-256 mismatch deletes the file and exits 2.

Pinned downloads (URL → SHA-256):

| Tool | URL | SHA-256 |
|---|---|---|
| RPCS3 macOS arm64 | `https://github.com/RPCS3/rpcs3-binaries-mac-arm64/releases/download/build-46be76f751026674bd5dd0b0842ab9d9656c5538/rpcs3-v0.0.43-20680-46be76f7_macos_aarch64.7z` | `9bae2ee591c2cfce2a569bbc6e80ed6f59d1728b26272055f9380cd7694b93d4` |
| Ghidra 12.2 | `https://github.com/NationalSecurityAgency/ghidra/releases/download/Ghidra_12.2_build/ghidra_12.2_PUBLIC_20261016.zip` | `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67` |
| Ps3GhidraScripts 1.0115 | `https://github.com/clienthax/Ps3GhidraScripts/releases/download/1.0115/ghidra_12.2_PUBLIC_20261115_Ps3GhidraScripts.zip` | `e09375e93506d6b16437d462666e13e4a4bebd0faad3b958647c3ace7e359161` |
| AGI 3.3.3 macOS | `https://github.com/google/agi/releases/download/v3.3.3/agi-3.3.3-macos.zip` | `770c18b92e1490b05ff819eb1a41e0e2ef23fe9831b926851772f2e07035d558` |
| GhidraSPU | `git clone https://github.com/aerosoul94/GhidraSPU` @ `b85076dcecf30cf9db6ada506d69dd64972a00d7` | n/a (commit pin) |
| PS3 firmware 4.93 | Sony list: `http://fus01.ps3.update.playstation.net/update/ps3/list/us/ps3-updatelist.txt` → `PS3UPDAT.PUP` CDN URL | `158471fd834f8ea8036136b6aab43cd86c7ba73d79ca30e0af3c0fe0001cf365` (warn rather than fail if Sony publishes a newer version) |

- [ ] **Step 1: Write the script** with `set -euo pipefail`, quoting every path, and a `fetch <url> <sha256> <dest>` helper.
- [ ] **Step 2: Verify the idempotent path.** On the owner's machine, where everything is already present, run `scripts/bootstrap.sh --check`. Expected: exit 0, `all tools present`.
- [ ] **Step 3: Verify the clean path.** Run `FFX_TOOLS_DIR=$(mktemp -d) scripts/bootstrap.sh`. Expected: all downloads pass their checksums, Ghidra lists `Ps3GhidraScripts` under `Ghidra/Extensions` and `spu.sla` under `Processors/SPU`, and `tools/ghidra.sh` exists. Delete the temp dir afterwards.
- [ ] **Step 4: Commit.** `git add scripts/bootstrap.sh README.md && git commit -s -m "chore: add pinned dev-tool bootstrap"`

### Task 8: Open-source docs and templates

**Files:**
- Create: `LICENSE` (the verbatim GPL-3.0 text from `https://www.gnu.org/licenses/gpl-3.0.txt`), `CONTRIBUTING.md`, `docs/architecture.md`, `.github/ISSUE_TEMPLATE/bug.yml`, `.github/ISSUE_TEMPLATE/compat.yml`, `.github/pull_request_template.md`
- Modify: `README.md`

Content each file must carry (prose is the implementer's):
- `README.md`: the project goal; **"Unofficial fan project. Not affiliated with Square Enix or Sony."**; **"You need your own disc of the US release (BLUS-30416). Any APK that already contains the game is not from this project."**; status (pre-alpha, M0/M1); a dev quickstart (`scripts/bootstrap.sh`, `git submodule update --init`, build/test commands); mirrors (GitHub + Codeberg URLs once Task 9 exists); license.
- `CONTRIBUTING.md`: setup; `git config core.hooksPath .githooks`; DCO sign-off; the legal rules verbatim from spec §7.3 (no game data, no game-derived code, no RPCS3/GPL-2.0-only code, no download-site links); test commands; where to upstream generic fixes (ps3recomp).
- `docs/architecture.md`: newcomer version of spec §5.0–5.5, including the component map.
- Bug template fields: device, Android version, setup step or in-game location, app version, log attachment. Compatibility template: device, SoC, GPU driver, screen (cover/inner), FPS observed, issues. PR template: checklist (tests pass, DCO, "I have not added game files or game-derived code", "No code copied from GPL-2.0-only projects").

- [ ] **Step 1: Write the files.**
- [ ] **Step 2: Check them.** Run `python3 scripts/check_forbidden_files.py --all`. Expected: exit 0. Run `grep -c "GNU GENERAL PUBLIC LICENSE" LICENSE`. Expected: ≥ 1.
- [ ] **Step 3: Commit.** `git add LICENSE README.md CONTRIBUTING.md docs/architecture.md .github && git commit -s -m "docs: add license, contributor guide, architecture and templates"`

### Task 9: Publish the repo and the Codeberg mirror (owner actions)

These are outward-facing actions. **The executor must get the owner's explicit go-ahead in chat before each one.**

- [ ] **Step 1: Owner confirms** the GitHub repo name (proposal: `ffxiii-android`) and visibility (public).
- [ ] **Step 2: Create the repo and push.** Run `gh repo create <owner>/ffxiii-android --public --source . --remote origin`, then `git push -u origin main` (after this branch's work is merged to `main`).
- [ ] **Step 3: Owner creates a Codeberg account and repo.** The executor never creates accounts. Then add a push mirror: either GitHub Action `mirror.yml` using a Codeberg token stored as secret `CODEBERG_TOKEN` (the owner adds the secret), or Codeberg's pull mirror. Expected: a commit pushed to GitHub appears on Codeberg within 10 minutes.
- [ ] **Step 4: Branch protection on `main`.** Require the Task 6 checks.
- [ ] **Step 5: Update the README mirror links and commit.** `git commit -s -am "docs: add mirror links"`

### Task 10: Game analysis (local only; needs the owner's disc files)

**Files:**
- Create: `scripts/analyze_game.sh`, `games/BLUS30416/manifest.json`, `docs/analysis/BLUS30416-m1-report.md`

**Interfaces:**
- Consumes: `ffx-build` (Task 5), ps3recomp tools (`tools/ppu_loader.py`, `tools/prx_analyzer.py`, `tools/extract_spu_images.py`, the NID resolver from `docs/GAME_PORTING_GUIDE.md` Phase 3), RPCS3.
- Produces: `scripts/analyze_game.sh <disc_root> <decrypted_eboot.elf> <out_dir>`. Its outputs go to `<out_dir>` (default `game/analysis/`, which is gitignored), plus a summary printed as Markdown on stdout.

- [ ] **Step 1: Extract the disc.** Extract the owner's archive into `game/` with `7zz x` and confirm `game/PS3_GAME/PARAM.SFO` exists. If it is an ISO, extract it with `7zz x` as well, and record which kind it was in the report (it tells us whether decrypted-ISO support matters).
- [ ] **Step 2: Check the title.** Run `build/builder/ffx-build sfo game/PS3_GAME/PARAM.SFO`. Expected: `TITLE_ID=MRTC00003` (see Global Constraints). Record `APP_VER` and `VERSION`.
- [ ] **Step 3: Generate and commit the manifest.** Run `ffx-build manifest create game -o games/BLUS30416/manifest.json`, then `ffx-build manifest verify games/BLUS30416/manifest.json game --full`. Expected: `OK`. Spot-check that the file contains only paths, sizes and hashes.
- [ ] **Step 4: Decrypt the EBOOT (temporary M1 route; the on-phone decryptor comes later).** In RPCS3: File → Add Games → `game/`; Utilities → Decrypt PS3 Binaries → `game/PS3_GAME/USRDIR/EBOOT.BIN`. Expected: `EBOOT.elf` next to it. Record its SHA-256 (it becomes the post-decrypt check in spec §5.1 step 4).
- [ ] **Step 5: Write `scripts/analyze_game.sh`.** It runs, quoting every path: `ppu_loader.py` (function list, imports, TOC), `prx_analyzer.py --stubs` (module and NID coverage against `MODULE_STATUS.md`), SPU image extraction and counts, a `.sprx` list, and `strings` scans for middleware signatures (`Havok`, `Bink`, `Scaleform`, `CRI`, `PhyreEngine`, `FMOD`, `Wwise`). It prints Markdown tables of counts only.
- [ ] **Step 6: Run it** with `scripts/analyze_game.sh game game/PS3_GAME/USRDIR/EBOOT.elf game/analysis > /tmp/m1.md`. Expected: exit 0, non-empty tables.
- [ ] **Step 7: Write `docs/analysis/BLUS30416-m1-report.md`.** Include the counts (functions, code size, imports, HLE coverage %, unimplemented NIDs by module, SPU image count and sizes, middleware found, data size on disc, sprx list), the hashes from Steps 3–4, and a **difficulty assessment for M2–M3**. No disassembly, no code, no asset excerpts.
- [ ] **Step 8: Commit.** `git add scripts/analyze_game.sh games/BLUS30416/manifest.json docs/analysis && python3 scripts/check_forbidden_files.py --staged && git commit -s -m "docs: add FFXIII M1 analysis and verification manifest"`

### Task 11: RPCS3 baseline (local only)

**Files:**
- Modify: `docs/analysis/BLUS30416-m1-report.md` (new section "RPCS3 baseline")

- [ ] **Step 1: Run the game in RPCS3 with logging.** Set the log level to `All`. Play from boot through the opening battle (about 15 minutes).
- [ ] **Step 2: Record the results.** From the RPCS3 log, record the modules loaded (`cellSysmoduleLoadModule`), the 20 most frequent HLE calls, any "Unimplemented"/"TODO" lines, SPU thread and SPURS creation patterns, and FPS on this Mac. Counts and names only.
- [ ] **Step 3: Commit.** `git commit -s -am "docs: add RPCS3 baseline to M1 report"`

---

## Later plans (written when their milestone starts; they depend on M1 findings)

| Plan | Milestone | Can start in parallel with M2? |
|---|---|---|
| `…-mac-boot.md` | M2: ps3recomp pipeline → macOS build reaches the title screen | n/a |
| `…-mac-playable.md` | M3: SPU/RSX/HLE fixes until the opening hours play | n/a |
| `…-android-shell-and-spikes.md` | M4: APK hosting the runtime; spikes for in-process Clang, `dlopen` from app storage, Fold 8 compile time | Yes (spikes) |
| `…-self-decryptor.md` | M5a: clean-room SELF decryptor + keys file | **Yes**: independent, test with fSELF |
| `…-builder-port.md` | M5b: C++ port of the lifter with Python-golden tests; on-device compile | After the M4 spikes |
| `…-setup-wizard.md` | M5c: SAF import, verify (reuses Task 4), copy, state machine, UI | **Yes** |
| `…-controls.md` | M6: InputRouter, overlay, editor, dual layouts, controller remap | **Yes** (desktop-testable InputRouter first) |
| `…-perf-polish.md` | M7 | After M3 |
| `…-public-beta.md` | M8: signing, release workflow, player docs | Last |
