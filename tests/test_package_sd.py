"""Offline smoke tests using synthetic binaries and a tiny release ZIP."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]

# Destination paths (inside the final SD ZIP) that package-sd.py authorizes
# in addition to the seven COMPONENTS. Keep in sync with THIRD_PARTY_NROS.
THIRD_PARTY = {
    'third_party/sw2/nx2-game.nro': 'switch/GAMES/.nx2/nx2-game.nro',
    'third_party/sw2/nx2-nup-loader.nro': 'switch/GAMES/.nx2/nx2-nup-loader.nro',
    'third_party/sw1/nuplay-switch1.nro': 'switch/NUPlay/switch1/nuplay-switch1.nro',
}

# The seven Aurora-built binaries, mirrored from package-sd.COMPONENTS.
COMPONENTS = {
    'switch/NUPlay/NUPlay.nro',
    'switch/retroarch/retroarch_switch.nro',
    'switch/retroarch/cores/flycast_libretro_libnx.nro',
    'switch/NUPlay/emulators/nuplay-psx.nro',
    'switch/NUPlay/emulators/nuplay-psp.nro',
    'switch/NUPlay/emulators/nuplay-ps2.nro',
    'switch/NUPlay/emulators/nuplay-3ds.nro',
}


def _nro(marker):
    """Build a 128-byte synthetic NRO that passes verify_nro()."""
    return (bytes(16) + b'NRO0' + bytes(4) + (128).to_bytes(4, 'little') +
            bytes(8) + (128).to_bytes(4, 'little') +
            ((128).to_bytes(4, 'little') + bytes(4)) * 2 +
            (marker * 100)[:72])


class SDPackage(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        for name in ('VERSION', 'LICENSE', 'THIRD_PARTY_LICENSES.md', 'scripts/package.py',
                     'scripts/package-sd.py', 'AuroraExtras/plugins/example.ini',
                     'docs/build/external-dependencies.json'):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, path)
        shutil.copytree(ROOT / 'docs/licensing', self.root / 'docs/licensing')
        # third_party/ consumed by the packaging "files" loop.
        for i, src in enumerate(THIRD_PARTY):
            p = self.root / src
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(_nro(b'tp%d' % i))
        self.dist = self.root / 'dist'
        self.dist.mkdir()
        for i, name in enumerate([
                'aurora/switch/NUPlay/NUPlay.nro',
                'cores/dist-hybrid/switch/NUPlay/emulators/nuplay-psx.nro',
                'psp/dist-hybrid/switch/NUPlay/emulators/nuplay-psp.nro',
                'ps2/dist-hybrid/switch/NUPlay/emulators/nuplay-ps2.nro',
                '3ds/dist-hybrid/switch/NUPlay/emulators/nuplay-3ds.nro',
                'flycast/dist-hybrid/switch/retroarch/retroarch_switch.nro',
                'flycast/dist-hybrid/switch/retroarch/cores/flycast_libretro_libnx.nro']):
            p = self.root / 'run' / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(_nro(bytes([i])))
        subprocess.run([sys.executable, 'scripts/package.py', 'run'], cwd=self.root, check=True)
        self.assets = self.root / 'fixture.zip'
        self.fixture()

    def fixture(self, names=('assets/font', 'info/core', 'database/rdb/db')):
        """(Re)build the RetroArch release fixture and re-pin the lock file."""
        with zipfile.ZipFile(self.assets, 'w') as z:
            for n in names:
                z.writestr('switch/retroarch/' + n, b'data')
            # Foreign NRO inside the assets root: must be skipped, never
            # copied to the SD package.
            z.writestr('switch/retroarch/retroarch_switch.nro', b'foreign')
        lock_path = self.root / 'docs/build/external-dependencies.json'
        lock = json.loads(lock_path.read_text())
        lock['retroarch'].update(bytes=self.assets.stat().st_size,
                                sha256=hashlib.sha256(self.assets.read_bytes()).hexdigest())
        lock_path.write_text(json.dumps(lock))

    def package(self, ok=True, expect=None):
        """Run package-sd.py; on failure optionally assert stderr contains expect."""
        result = subprocess.run([sys.executable, 'scripts/package-sd.py', '--retroarch-zip',
                                 str(self.assets)], cwd=self.root, capture_output=True)
        stderr = result.stderr.decode(errors='replace')
        if ok:
            self.assertEqual(result.returncode, 0, stderr)
        else:
            self.assertNotEqual(result.returncode, 0,
                                f'Expected failure, got success. stderr={stderr!r}')
            if expect is not None:
                self.assertIn(expect, stderr,
                              f'Expected stderr to contain {expect!r}, got: {stderr!r}')

    def _snapshot(self):
        """Capture the current bytes of all package-sd outputs."""
        files = {}
        for pattern in ('*-SD.zip', 'SHA256SUMS', 'validation.json'):
            for p in self.dist.glob(pattern):
                files[p] = p.read_bytes()
        return files

    def _assert_preserved(self, snapshot):
        """Assert every captured output is byte-identical."""
        current = self._snapshot()
        self.assertEqual(set(snapshot), set(current),
                         f'Output file set changed: {set(current) ^ set(snapshot)}')
        for path, data in snapshot.items():
            self.assertEqual(current[path], data,
                             f'{path.name} was modified by a failing run')

    def _verify_sha256sums(self, directory):
        """Portable equivalent of `sha256sum -c SHA256SUMS` (no external tool)."""
        lines = (directory / 'SHA256SUMS').read_text().splitlines()
        self.assertTrue(lines, 'SHA256SUMS is empty')
        for line in lines:
            sha, name = line.split('  ', 1)
            actual = hashlib.sha256((directory / name).read_bytes()).hexdigest()
            self.assertEqual(actual, sha, f'Checksum mismatch for {name}')

    def _corrupt_same_size(self):
        """Same size, different content -> only SHA256 differs from the lock."""
        self.assets.write_bytes(bytes(self.assets.stat().st_size))

    def _corrupt_size(self):
        """Shorter file -> only size differs from the lock (short-circuits SHA)."""
        self.assets.write_bytes(bytes(max(0, self.assets.stat().st_size - 10)))

    # ------------------------------------------------------------------ #
    # Happy path
    # ------------------------------------------------------------------ #
    def test_roundtrip(self):
        self.package()
        with zipfile.ZipFile(next(self.dist.glob('*-SD.zip'))) as sd, \
             zipfile.ZipFile(next(self.dist.glob('*-components.zip'))) as src:
            # Both ZIPs pass CRC integrity.
            self.assertIsNone(sd.testzip(), 'SD ZIP has CRC errors')
            self.assertIsNone(src.testzip(), 'Components ZIP has CRC errors')
            # The seven Aurora NROs are copied byte-for-byte.
            for n in src.namelist():
                self.assertEqual(src.read(n), sd.read(n))
            # The three third_party NROs are also included with exact content.
            for local, dest in THIRD_PARTY.items():
                self.assertEqual(sd.read(dest), (self.root / local).read_bytes())
            # Exactly nine NROs.
            sd_nros = sorted(n for n in sd.namelist() if n.endswith('.nro'))
            self.assertEqual(len(sd_nros), 10)
            self.assertTrue(set(src.namelist()).issubset(set(sd_nros)))
            self.assertTrue(set(THIRD_PARTY.values()).issubset(set(sd_nros)))
            # RetroArch resources present.
            self.assertTrue(sd.read('switch/NUPlay/licenses/sd/libretro-core-info.txt'))
            self.assertEqual(sd.read('switch/retroarch/database/rdb/db'), b'data')
        # SHA256SUMS: two lines, both valid.
        sums = (self.dist / 'SHA256SUMS').read_text().splitlines()
        self.assertEqual(len(sums), 2)
        self._verify_sha256sums(self.dist)
        # validation.json reports nine NROs.
        report = json.loads((self.dist / 'validation.json').read_text())
        self.assertEqual(len(report['nro_sha256']), 10)
        self.assertEqual(set(report['nro_sha256']),
                         set(src.namelist()) | set(THIRD_PARTY.values()))

    def test_idempotent_repackaging(self):
        """Consecutive runs succeed and produce content-identical packages."""
        self.package()
        first = next(self.dist.glob('*-SD.zip'))
        first_contents = {}
        with zipfile.ZipFile(first) as z:
            for n in z.namelist():
                if not n.endswith('/'):
                    first_contents[n] = z.read(n)
        self.package()  # second run over the same dist/
        second = next(self.dist.glob('*-SD.zip'))
        self.assertEqual(first, second)
        with zipfile.ZipFile(second) as z:
            second_contents = {n: z.read(n) for n in z.namelist() if not n.endswith('/')}
        # Note: ZIP SHA256 differs between runs because ZipInfo timestamps are
        # derived from wall-clock time. Only entry content is reproducible.
        self.assertEqual(set(first_contents), set(second_contents))
        for name, data in first_contents.items():
            self.assertEqual(data, second_contents[name],
                             f'Entry {name} differs across runs')

    def test_sha256sums_exact(self):
        self.package()
        components = next(self.dist.glob('*-components.zip'))
        sd = next(self.dist.glob('*-SD.zip'))
        lines = (self.dist / 'SHA256SUMS').read_text().splitlines()
        self.assertIn(hashlib.sha256(components.read_bytes()).hexdigest()
                      + '  ' + components.name, lines)
        self.assertIn(hashlib.sha256(sd.read_bytes()).hexdigest()
                      + '  ' + sd.name, lines)

    def test_validation_report_hashes(self):
        """validation.json hashes match actual content for all nine NROs."""
        self.package()
        report = json.loads((self.dist / 'validation.json').read_text())
        with zipfile.ZipFile(next(self.dist.glob('*-SD.zip'))) as sd:
            for name in COMPONENTS | set(THIRD_PARTY.values()):
                actual = hashlib.sha256(sd.read(name)).hexdigest()
                self.assertEqual(report['nro_sha256'][name], actual,
                                 f'validation.json hash mismatch for {name}')

    # ------------------------------------------------------------------ #
    # RetroArch resources: integrity, unsafe paths, duplicates
    # ------------------------------------------------------------------ #
    def test_bad_resources(self):
        cases = [
            # Same size, different content -> SHA256 mismatch.
            ('assets_sha_mismatch', self._corrupt_same_size,
             'Wrong RetroArch archive, check SHA256:'),
            # Shorter file -> size mismatch (short-circuits before SHA256).
            ('assets_size_mismatch', self._corrupt_size,
             'Wrong RetroArch archive, check SHA256:'),
            # No recognizable RetroArch data root.
            ('no_assets_root', lambda: self.fixture([]),
             'Expected a single RetroArch data root'),
            # Path traversal inside the assets archive.
            ('path_traversal',
             lambda: self.fixture(['database/db', 'info/core', 'assets/../escape']),
             'Unsafe path:'),
            # Duplicate only distinguished by case.
            ('duplicate_case',
             lambda: self.fixture(['database/db', 'info/core',
                                   'assets/font', 'assets/FONT']),
             'Duplicate path:'),
        ]
        for label, mutate, expected in cases:
            with self.subTest(label):
                self.fixture()
                self.package()
                snapshot = self._snapshot()
                mutate()
                self.package(False, expect=expected)
                self._assert_preserved(snapshot)

    # ------------------------------------------------------------------ #
    # Components: corrupt ZIP, preservation
    # ------------------------------------------------------------------ #
    def test_bad_components(self):
        self.package()
        snapshot = self._snapshot()
        next(self.dist.glob('*-components.zip')).write_bytes(b'wrong')
        self.package(False, expect='Component ZIP failed SHA256 check')
        self._assert_preserved(snapshot)

    # ------------------------------------------------------------------ #
    # third_party: missing source -> clean failure, nothing overwritten
    # ------------------------------------------------------------------ #
    def test_missing_third_party_source(self):
        self.package()
        snapshot = self._snapshot()
        (self.root / 'third_party/sw1/nuplay-switch1.nro').unlink()
        self.package(False, expect='SD package failed')
        self._assert_preserved(snapshot)

    # ------------------------------------------------------------------ #
    # Unauthorized NRO in components -> abort
    # ------------------------------------------------------------------ #
    def test_unexpected_nro_in_components(self):
        self.package()
        cpath = next(self.dist.glob('*-components.zip'))
        with zipfile.ZipFile(cpath) as z:
            data = {n: z.read(n) for n in z.namelist()}
        data['switch/NUPlay/rogue.nro'] = _nro(b'rogue')
        tmp = cpath.with_suffix('.tmp')
        with zipfile.ZipFile(tmp, 'w', zipfile.ZIP_DEFLATED) as z:
            for n, b in data.items():
                z.writestr(n, b)
        tmp.replace(cpath)
        # Update SHA256SUMS so only the NRO-set check fails.
        sums = self.dist / 'SHA256SUMS'
        new_hash = hashlib.sha256(cpath.read_bytes()).hexdigest()
        lines = sums.read_text().splitlines()
        sums.write_text('\n'.join(
            new_hash + '  ' + cpath.name if line.endswith(cpath.name) else line
            for line in lines) + '\n')
        # Snapshot AFTER preparing the fixture so the expected state is unambiguous.
        snapshot = self._snapshot()
        self.package(False, expect='Expected exactly the seven Aurora components')
        self._assert_preserved(snapshot)


if __name__ == '__main__':
    unittest.main()
