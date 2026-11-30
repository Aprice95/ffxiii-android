"""Tests for scripts/check_forbidden_files.py (the repo's game-file safeguard)."""
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SCRIPT = REPO / "scripts" / "check_forbidden_files.py"
sys.path.insert(0, str(REPO / "scripts"))

from check_forbidden_files import find_violations  # noqa: E402


def touch(root: Path, rel: str, size: int = 0) -> Path:
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    with open(p, "wb") as f:
        if size:
            f.truncate(size)
    return p


def reasons(violations):
    return {(v.path, v.reason) for v in violations}


def test_flags_blocked_extensions(tmp_path):
    paths = [touch(tmp_path, "EBOOT.BIN"), touch(tmp_path, "data.sfo")]
    assert reasons(find_violations(paths, tmp_path)) == {
        ("EBOOT.BIN", "extension"),
        ("data.sfo", "extension"),
    }


def test_flags_files_over_5_mb(tmp_path):
    big = touch(tmp_path, "big.dat", 5 * 1024 * 1024 + 1)
    exact = touch(tmp_path, "exact.dat", 5 * 1024 * 1024)
    assert reasons(find_violations([big, exact], tmp_path)) == {("big.dat", "size")}


def test_flags_generated_recomp_code(tmp_path):
    paths = [touch(tmp_path, "src/ppu_recomp_012.cpp"), touch(tmp_path, "spu_recomp_3.c")]
    assert reasons(find_violations(paths, tmp_path)) == {
        ("src/ppu_recomp_012.cpp", "generated"),
        ("spu_recomp_3.c", "generated"),
    }


def test_allows_normal_source(tmp_path):
    paths = [touch(tmp_path, n) for n in ("main.cpp", "README.md", "layout.ffxlayout")]
    assert find_violations(paths, tmp_path) == []


def test_catches_case_nesting_and_force_added(tmp_path):
    paths = [touch(tmp_path, "a/b/c/Eboot.Elf"), touch(tmp_path, "X.PuP")]
    assert reasons(find_violations(paths, tmp_path)) == {
        ("a/b/c/Eboot.Elf", "extension"),
        ("X.PuP", "extension"),
    }

    # A file force-added past .gitignore must still be caught by --staged.
    git = ["git", "-C", str(tmp_path)]
    subprocess.run(git + ["init", "-q"], check=True)
    (tmp_path / ".gitignore").write_text("/game/\n")
    touch(tmp_path, "game/EBOOT.BIN")
    subprocess.run(git + ["add", "-f", "game/EBOOT.BIN"], check=True)
    result = subprocess.run(
        [sys.executable, str(SCRIPT), "--staged"],
        cwd=tmp_path, capture_output=True, text=True,
    )
    assert result.returncode == 1
    assert "game/EBOOT.BIN: extension" in result.stdout


def test_staged_catches_renamed_and_copied_files(tmp_path):
    """`git mv notes.txt EBOOT.BIN` stages a rename, which the hook must still see."""
    def git(*args):
        subprocess.run(["git", *args], cwd=tmp_path, check=True, capture_output=True)

    git("init", "-q")
    git("config", "user.email", "test@example.invalid")
    git("config", "user.name", "test")
    (tmp_path / "notes.txt").write_text("some notes that are long enough to rename\n" * 20)
    git("add", "notes.txt")
    git("commit", "-q", "-m", "init", "--no-verify")
    git("mv", "notes.txt", "EBOOT.BIN")

    result = subprocess.run([sys.executable, str(SCRIPT), "--staged"],
                            cwd=tmp_path, capture_output=True, text=True)
    assert result.returncode == 1
    assert "EBOOT.BIN: extension" in result.stdout
