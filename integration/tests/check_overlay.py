"""Validate the upstream-only patch on a temporary index without writing to the SDK."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / 'scripts'))
from build import BASE

sdk = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    def git(*args):
        return subprocess.check_output(
            ['git', *args], cwd=sdk,
            env={**os.environ, 'GIT_INDEX_FILE': str(Path(tmp) / 'index')})
    git('read-tree', BASE)
    git('apply', '--cached', '--check', str(root / 'hw678-muse.patch'))
    upstream = set(git('ls-files', 'esp32').decode().splitlines())
    local = {p.relative_to(root).as_posix() for p in (root / 'esp32').rglob('*') if p.is_file()}
    assert not upstream.intersection(local), 'Overlay would overwrite upstream files'
    assert 'esp32/main/hw678_web.c' in local
    assert (root / 'preview.html').read_bytes() == (root / 'esp32/main/hw678_ui.html').read_bytes()
print('SDK patch, source overlay and preview checked')
