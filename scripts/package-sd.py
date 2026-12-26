"""Package the six verified Aurora binaries with pinned RetroArch data."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import struct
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


LOADERS = ('switch/GAMES/.nx2/nx2-game.nro', APP + 'switch1/nuplay-switch1.nro')
def loader_notices(names):
    selected = []
    for folder, count in [('licenses', 2), ('switch1', 1)]:
        prefix = APP + folder + '/'
        matches = []
        for name in names:
            if not name.startswith(prefix):
                continue
            base = name[len(prefix):]
            if ('/' not in base and base.lower().endswith('.txt') and
                    any(marker in base.lower() for marker in ('license', 'copying', 'notice'))):
                matches.append(name)
        check(len(matches) == count, f'Check reference notices in {prefix}: {matches}')
        selected.extend(matches)
    return sorted(selected)


REFERENCE_COUNTS = dict(assets=7243, database=151, info=358)


def verify_nro(z, name):
    info = z.getinfo(name)
    check(not stat.S_ISLNK(info.external_attr >> 16), name)
    with z.open(info) as f:
        h = f.read(128)
    check(len(h) == 128 and h[16:20] == b'NRO0', 'Invalid NRO: ' + name)
    size = struct.unpack_from('<I', h, 24)[0]
    check(128 <= size <= info.file_size, 'Invalid NRO size: ' + name)
    end = 0
    for i in range(3):
        offset, length = struct.unpack_from('<II', h, 32 + 8*i)
        check(end <= offset <= offset + length <= size, 'Invalid segment: ' + name)
        end = offset + length
    check(struct.unpack_from('<I', h, 36)[0] >= 128, 'Missing text: ' + name)


def import_local(reference, add):
    sha = file_hash(reference)
    check(sha + '  ' + reference.name in (reference.parent / 'SHA256SUMS').read_text().splitlines(),
          'Reference ZIP failed SHA256 check')
    with zipfile.ZipFile(reference) as z:
        names = z.namelist()
        for name in (*LOADERS, *loader_notices(names)):
            check(names.count(name) == 1, 'Expected one reference entry: ' + name)
            info = z.getinfo(name)
            check(not stat.S_ISLNK(info.external_attr >> 16) and info.file_size > 0, name)
            if name in LOADERS:
                verify_nro(z, name)
            with z.open(name) as stream:
                add(name, stream)
    check(file_hash(reference) == sha, 'Reference changed during import')
    return sha


def assemble(components, assets, target, manifest, reference=None):
    report = {}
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
                verify_nro(z, name)
                with z.open(name) as stream:
                    add(name, stream)
        if reference:
            report['reference_sha256'] = import_local(reference, add)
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
    expected = COMPONENTS | (set(LOADERS) if reference else set())
    check({n for n in hashes if n.lower().endswith('.nro')} == expected, 'Unexpected NRO set')
    counts = {d: sum(n.startswith(RA + d + '/') for n in hashes) for d in FOLDERS}
    if reference:
        check(counts == REFERENCE_COUNTS, f'Resource totals differ from 0.5.4: {counts}')
    report.update(resources=counts, files=len(hashes), nro_sha256={n: hashes[n] for n in sorted(expected)},
                  runtime_tested=False, redistribution_reviewed=False)
    print('Verified', len(hashes), 'files and', len(expected), 'NROs')
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--retroarch-zip', type=Path, default=os.environ.get('RETROARCH_ZIP'))
    parser.add_argument('--local-reference', type=Path,
                        help='Import the two external loaders and notices from a verified local 0.5.4 ZIP')
    args = parser.parse_args()
    version = (ROOT / 'VERSION').read_text().strip()
    manifest = json.loads(LOCK.read_text())
    prefix = 'NUPlay-Aurora-' + version
    components = DIST / (prefix + '-components.zip')
    target = DIST / (prefix + '-SD.zip')
    sums = DIST / 'SHA256SUMS'
    dest = DIST
    if args.local_reference:
        dest = DIST / 'local-test'
        dest.mkdir(exist_ok=True)
        target = dest / (prefix + '-SD-LOCAL.zip')
    entry = file_hash(components) + '  ' + components.name
    check(entry in sums.read_text().splitlines(), 'Component ZIP failed SHA256 check')
    assets = resources(manifest['retroarch'], args.retroarch_zip)
    with tempfile.TemporaryDirectory(dir=DIST) as tmp:
        package = Path(tmp) / target.name
        report = assemble(components, assets, package, manifest, args.local_reference)
        check(file_hash(components) + '  ' + components.name == entry, 'Components changed during packaging')
        checksum = Path(tmp) / 'SHA256SUMS'
        report.update(zip_sha256=file_hash(package), components_sha256=entry.split()[0],
                      retroarch_sha256=manifest['retroarch']['sha256'])
        checksum.write_text(('' if args.local_reference else entry + '\n') +
                            report['zip_sha256'] + '  ' + target.name + '\n')
        audit = Path(tmp) / 'validation.json'
        audit.write_text(json.dumps(report, indent=2) + '\n')
        package.replace(target)
        checksum.replace(dest / 'SHA256SUMS')
        audit.replace(dest / 'validation.json')
    print(target)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        raise SystemExit(f'SD package failed: {error}')
