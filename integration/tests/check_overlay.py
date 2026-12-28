"""Check the release patch against a local SDK checkout without touching its files."""
from pathlib import Path
import os, subprocess, sys, tempfile

root = Path(__file__).resolve().parents[1]
sdk = Path(sys.argv[1]).resolve()
base = "e09d853cb949c707c443a98f8463cd83226885dc"
with tempfile.TemporaryDirectory() as tmp:
    def git(*args):
        return subprocess.check_output(
            ["git", *args], cwd=sdk,
            env={**os.environ, "GIT_INDEX_FILE": str(Path(tmp) / "index")})
    git("read-tree", base)
    git("apply", "--cached", str(root / "hw678-muse.patch"))
    added = set(git("diff", "--cached", "--diff-filter=A", "--name-only", base).decode().splitlines())
    files = {p.relative_to(root).as_posix() for p in (root / "esp32").rglob("*") if p.is_file()}
    assert files == added, files ^ added
    for name in files:
        assert git("show", ":" + name) == (root / name).read_bytes(), name
    html = (root / "preview.html").read_bytes()
    assert html == (root / "esp32/main/hw678_ui.html").read_bytes()
    assert html in (root / "firmware/muse-gadget.bin").read_bytes()
print("SDK patch, HW678 source files and embedded UI match")
