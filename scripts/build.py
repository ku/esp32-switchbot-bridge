"""Build HW678 firmware using the official ESP-IDF container. Never flashes USB."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'integration'
CACHE = ROOT / '.build'
OUTPUT = ROOT / 'dist'
BASE = 'e09d853cb949c707c443a98f8463cd83226885dc'
UPSTREAM = 'https://github.com/facebookincubator/muse-gadget-sdk.git'
IMAGE = 'espressif/idf:v6.0.3'
BOARD = 'hw678-n16r8'
SDK = CACHE / 'sdk'
ESP = SDK / 'esp32'
BUILD = ESP / ('build-' + BOARD)
KEY = Path(os.environ.get('SIGNING_KEY', '~/Library/Application Support/HW678-Private/sign/hw678.pem')).expanduser().resolve()
OFFLINE = os.environ.get('OFFLINE') == '1'


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def run(*args, cwd=ROOT):
    subprocess.run(args, cwd=cwd, check=True)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def signing_key():
    require(KEY.is_file(), 'Missing signing key. Set SIGNING_KEY to your existing hw678.pem (see BUILD.md).')
    require(ROOT not in KEY.parents, 'Keep the signing key outside the repository.')


def docker(project, command, *, signed=False, network=False, subdir=''):
    opts = ['docker', 'run', '--rm', '-e', 'HOME=/tmp', '-e', 'MUSE_SDK_TOKEN_FRAGMENT=',
            '-v', f'{project}:/project', '-w', '/project' + subdir]
    if OFFLINE:
        opts.append('--pull=never')
    if not network:
        opts += ['--network', 'none']
    if signed:
        require(not network, 'Signing requires an offline container')
        signing_key()
        opts += ['-v', f'{KEY}:/sign/hw678.pem:ro']
    run(*opts, IMAGE, 'bash', '-ec', command)


def prepare_sources():
    CACHE.mkdir(exist_ok=True)
    if not SDK.exists():
        source = os.environ.get('SDK_SOURCE')
        require(source or not OFFLINE, 'Set SDK_SOURCE to a local Muse Gadget SDK clone for offline builds.')
        if source:
            source = Path(source).expanduser().resolve()
            require(source.is_dir(), 'SDK_SOURCE must be a local Git checkout')
        with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
            run('git', 'init', '-q', tmp)
            run('git', 'fetch', '--quiet', '--depth=1', source or UPSTREAM, BASE, cwd=tmp)
            run('git', 'checkout', '--quiet', '--detach', BASE, cwd=tmp)
            # Patch only upstream files. HW678-specific sources are copied below.
            run('git', 'apply', SRC / 'hw678-muse.patch', cwd=tmp)
            Path(tmp, '.git/hw678-patch').write_text(sha(SRC / 'hw678-muse.patch'))
            Path(tmp, '.git/hw678-lock').write_text(sha(SRC / 'dependencies.lock'))
            Path(tmp, 'esp32/dependencies.lock').write_bytes((SRC / 'dependencies.lock').read_bytes())
            Path(tmp).rename(SDK)
    for name, filename in [('patch', 'hw678-muse.patch'), ('lock', 'dependencies.lock')]:
        stamp = SDK / '.git' / ('hw678-' + name)
        require(stamp.is_file() and stamp.read_text() == sha(SRC / filename),
                'SDK inputs changed. Move .build/sdk aside and rerun make.')
    require(subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=SDK).decode().strip() == BASE,
            'Unexpected SDK revision')
    for file in (SRC / 'esp32').rglob('*'):
        if file.is_file() and not file.name.startswith('.') and '__pycache__' not in file.parts:
            dest = SDK / file.relative_to(SRC)
            dest.parent.mkdir(parents=True, exist_ok=True)
            if not dest.exists() or file.read_bytes() != dest.read_bytes():
                shutil.copyfile(file, dest)
    require((ESP / 'main/hw678_ui.html').read_bytes() == (SRC / 'preview.html').read_bytes(),
            'Synchronize integration/preview.html with integration/esp32/main/hw678_ui.html')
    run('git', 'apply', '--reverse', '--check', SRC / 'hw678-muse.patch', cwd=SDK)


def prepare_deps():
    components = ESP / 'managed_components'
    if not components.is_dir() and os.environ.get('COMPONENTS_DIR'):
        shutil.copytree(Path(os.environ['COMPONENTS_DIR']).expanduser(), components)
    if not components.is_dir():
        require(not OFFLINE, 'Set COMPONENTS_DIR to a prepared managed_components directory.')
        # Resolve dependencies before the real key is mounted. A throwaway key
        # exists only inside this ephemeral container, never in the checkout.
        docker(SDK, 'mkdir -p /sign; espsecure generate-signing-key --version 2 /sign/hw678.pem; '
               f'idf.py -B build-{BOARD} -DIDF_TARGET=esp32s3 -DSDKCONFIG=/project/esp32/build-{BOARD}/sdkconfig '
               f'"-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;devices/sdkconfig.{BOARD}" reconfigure',
               network=True, subdir='/esp32')
    require((ESP / 'dependencies.lock').read_bytes() == (SRC / 'dependencies.lock').read_bytes(),
            'Component lock changed during dependency resolution')


def verify(folder):
    app = folder / 'muse-gadget.bin'
    require(app.is_file() and 0 < app.stat().st_size <= 2 * 1024**2, 'Missing or oversized app')
    require((SRC / 'preview.html').read_bytes() in app.read_bytes(), 'Embedded UI differs from source')
    for row in (folder / 'SHA256.txt').read_text().splitlines():
        digest, name = row.split('  ', 1)
        require(sha(folder / name) == digest, 'Checksum mismatch: ' + name)
    docker(folder, 'espsecure verify-signature --version 2 --keyfile /sign/hw678.pem muse-gadget.bin', signed=True)


def package(build, legacy=False):
    offsets = json.loads((build / 'flasher_args.json').read_text())['flash_files']
    if not legacy:
        require([int(k, 0) for k in offsets] == [0, 65536, 94208, 102400, 131072], 'Unexpected flash layout')
        config = set((build / 'sdkconfig').read_text().splitlines())
        require({'CONFIG_GADGET_SDK_TOKEN=""', 'CONFIG_SECURE_SIGNED_ON_UPDATE=y',
                 'CONFIG_HW678_CURTAIN=y', 'CONFIG_SPIRAM_MODE_OCT=y', 'CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y'} <= config,
                'Unexpected build configuration')
    OUTPUT.mkdir(exist_ok=True)
    dest = OUTPUT / ('legacy' if legacy else 'firmware')
    with tempfile.TemporaryDirectory(dir=OUTPUT) as tmp:
        staging = Path(tmp)
        hashes = []
        for name in [*offsets.values(), 'flash_args']:
            require(not Path(name).is_absolute() and '..' not in Path(name).parts, 'Unexpected artifact path')
            path = staging / name
            path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(build / name, path)
            hashes.append(f'{sha(path)}  {name}\n')
        (staging / 'SHA256.txt').write_text(''.join(hashes))
        if not legacy:
            verify(staging)
        shutil.copytree(staging, dest, dirs_exist_ok=True)
    print('Artifacts:', dest)


def main(action):
    os.umask(0o077)
    if action == 'clean':
        for d in [BUILD, CACHE / 'legacy', OUTPUT / 'firmware', OUTPUT / 'legacy']:
            if d.exists():
                shutil.rmtree(d)
        return
    if action == 'verify':
        return verify(OUTPUT / 'firmware')
    if action == 'legacy':
        project = CACHE / 'legacy'
        shutil.copytree(ROOT / 'source', project, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns('build*', 'sdkconfig', 'sdkconfig.old', 'managed_components'))
        docker(project, 'idf.py -DIDF_TARGET=esp32s3 build')
        return package(project / 'build', legacy=True)
    if action == 'build':
        signing_key()
    prepare_sources()
    if action == 'check':
        run('python3', SRC / 'tests/check_overlay.py', SDK)
        return
    prepare_deps()
    if action == 'test-idf':
        require((BUILD / 'sdkconfig').exists(), 'Run make build before make test-idf')
        run('docker', 'run', '--rm', '--network', 'none', '-e', 'HOME=/tmp',
            '-v', f'{SDK}:/project:ro', '-v', f'{SRC / "tests"}:/tests:ro',
            '-w', '/project/esp32', IMAGE, 'bash', '-ec',
            'python /tests/logic.py && python /tests/power.py && '
            'cc -Wall -Werror -Imain /tests/led.c -lm -o /tmp/led && /tmp/led')
    if action == 'build':
        docker(SDK, f'tools/board.sh {BOARD} build', signed=True, subdir='/esp32')
        package(BUILD)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['prepare', 'build', 'test-idf', 'check', 'legacy', 'verify', 'clean'])
    main(parser.parse_args().action)
