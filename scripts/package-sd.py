"""Package the six verified Aurora binaries with pinned RetroArch data."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import tempfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / 'dist'
LOCK = ROOT / 'docs/build/external-dependencies.json'
FOLDERS = ('assets', 'database', 'info')
APP = 'switch/NUPlay/'
RA = 'switch/retroarch/'
COMPONENTS = {
    APP + 'NUPlay.nro', RA + 'retroarch_switch.nro',
    RA + 'cores/flycast_libretro_libnx.nro',
    *(APP + 'emulators/nuplay-' + name + '.nro' for name in ('psx', 'psp', 'ps2')),
}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def digest(stream, output=None):
    sha = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b''):
        sha.update(chunk)
        if output is not None:
            output.write(chunk)
    return sha.hexdigest()


def file_hash(path):
    with path.open('rb') as stream:
        return digest(stream)


def resources(pin, local=None):
    cache = ROOT / 'build' / 'downloads'
    path = local or cache / (pin['sha256'] + '.zip')
    if local or path.exists():
        check(path.stat().st_size == pin['bytes'] and file_hash(path) == pin['sha256'],
              f'Wrong RetroArch archive, check SHA256: {path}')
        return path
    cache.mkdir(parents=True, exist_ok=True)
    print('Downloading', pin['url'], flush=True)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        part = Path(tmp) / 'download'
        with urllib.request.urlopen(pin['url'], timeout=120) as response, part.open('wb') as out:
            check(response.geturl().startswith('https://'), 'Expected HTTPS')
            for chunk in iter(lambda: response.read(1024 * 1024), b''):
                check(out.tell() + len(chunk) <= pin['bytes'], 'RetroArch exceeds pinned size')
                out.write(chunk)
        check(part.stat().st_size == pin['bytes'] and file_hash(part) == pin['sha256'],
              'RetroArch download failed size or SHA256 check')
        part.replace(path)
    return path


def resource_entries(archive):
    # Locate data independently of the layout of the upstream executables.
    roots = set()
    for item in archive.infolist():
        parts = item.filename.split('/')
        for i, part in enumerate(parts[:-1]):
            if part == 'assets' and (i == 0 or parts[i-1] == 'retroarch'):
                roots.add('/'.join(parts[:i]) + '/' if i else '')
                break
    check(len(roots) == 1, f'Expected a single RetroArch data root, found {roots}')
    root = roots.pop()
    counts = dict.fromkeys(FOLDERS, 0)
    for info in archive.infolist():
        if info.is_dir() or not info.filename.startswith(root):
            continue
        rel = info.filename[len(root):]
        folder, sep, rest = rel.partition('/')
        if folder not in counts or not sep:
            continue
        check(not stat.S_ISLNK(info.external_attr >> 16), info.filename)
        check(not rest.lower().endswith(('.nro', '.nso', '.elf', '.exe', '.keys', '.key')),
              'Unexpected executable or key in assets: ' + rel)
        if info.file_size:
            counts[folder] += 1
        yield info, RA + rel
    check(all(counts.values()), f'Missing RetroArch data: {counts}')
    print('RetroArch', counts)


def assemble(components, assets, target, manifest):
    hashes = {}
    seen = set()
    with zipfile.ZipFile(target, 'x', zipfile.ZIP_DEFLATED, compresslevel=5) as out:
        def add(name, stream):
            parts = name.split('/')
            check(parts[0] == 'switch' and all(p and p not in ('.', '..') for p in parts)
                  and not any(c in name for c in '\\:\r\n\t'), 'Unsafe path: ' + name)
            check(name.casefold() not in seen, 'Duplicate path: ' + name)
            seen.add(name.casefold())
            with out.open(name, 'w') as destination:
                hashes[name] = digest(stream, destination)

        with zipfile.ZipFile(components) as z:
            check(len(z.infolist()) == len(COMPONENTS) and set(z.namelist()) == COMPONENTS,
                  'Expected exactly the six Aurora components')
            for name in sorted(COMPONENTS):
                with z.open(name) as stream:
                    h = stream.read(32)
                check(h[16:20] == b'NRO0' and 128 <= int.from_bytes(h[24:28], 'little')
                      <= z.getinfo(name).file_size, 'Invalid NRO: ' + name)
                with z.open(name) as stream:
                    add(name, stream)
        with zipfile.ZipFile(assets) as z:
            for info, name in resource_entries(z):
                with z.open(info) as stream:
                    add(name, stream)
        files = {
            'LICENSE': APP + 'licenses/NUPlay.txt',
            'THIRD_PARTY_LICENSES.md': APP + 'THIRD_PARTY_NOTICES.txt',
            'docs/build/external-dependencies.json': APP + 'licenses/sources.json',
            'AuroraExtras/plugins/example.ini': APP + 'plugins/example.ini.disabled',
        }
        for item in manifest['license_sources']:
            check((ROOT / item['file']).stat().st_size > 0, 'Missing ' + item['file'])
        for p in sorted((ROOT / 'docs/licensing').rglob('*')):
            if p.is_file() and p.suffix.lower() not in ('.cpp', '.h', '.cfg', '.py'):
                files[p.relative_to(ROOT).as_posix()] = APP + 'licenses/' + p.relative_to(ROOT / 'docs/licensing').as_posix()
        for path, name in files.items():
            with (ROOT / path).open('rb') as stream:
                add(name, stream)
        out.writestr(RA + 'cores/system/dc/', b'')
    with zipfile.ZipFile(target) as z:
        check({i.filename for i in z.infolist() if not i.is_dir()} == set(hashes), 'ZIP structure')
        for name, sha in hashes.items():
            with z.open(name) as stream:
                check(digest(stream) == sha, 'ZIP mismatch: ' + name)
    print('Verified', len(hashes), 'files')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--retroarch-zip', type=Path, default=os.environ.get('RETROARCH_ZIP'))
    args = parser.parse_args()
    version = (ROOT / 'VERSION').read_text().strip()
    manifest = json.loads(LOCK.read_text())
    prefix = 'NUPlay-Aurora-' + version
    components = DIST / (prefix + '-components.zip')
    target = DIST / (prefix + '-SD.zip')
    sums = DIST / 'SHA256SUMS'
    entry = file_hash(components) + '  ' + components.name
    check(entry in sums.read_text().splitlines(), 'Component ZIP failed SHA256 check')
    assets = resources(manifest['retroarch'], args.retroarch_zip)
    with tempfile.TemporaryDirectory(dir=DIST) as tmp:
        package = Path(tmp) / target.name
        assemble(components, assets, package, manifest)
        check(file_hash(components) + '  ' + components.name == entry, 'Components changed during packaging')
        checksum = Path(tmp) / 'SHA256SUMS'
        checksum.write_text(entry + '\n' + file_hash(package) + '  ' + target.name + '\n')
        package.replace(target)
        checksum.replace(sums)
    print(target)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        raise SystemExit(f'SD package failed: {error}')
