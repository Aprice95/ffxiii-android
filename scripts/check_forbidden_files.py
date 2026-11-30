#!/usr/bin/env python3
"""Refuse game files, firmware, keys-in-containers and generated game code.

This project must contain only original code. Players supply their own disc.

Usage:
    check_forbidden_files.py --staged     # files staged for commit (pre-commit hook)
    check_forbidden_files.py --all        # every tracked file (CI)
    check_forbidden_files.py PATH...      # explicit paths

Exit 0 when clean, 1 when any violation is found (one "path: reason" line each).
"""
from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path
from typing import Literal, NamedTuple

BLOCKED_EXTENSIONS = frozenset({
    ".bin", ".elf", ".self", ".sprx", ".prx", ".pup", ".iso",
    ".7z", ".rap", ".dkey", ".sfo", ".trp",
})
MAX_BYTES = 5 * 1024 * 1024
GENERATED = re.compile(r"^(ppu|spu)_recomp_\d+\.(c|cpp|h)$")


class Violation(NamedTuple):
    path: str
    reason: Literal["extension", "size", "generated"]


def find_violations(paths: list[Path], root: Path) -> list[Violation]:
    violations: list[Violation] = []
    for path in paths:
        full = path if path.is_absolute() else root / path
        try:
            rel = full.relative_to(root).as_posix()
        except ValueError:
            rel = full.as_posix()
        if full.suffix.lower() in BLOCKED_EXTENSIONS:
            violations.append(Violation(rel, "extension"))
        elif GENERATED.match(full.name):
            violations.append(Violation(rel, "generated"))
        elif full.is_file() and full.stat().st_size > MAX_BYTES:
            violations.append(Violation(rel, "size"))
    return violations


def _git_paths(args: list[str], root: Path) -> list[Path]:
    out = subprocess.run(
        ["git", "-C", str(root), *args, "-z"],
        check=True, capture_output=True,
    ).stdout.decode()
    return [Path(p) for p in out.split("\0") if p]


def main(argv: list[str]) -> int:
    root = Path(
        subprocess.run(["git", "rev-parse", "--show-toplevel"],
                       check=True, capture_output=True, text=True).stdout.strip()
    ) if argv[:1] in (["--staged"], ["--all"]) else Path.cwd()

    if argv == ["--staged"]:
        # Everything staged except deletions: renames, copies and type changes too.
        paths = _git_paths(["diff", "--cached", "--name-only", "--diff-filter=d"], root)
    elif argv == ["--all"]:
        paths = _git_paths(["ls-files"], root)
    elif argv and not any(a.startswith("--") for a in argv):
        root = Path.cwd().resolve()
        paths = [Path(a).resolve() for a in argv]
    else:
        print(__doc__, file=sys.stderr)
        return 2

    violations = find_violations(paths, root)
    for v in violations:
        print(f"{v.path}: {v.reason}")
    return 1 if violations else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
