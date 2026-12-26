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
        self.dist = self.root / 'dist'
        self.dist.mkdir()
        for i, name in enumerate(['aurora/switch/NUPlay/NUPlay.nro',
                'cores/dist-hybrid/switch/NUPlay/emulators/nuplay-psx.nro',
                'psp/dist-hybrid/switch/NUPlay/emulators/nuplay-psp.nro',
                'ps2/dist-hybrid/switch/NUPlay/emulators/nuplay-ps2.nro',
                'flycast/dist-hybrid/switch/retroarch/retroarch_switch.nro',
                'flycast/dist-hybrid/switch/retroarch/cores/flycast_libretro_libnx.nro']):
            p = self.root / 'run' / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(bytes(16) + b'NRO0' + bytes(4) + (128).to_bytes(4, "little") + bytes(8) + (128).to_bytes(4, "little") + ((128).to_bytes(4, "little") + bytes(4))*2 + bytes([i])*72)
        subprocess.run([sys.executable, 'scripts/package.py', 'run'], cwd=self.root, check=True)
        self.assets = self.root / 'fixture.zip'
        self.fixture()

    def fixture(self, names=('assets/font', 'info/core', 'database/rdb/db')):
        with zipfile.ZipFile(self.assets, 'w') as z:
            for n in names:
                z.writestr('switch/retroarch/' + n, b'data')
            z.writestr('switch/retroarch/retroarch_switch.nro', b'foreign')
        p = self.root / 'docs/build/external-dependencies.json'
        lock = json.loads(p.read_text())
        lock['retroarch'].update(bytes=self.assets.stat().st_size,
                                sha256=hashlib.sha256(self.assets.read_bytes()).hexdigest())
        p.write_text(json.dumps(lock))

    def package(self, ok=True):
        result = subprocess.run([sys.executable, 'scripts/package-sd.py', '--retroarch-zip',
                                 str(self.assets)], cwd=self.root, capture_output=True)
        self.assertEqual(result.returncode == 0, ok, result.stderr)

    def test_roundtrip(self):
        self.package()
        self.package()
        with zipfile.ZipFile(next(self.dist.glob('*-SD.zip'))) as sd, \
             zipfile.ZipFile(next(self.dist.glob('*-components.zip'))) as src:
            self.assertEqual(sorted(n for n in sd.namelist() if n.endswith('.nro')), sorted(src.namelist()))
            for n in src.namelist():
                self.assertEqual(src.read(n), sd.read(n))
            self.assertTrue(sd.read('switch/NUPlay/licenses/sd/libretro-core-info.txt'))
            self.assertEqual(sd.read('switch/retroarch/database/rdb/db'), b'data')
        subprocess.run(['sha256sum', '-c', 'SHA256SUMS'], cwd=self.dist, check=True)

    def test_bad_resources(self):
        self.package()
        dest = next(self.dist.glob('*-SD.zip'))
        old = dest.read_bytes()
        self.assets.write_bytes(bytes(self.assets.stat().st_size))
        self.package(False)
        for n in ([], ['assets/../escape'], ['assets/font', 'assets/FONT']):
            self.fixture(['database/db', 'info/core'] + n)
            self.package(False)
        self.assertEqual(old, dest.read_bytes())

    def test_local_reference(self):
        ref = self.root / 'stable.zip'
        with zipfile.ZipFile(next(self.dist.glob('*-components.zip'))) as src:
            nro = src.read('switch/NUPlay/NUPlay.nro')
        with zipfile.ZipFile(ref, 'w') as z:
            z.writestr('switch/GAMES/.nx2/nx2-game.nro', nro)
            z.writestr('switch/NUPlay/switch1/nuplay-switch1.nro', nro)
            z.writestr('switch/NUPlay/switch1/NUPLAY_SWITCH1_LICENSE_GPL-2.0.txt', b'notice')
            for n in ('FLOW', 'RELINK'):
                z.writestr('switch/NUPlay/licenses/NX2_' + n + '_LICENSE_MIT_Olmectron.txt', b'notice')
            z.writestr('switch/unwanted.nro', b'other')
        (self.root / 'SHA256SUMS').write_text(hashlib.sha256(ref.read_bytes()).hexdigest() + '  stable.zip\n')
        cmd = [sys.executable, 'scripts/package-sd.py', '--retroarch-zip', str(self.assets),
               '--local-reference', str(ref)]
        self.assertNotEqual(subprocess.run(cmd, cwd=self.root, capture_output=True).returncode, 0)
        self.fixture([f'{d}/{i}' for d,n in [('assets',7243),('database',151),('info',358)] for i in range(n)])
        subprocess.run(cmd, cwd=self.root, check=True)
        local = self.dist / 'local-test'
        report = json.loads((local / 'validation.json').read_text())
        self.assertEqual(len(report['nro_sha256']), 8)
        self.assertNotIn('switch/unwanted.nro', report['nro_sha256'])
        subprocess.run(['sha256sum','-c','SHA256SUMS'], cwd=local, check=True)
        ref.write_bytes(b'changed')
        self.assertNotEqual(subprocess.run(cmd, cwd=self.root, capture_output=True).returncode, 0)

    def test_bad_components(self):
        next(self.dist.glob('*-components.zip')).write_bytes(b'wrong')
        self.package(False)


if __name__ == '__main__':
    unittest.main()
