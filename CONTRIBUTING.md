# Contributing

Thanks for helping. This project only works if it stays legally clean, so please
read the rules below before writing any code.

## The legal rules (non-negotiable)

1. **No game data.** Never commit anything from the disc: EBOOT, `.sprx`,
   PARAM.SFO, textures, audio, video, scripts, or excerpts of any of them. This
   includes screenshots of disassembly or data dumps in issues and PRs.
2. **No game-derived code.** Never commit recompiled output
   (`ppu_recomp_*.cpp`, `spu_recomp_*`), decompiled functions, or code
   transcribed from the game's disassembly. Fixes go in the runtime, the
   builder, or `port/` patches written in your own words.
3. **No GPL-2.0-only code.** RPCS3 and scetool are GPL-2.0-only, which is
   incompatible with this GPL-3.0 project. You may *read* RPCS3 to understand
   behaviour. You may not copy or closely paraphrase its code.
4. **No download links.** Don't link to sites that host games, firmware dumps
   or keys. Sony's own firmware server is fine.

The pre-commit hook and CI enforce part of this automatically (blocked file
types, files over 5 MB, generated recompiler output). The rest is on all of us.

## Setup

```bash
git clone --recurse-submodules <repo>
git config core.hooksPath .githooks
scripts/bootstrap.sh
```

You need your own disc of Final Fantasy XIII (US, BLUS-30416) only for work
that touches the real game. Most of the builder, input and UI code can be
developed and tested without it.

## Build and test

```bash
cmake -S builder -B build/builder -G Ninja -DFFX_ASAN=ON
cmake --build build/builder
ctest --test-dir build/builder --output-on-failure
python3 -m pytest tests/scripts -q
```

Every change needs tests. Write the failing test first. CI runs everything above
on Linux and macOS without any game files, and it must stay that way.

## Commits

- Sign off every commit (Developer Certificate of Origin): `git commit -s`.
  This certifies you wrote the change and may contribute it under GPL-3.0.
- Keep commits focused, with conventional prefixes (`feat:`, `fix:`, `docs:`,
  `ci:`, `chore:`).

## Where fixes belong

Generic PS3 runtime, HLE, SPU or RSX fixes belong **upstream** in
[ps3recomp](https://github.com/sp00nznet/ps3recomp), so every port benefits.
Open the PR there and bump our submodule pin once it lands. Game-specific
behaviour belongs in `port/`.

## Code style

- C++23, `-Wall -Wextra -Wpedantic` clean, no exceptions across API boundaries
  (use `std::expected`).
- Bounds-check every read of untrusted input (game files, user files).
- Python 3.12 for repo tooling, standard library where possible.
