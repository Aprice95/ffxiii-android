#!/usr/bin/env python3
"""Summarize ps3recomp analysis output as Markdown tables (counts only).

Usage: analysis_summary.py <out_dir> <eboot.elf> <disc_root>

Reads the JSON written by ps3recomp's ppu_loader.py and the HLE table written by
gen_hle_nids.py, and prints statistics. It never prints code, disassembly or
asset contents, so the output is safe to commit.
"""
from __future__ import annotations

import json
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

MIDDLEWARE = {
    "Havok": rb"Havok|hkBase|hkp[A-Z]",
    "Bink": rb"Bink|BINK",
    "Scaleform": rb"Scaleform|GFx",
    "CRI (ADX/Sofdec)": rb"CRI Middleware|CRIWARE|criAtom|ADX2",
    "PhyreEngine": rb"PhyreEngine|Phyre",
    "FMOD": rb"FMOD",
    "Wwise": rb"Wwise|AkSoundEngine",
    "SPURS (Sony)": rb"SPURS|cellSpurs",
    "Edge (Sony)": rb"EdgeGeom|EdgeAnim|edgeGeom|edgeAnim",
    "Speedtree": rb"SpeedTree",
    "Euphoria/NaturalMotion": rb"NaturalMotion|euphoria",
}


def hexint(v) -> int:
    return int(v, 0) if isinstance(v, str) else int(v)


def main(out_dir: Path, elf: Path, disc_root: Path) -> None:
    funcs = json.loads((out_dir / "EBOOT.functions.json").read_text())
    imports = json.loads((out_dir / "EBOOT.imports.json").read_text())
    image = json.loads((out_dir / "EBOOT.image.json").read_text())
    hle_src = (out_dir / "hle_nids.cpp").read_text()
    handled = {int(m, 16) for m in re.findall(r"ps3_hle_register\(0x([0-9A-Fa-f]{8})u", hle_src)}

    sizes = sorted(hexint(f["end"]) - hexint(f["start"]) for f in funcs)
    text_seg = next(s for s in image if hexint(s["flags"]) & 1)  # executable segment

    print("## Executable\n")
    print("| Metric | Value |\n|---|---|")
    print(f"| Decrypted ELF size | {elf.stat().st_size:,} bytes |")
    print(f"| Executable segment size | {hexint(text_seg['filesz']):,} bytes |")
    print(f"| Functions (from .opd) | {len(funcs):,} |")
    print(f"| Median function size | {sizes[len(sizes) // 2]:,} bytes |")
    print(f"| Largest function span | {sizes[-1]:,} bytes |")
    print(f"| Functions over 64 KiB | {sum(s > 65536 for s in sizes):,} |")
    print()

    by_lib: dict[str, list[int]] = defaultdict(list)
    for imp in imports:
        by_lib[imp["library"]].append(hexint(imp["nid"]))
    total = sum(len(v) for v in by_lib.values())
    covered = sum(n in handled for v in by_lib.values() for n in v)
    print("## Firmware imports vs ps3recomp HLE coverage\n")
    print(f"{covered} of {total} imported functions ({100 * covered / total:.0f}%) "
          f"already have a ps3recomp handler.\n")
    print("| Library | Imports | Implemented | Missing |\n|---|---|---|---|")
    for lib, nids in sorted(by_lib.items(), key=lambda kv: -len(kv[1])):
        have = sum(n in handled for n in nids)
        print(f"| {lib} | {len(nids)} | {have} | {len(nids) - have} |")
    print()

    spu_dir = out_dir / "spu"
    spu = sorted(spu_dir.glob("*.elf")) if spu_dir.is_dir() else []
    print("## SPU programs embedded in the EBOOT\n")
    print(f"{len(spu)} SPU images, {sum(p.stat().st_size for p in spu):,} bytes total.")
    if spu:
        s = sorted(p.stat().st_size for p in spu)
        print(f" Smallest {s[0]:,} B, largest {s[-1]:,} B.")
    print()

    blob = elf.read_bytes()
    print("## Middleware signatures (string matches in the EBOOT)\n")
    print("| Middleware | Matches |\n|---|---|")
    for name, pattern in MIDDLEWARE.items():
        print(f"| {name} | {len(re.findall(pattern, blob))} |")
    print()

    # The disc as shipped: skip our decrypted ELF and any analysis output placed inside it.
    out_resolved, elf_resolved = out_dir.resolve(), elf.resolve()
    files = [p for p in disc_root.rglob("*")
             if p.is_file() and p.resolve() != elf_resolved
             and out_resolved not in p.resolve().parents]
    ext = Counter(p.suffix.lower() or "(none)" for p in files)
    print("## Disc contents\n")
    print(f"{len(files)} files, {sum(p.stat().st_size for p in files):,} bytes. "
          f".sprx modules: {sum(1 for p in files if p.suffix.lower() == '.sprx')}.\n")
    print("| Extension | Files |\n|---|---|")
    for e, n in ext.most_common():
        print(f"| {e} | {n} |")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    main(Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]))
