#!/usr/bin/env bash
# M1 game analysis: run ps3recomp's analysis tools on a decrypted EBOOT and
# print a Markdown summary (counts only, safe to commit).
#
#   scripts/analyze_game.sh <disc_root> <decrypted_eboot.elf> [out_dir]
#
# out_dir defaults to build/analysis (git-ignored, outside the disc folder so
# it never pollutes a manifest). Detailed tool output stays there and must
# never be committed.
set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
    sed -n '2,9p' "$0" >&2
    exit 2
fi

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
abspath() { (cd "$(dirname "$1")" && echo "$(pwd)/$(basename "$1")"); }
DISC="$(abspath "$1")"
ELF="$(abspath "$2")"
OUT="${3:-$REPO/build/analysis}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

PY="$REPO/ps3recomp/.venv/bin/python"
TOOLS="$REPO/ps3recomp/tools"
[[ -x "$PY" ]] || { echo "error: run scripts/bootstrap.sh first (ps3recomp venv missing)" >&2; exit 2; }
[[ -f "$ELF" ]] || { echo "error: $ELF not found" >&2; exit 2; }

# ps3recomp's tools import their sibling modules, so run them from their directory.
cd "$TOOLS"
"$PY" ppu_loader.py "$ELF" -o "$OUT" > "$OUT/ppu_loader.log" 2>&1
rm -rf "$OUT/spu"
"$PY" extract_spu_images.py "$ELF" -o "$OUT/spu" > "$OUT/spu.log" 2>&1
"$PY" prx_analyzer.py "$ELF" --stubs > "$OUT/prx_stubs.txt" 2>&1
"$PY" gen_hle_nids.py --all --out "$OUT/hle_nids.cpp" > "$OUT/gen_hle.log" 2>&1

"$PY" -I "$REPO/scripts/analysis_summary.py" "$OUT" "$ELF" "$DISC"
