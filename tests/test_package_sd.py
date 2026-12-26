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

# Rutas destino (dentro del ZIP final) que package-sd.py autoriza además de
# las seis de COMPONENTS. Mantener sincronizado con THIRD_PARTY_NROS.
THIRD_PARTY = {
    'third_party/sw2/nx2-game.nro': 'switch/GAMES/.nx2/nx2-game.nro',
    'third_party/sw2/nx2-nup-loader.nro': 'switch/GAMES/.nx2/nx2-nup-loader.nro',
    'third_party/sw1/nuplay-switch1.nro': 'switch/NUPlay/switch1/nuplay-switch1.nro',
}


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
        # third_party/ que consume el nuevo bucle `files` del empaquetador SD.
        for i, src in enumerate(THIRD_PARTY):
            p = self.root / src
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(self._nro(b'tp%d' % i))
        self.dist = self.root / 'dist'
        self.dist.mkdir()
        for i, name in enumerate([
                'aurora/switch/NUPlay/NUPlay.nro',
                'cores/dist-hybrid/switch/NUPlay/emulators/nuplay-psx.nro',
                'psp/dist-hybrid/switch/NUPlay/emulators/nuplay-psp.nro',
                'ps2/dist-hybrid/switch/NUPlay/emulators/nuplay-ps2.nro',
                'flycast/dist-hybrid/switch/retroarch/retroarch_switch.nro',
                'flycast/dist-hybrid/switch/retroarch/cores/flycast_libretro_libnx.nro']):
            p = self.root / 'run' / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(self._nro(bytes([i])))
        subprocess.run([sys.executable, 'scripts/package.py', 'run'], cwd=self.root, check=True)
        self.assets = self.root / 'fixture.zip'
        self.fixture()

    @staticmethod
    def _nro(marker):
        """NRO sintético de 128 bytes que pasa verify_nro()."""
        return (bytes(16) + b'NRO0' + bytes(4) + (128).to_bytes(4, 'little') +
                bytes(8) + (128).to_bytes(4, 'little') +
                ((128).to_bytes(4, 'little') + bytes(4)) * 2 +
                (marker * 100)[:72])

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

    # ------------------------------------------------------------------ #
    # Camino feliz
    # ------------------------------------------------------------------ #
    def test_roundtrip(self):
        self.package()
        self.package()  # idempotente: reempaquetar sobre lo anterior funciona
        with zipfile.ZipFile(next(self.dist.glob('*-SD.zip'))) as sd, \
             zipfile.ZipFile(next(self.dist.glob('*-components.zip'))) as src:
            # Los 6 NRO de Aurora se copian byte a byte.
            for n in src.namelist():
                self.assertEqual(src.read(n), sd.read(n))
            # Los 3 NRO de third_party también están, con su contenido exacto.
            for local, dest in THIRD_PARTY.items():
                self.assertEqual(sd.read(dest), (self.root / local).read_bytes())
            # Exactamente 9 NROs, sin sorpresas.
            sd_nros = sorted(n for n in sd.namelist() if n.endswith('.nro'))
            self.assertEqual(len(sd_nros), 9)
            self.assertTrue(set(src.namelist()).issubset(set(sd_nros)))
            self.assertTrue(set(THIRD_PARTY.values()).issubset(set(sd_nros)))
            # Recursos RetroArch presentes.
            self.assertTrue(sd.read('switch/NUPlay/licenses/sd/libretro-core-info.txt'))
            self.assertEqual(sd.read('switch/retroarch/database/rdb/db'), b'data')
        # SHA256SUMS: 2 líneas (components + SD), ambas válidas.
        sums = (self.dist / 'SHA256SUMS').read_text().splitlines()
        self.assertEqual(len(sums), 2)
        subprocess.run(['sha256sum', '-c', 'SHA256SUMS'], cwd=self.dist, check=True)
        # validation.json: 9 NROs reportados.
        report = json.loads((self.dist / 'validation.json').read_text())
        self.assertEqual(len(report['nro_sha256']), 9)
        self.assertEqual(set(report['nro_sha256']),
                         set(src.namelist()) | set(THIRD_PARTY.values()))

    def test_sha256sums_exact(self):
        self.package()
        components = next(self.dist.glob('*-components.zip'))
        sd = next(self.dist.glob('*-SD.zip'))
        lines = (self.dist / 'SHA256SUMS').read_text().splitlines()
        self.assertIn(hashlib.sha256(components.read_bytes()).hexdigest()
                      + '  ' + components.name, lines)
        self.assertIn(hashlib.sha256(sd.read_bytes()).hexdigest()
                      + '  ' + sd.name, lines)

    # ------------------------------------------------------------------ #
    # Recursos RetroArch: integridad, rutas inseguras, duplicados
    # ------------------------------------------------------------------ #
    def test_bad_resources(self):
        self.package()
        dest = next(self.dist.glob('*-SD.zip'))
        old = dest.read_bytes()
        # Corrupción por tamaño: mismo bytes, contenido distinto → SHA falla.
        self.assets.write_bytes(bytes(self.assets.stat().st_size))
        self.package(False)
        # Sin root "assets" → "Expected a single RetroArch data root".
        self.fixture([])
        self.package(False)
        # Path traversal dentro del ZIP de RetroArch.
        self.fixture(['database/db', 'info/core', 'assets/../escape'])
        self.package(False)
        # Duplicado solo distinguible por mayúsculas.
        self.fixture(['database/db', 'info/core', 'assets/font', 'assets/FONT'])
        self.package(False)
        # El paquete anterior no se toca en ningún caso de fallo.
        self.assertEqual(old, dest.read_bytes())

    # ------------------------------------------------------------------ #
    # Componentes: ZIP corrupto, preservación
    # ------------------------------------------------------------------ #
    def test_bad_components(self):
        self.package()
        dest = next(self.dist.glob('*-SD.zip'))
        old = dest.read_bytes()
        next(self.dist.glob('*-components.zip')).write_bytes(b'wrong')
        self.package(False)
        self.assertEqual(old, dest.read_bytes())

    # ------------------------------------------------------------------ #
    # third_party: source ausente → fallo limpio y sin sobrescribir
    # ------------------------------------------------------------------ #
    def test_missing_third_party_source(self):
        self.package()
        dest = next(self.dist.glob('*-SD.zip'))
        old = dest.read_bytes()
        (self.root / 'third_party/sw1/nuplay-switch1.nro').unlink()
        self.package(False)
        self.assertEqual(old, dest.read_bytes())

    # ------------------------------------------------------------------ #
    # NRO no autorizado en el ZIP de componentes → abortar
    # ------------------------------------------------------------------ #
    def test_unexpected_nro_in_components(self):
        self.package()
        dest = next(self.dist.glob('*-SD.zip'))
        old = dest.read_bytes()
        # Rehacer el components.zip añadiendo un NRO no listado en COMPONENTS.
        cpath = next(self.dist.glob('*-components.zip'))
        with zipfile.ZipFile(cpath) as z:
            data = {n: z.read(n) for n in z.namelist()}
        data['switch/NUPlay/rogue.nro'] = self._nro(b'rogue')
        tmp = cpath.with_suffix('.tmp')
        with zipfile.ZipFile(tmp, 'w', zipfile.ZIP_DEFLATED) as z:
            for n, b in data.items():
                z.writestr(n, b)
        tmp.replace(cpath)
        # Actualizar SHA256SUMS para que solo falle el check de "set" de NROs.
        sums = self.dist / 'SHA256SUMS'
        new_hash = hashlib.sha256(cpath.read_bytes()).hexdigest()
        old_lines = sums.read_text().splitlines()
        sums.write_text('\n'.join(
            new_hash + '  ' + cpath.name if line.endswith(cpath.name) else line
            for line in old_lines) + '\n')
        self.package(False)
        self.assertEqual(old, dest.read_bytes())


if __name__ == '__main__':
    unittest.main()
