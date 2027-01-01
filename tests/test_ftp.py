"""The FTP server of source/v29/ftp.h, built for this computer and used through ftplib."""
import ftplib
import io
import os
import pathlib
import struct
import subprocess
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
MAIN = r'''
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "lang.h"
#include "ftp.h"
int main(int argc,char **argv){static Ftp s;int port=argc>2?atoi(argv[2]):0;
 for(;port<65000;port++)if(ftp_start(&s,argv[1],port))break;
 printf("%d\n",port);fflush(stdout);
 for(double end=ftp_now()+60;ftp_now()<end;)ftp_poll(&s,.02);
 ftp_stop(&s);return 0;}
'''


def nup(size):
    return b'NUP\x01' + bytes(60) + struct.pack('<Q', size) + os.urandom(size - 72)


class FtpTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        base = pathlib.Path(cls.tmp.name)
        (base / 'main.c').write_text(MAIN)
        subprocess.run(['gcc', '-w', '-I', ROOT / 'source/v29', '-o', base / 'ftp', base / 'main.c'], check=True)
        cls.sd = base / 'sd'
        (cls.sd / 'switch/GAMES/.nx2').mkdir(parents=True)
        (base / 'secret.txt').write_text('outside')
        cls.server = subprocess.Popen([base / 'ftp', cls.sd, '20021'], stdout=subprocess.PIPE, text=True)
        cls.port = int(cls.server.stdout.readline())

    @classmethod
    def tearDownClass(cls):
        cls.server.kill()
        cls.server.wait()
        cls.server.stdout.close()
        cls.tmp.cleanup()

    def setUp(self):
        self.ftp = ftplib.FTP()
        self.ftp.connect('127.0.0.1', self.port, timeout=10)
        self.ftp.login()
        self.addCleanup(self.ftp.close)

    def put(self, path, data, **kw):
        return self.ftp.storbinary('STOR ' + path, io.BytesIO(data), **kw)

    def get(self, path, **kw):
        out = io.BytesIO()
        self.ftp.retrbinary('RETR ' + path, out.write, **kw)
        return out.getvalue()

    def test_root_and_folders(self):
        self.assertEqual(self.ftp.pwd(), '/')
        self.assertIn('switch', self.ftp.nlst())
        self.ftp.cwd('switch/GAMES')
        self.assertEqual(self.ftp.pwd(), '/switch/GAMES')
        self.assertIn('.nx2', self.ftp.nlst())
        self.assertEqual(dict(self.ftp.mlsd())['.nx2']['type'], 'dir')
        lines = []
        self.ftp.retrlines('LIST -la', lines.append)
        self.assertTrue(any(l.startswith('d') and l.endswith(' .nx2') for l in lines))
        self.ftp.cwd('..')
        self.assertEqual(self.ftp.pwd(), '/switch')
        self.assertRaises(ftplib.error_perm, self.ftp.cwd, 'nope')

    def test_nothing_above_the_card(self):
        self.ftp.cwd('/../../..')
        self.assertEqual(self.ftp.pwd(), '/')
        for path in ('../secret.txt', '/switch/../../secret.txt', '..\\secret.txt'):
            self.assertRaises(ftplib.error_perm, self.get, path)

    def test_files_both_ways(self):
        data = os.urandom(20_000_000)
        self.put('/switch/ñandú con espacios.bin', data)
        self.assertEqual(self.get('/switch/ñandú con espacios.bin'), data)
        self.assertEqual(self.get('/switch/ñandú con espacios.bin', rest=19_000_000), data[19_000_000:])
        self.put('/switch/ñandú con espacios.bin', b'')
        self.assertEqual(self.get('/switch/ñandú con espacios.bin'), b'')
        self.put('/switch/ñandú con espacios.bin', b'short')
        self.assertEqual(self.ftp.size('/switch/ñandú con espacios.bin'), 5)
        self.ftp.delete('/switch/ñandú con espacios.bin')
        self.assertEqual(list(self.sd.rglob('*.bin')), [])

    def test_make_rename_remove(self):
        self.ftp.mkd('/a')
        self.ftp.mkd('/a/b')
        self.put('/a/b/x.txt', b'1')
        self.put('/a/y.txt', b'2')
        self.assertRaises(ftplib.error_perm, self.ftp.rename, '/a/b/x.txt', '/a/y.txt')
        self.ftp.rename('/a/b/x.txt', '/a/z.txt')
        self.ftp.rename('/a/b', '/a/c')
        self.assertRaises(ftplib.error_perm, self.ftp.rmd, '/a')
        self.assertRaises(ftplib.error_perm, self.ftp.rmd, '/')
        self.assertRaises(ftplib.error_perm, self.ftp.delete, '/a')
        self.assertEqual(sorted(self.ftp.nlst('/a')), ['c', 'y.txt', 'z.txt'])
        for f in ('/a/y.txt', '/a/z.txt'):
            self.ftp.delete(f)
        self.ftp.rmd('/a/c')
        self.ftp.rmd('/a')

    def test_game_broken_and_resumed(self):
        data, games = nup(5_000_000), self.sd / 'switch/GAMES'
        self.ftp.cwd('/switch/GAMES')
        self.put('g.nup', data[:2_000_000])
        self.assertEqual([p.name for p in games.glob('g.*')], ['g.nup.part'])
        self.assertEqual(self.ftp.size('g.nup'), 2_000_000)
        self.put('g.nup', data[2_000_000:], rest=2_000_000)
        self.assertEqual((games / 'g.nup').read_bytes(), data)
        self.assertEqual([p.name for p in games.glob('g.*')], ['g.nup'])
        self.ftp.delete('g.nup')

    def test_game_that_does_not_fit(self):
        huge = b'NUP\x01' + bytes(60) + struct.pack('<Q', 1 << 60) + bytes(1000)
        with self.assertRaisesRegex(ftplib.error_perm, '552'):
            self.put('/switch/GAMES/huge.nup', huge)
        self.assertEqual(list((self.sd / 'switch/GAMES').glob('huge*')), [])
        self.assertIn('switch', self.ftp.nlst('/'))

    def test_browse_while_sending(self):
        other = ftplib.FTP()
        other.connect('127.0.0.1', self.port, timeout=10)
        other.login()
        conn = other.transfercmd('STOR /big.bin')
        conn.sendall(bytes(1_000_000))
        time.sleep(.1)
        self.assertIn('big.bin', self.ftp.nlst())
        self.assertRaises(ftplib.error_temp, self.ftp.delete, '/big.bin')
        conn.close()
        self.assertTrue(other.voidresp().startswith('226'))
        other.quit()
        self.ftp.delete('/big.bin')

    def test_cloud_account_directories_are_private(self):
        for name in ("green-nx", "SwitchNOW", "OpenNOWSwitch", "akira", "moonlight-nx2", "super-moonlight-nx2", "con-nx2"):
            folder = self.sd / "switch" / name
            folder.mkdir(exist_ok=True)
            (folder / "token.txt").write_text("synthetic-secret")
            path = "/switch/" + name
            self.assertNotIn(name, self.ftp.nlst("/switch"))
            for alias in (path, path.upper(), "/switch/GAMES/../" + name, path + "."):
                with self.assertRaises(ftplib.error_perm):
                    self.ftp.cwd(alias)
                with self.assertRaises(ftplib.error_perm):
                    self.get(alias + "/token.txt")
                with self.assertRaises(ftplib.error_perm):
                    self.put(alias + "/token.txt", b"changed")
            self.assertRaises(ftplib.error_perm, self.ftp.rename, path, "/exposed")
            self.assertEqual((folder / "token.txt").read_text(), "synthetic-secret")
        self.assertRaises(ftplib.error_perm, self.ftp.rename, "/switch", "/exposed")
        self.assertRaises(ftplib.error_perm, self.ftp.cwd, "/switch/SWITCH~1")
        self.assertIn("GAMES", self.ftp.nlst("/switch"))

    def test_many_files(self):
        folder = self.sd / 'many'
        folder.mkdir()
        for i in range(3000):
            (folder / f'{i:04}.dat').touch()
        self.assertEqual(len(self.ftp.nlst('/many')), 3000)


if __name__ == '__main__':
    unittest.main()
