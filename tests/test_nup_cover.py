"""Where NUPlay finds the picture of a Switch 2 game (artwork.h, nup_cover.h), with NUP files made here."""
import pathlib
import struct
import subprocess
import tempfile
import unittest
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[1]
MAIN = r'''
#define _GNU_SOURCE
#define HOST_TEST
#define NX2_STB_IMAGE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <zstd.h>
typedef int Hash;
static void start(Hash *h){(void)h;} static void update(Hash *h,const void *p,size_t n){(void)h;(void)p;(void)n;}
static void finish(Hash *h,unsigned char *o){(void)h;memset(o,0,32);}
#define TOC_CAP (64u<<20)
static uint32_t le32(const uint8_t *p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const uint8_t *p){return le32(p)|(uint64_t)le32(p+4)<<32;}
static int within(uint64_t o,uint64_t n,uint64_t z){return o<=z&&n<=z-o;}
#define T(s) (s)
#include "artwork.h"
#include "games.h"
#include "nup_cover.h"
int main(int c,char **v){(void)c;static Artwork a;int ok=cover_find(v[1],&a);
 printf("%d %d %06x %s",ok,a.art,a.art?a.pixels[0]&0xFFFFFF:0,a.title);
 GNup n;if(!g_open(&n,v[1])){uint64_t t[8];int k=nc_titles(&n,t,8);for(int i=0;i<k;i++)printf(" %016llx",(unsigned long long)t[i]);}g_close(&n);return 0;}
'''


def png(color):
    """A picture of one colour, 0xBBGGRR as the pixels are read."""
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = (b'\0' + color.to_bytes(3, 'little') * 4) * 4
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 4, 4, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')


def facts(*records):
    return b''.join(struct.pack('<HHI', t, 0, len(b)) + b for t, b in records)


def icons(**tags):
    return b''.join(bytes([len(t)]) + t.replace('_', '-').encode() + struct.pack('<I', len(b)) + b for t, b in tags.items())


def nup(packages):
    """packages: (title, kind, metadata, {file beside exefs and romfs: bytes, or a folder})"""
    dirs, files, pool, children, blob = [], [], bytearray(), [], bytearray()

    def name(text):
        pool.extend(text.encode())
        return len(pool) - len(text), len(text)

    def folder(text, tree):
        me = len(dirs)
        dirs.append(None)
        nodes = []
        for key, value in tree.items():
            if isinstance(value, dict):
                nodes.append(('d', folder(key, value)))
            else:
                files.append((*name(key), value))
                nodes.append(('f', len(files) - 1))
        dirs[me] = (*name(text), len(children), len(nodes))
        children.extend(nodes)
        return me

    roots = [folder('', tree) for *_, tree in packages]
    size = 0x30 + 0x40 * len(packages) + 0x18 * len(dirs) + 0x50 * len(files) + 4 * len(children)
    toc_size = size + len(pool)
    blob_at = (128 + toc_size + 15) & ~15

    def keep(data):
        blob.extend(data)
        return blob_at + len(blob) - len(data)

    out = b''.join(struct.pack('<QIIIIB7xQI20x', t, r, 0xFFFFFFFF, 0xFFFFFFFF, 0, k, keep(m) if m else 0, len(m))
                   for (t, k, m, _), r in zip(packages, roots))
    out += b''.join(struct.pack('<IIII8x', *d) for d in dirs)
    out += b''.join(struct.pack('<IIQQQ48x', n, l, len(b), keep(b), len(b)) for n, l, b in files)
    out += b''.join(struct.pack('<I', i if k == 'd' else len(dirs) + i) for k, i in children)
    toc = b'TOC\x01' + struct.pack('<IQQQQ8x', len(packages), len(dirs), len(files), size, len(pool)) + out + bytes(pool)
    whole = blob_at + len(blob)
    head = b'NUP\x01' + struct.pack('<IQQ32xQQII', 0x10080, 128, len(toc), blob_at, whole, len(packages), 0)
    return head.ljust(128, b'\0') + toc.ljust(blob_at - 128, b'\0') + bytes(blob)


GAME, UPDATE, EDITION, PACK = 0x010015100B514000, 0x010015100B514800, 0x040015100B514000, 0x040015100B515001
RED, GREEN, BLUE = 0x0000FF, 0x00FF00, 0xFF0000


class NupCoverTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.base = pathlib.Path(cls.tmp.name)
        (cls.base / 'main.c').write_text(MAIN)
        zstd = ROOT / 'third_party/zstd-v1.5.7/lib'
        subprocess.run(['gcc', '-std=gnu11', '-w', '-DZSTD_DISABLE_ASM=1', '-fsanitize=address,undefined', '-I', ROOT / 'source/v29', '-I', ROOT / 'third_party/stb-nx2',
                        '-I', zstd, '-o', cls.base / 'cover', cls.base / 'main.c', *zstd.glob('common/*.c'), *zstd.glob('decompress/*.c'), '-lm'], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def cover(self, packages, name='Game.nup'):
        path = self.base / name
        path.write_bytes(nup(packages) if isinstance(packages, list) else packages)
        return subprocess.run([self.base / 'cover', path], check=True, capture_output=True, text=True).stdout

    def test_the_first_package_has_it(self):
        self.assertTrue(self.cover([(GAME, 0, facts((1, b'META'), (3, png(RED)), (5, b'One')), {}),
                                    (EDITION, 0, facts((3, png(BLUE)), (5, b'Two')), {})]).startswith('1 1 0000ff One'))

    def test_another_package_has_it(self):
        for kind in (0, 1, 2):
            out = self.cover([(GAME, 0, b'', {}), (UPDATE, kind, facts((3, png(GREEN)), (5, b'Wonder')), {})])
            self.assertTrue(out.startswith('1 1 00ff00 ' + ('Wonder' if kind < 2 else ' ')), out)

    def test_the_games_name_can_be_in_the_update(self):
        self.assertTrue(self.cover([(GAME, 0, facts((3, png(RED))), {}), (UPDATE, 1, facts((5, b'Wonder')), {})]).startswith('1 1 0000ff Wonder'))

    def test_an_icon_for_each_language(self):
        both = icons(ja=png(RED), en_US=png(GREEN))
        self.assertTrue(self.cover([(GAME, 0, facts((1, b'META'), (10, both)), {})]).startswith('1 1 00ff00'))
        self.assertTrue(self.cover([(GAME, 0, facts((0, b'META'), (9, both)), {})]).startswith('1 1 00ff00'))
        self.assertTrue(self.cover([(GAME, 0, facts((10, icons(ja=png(RED), fr=png(BLUE)))), {})]).startswith('1 1 0000ff'))

    def test_a_file_beside_the_games_folders(self):
        self.assertTrue(self.cover([(GAME, 0, b'', {'icon.jpg': png(BLUE)})]).startswith('1 1 ff0000'))
        self.assertTrue(self.cover([(GAME, 0, b'', {}), (EDITION, 0, b'', {'control': {'control.nacp': b'x' * 99, 'icon_Japanese.dat': png(RED),
                                                                                   'icon_AmericanEnglish.dat': png(GREEN)}})]).startswith('1 1 00ff00'))

    def test_the_users_own_goes_first(self):
        (self.base / 'covers').mkdir()
        (self.base / 'covers/Mine.png').write_bytes(png(BLUE))
        (self.base / 'covers/Bad.png').write_bytes(b'\x89PNG\r\n\x1a\nnot one')
        packages = [(GAME, 0, facts((3, png(RED))), {})]
        self.assertTrue(self.cover(packages, 'Mine.nup').startswith('1 1 ff0000'))
        self.assertTrue(self.cover(packages, 'Bad.nup').startswith('1 1 0000ff'))

    def test_none_and_the_numbers_the_console_is_asked_for(self):
        self.assertEqual(self.cover([(GAME, 0, b'', {}), (EDITION, 0, b'', {}), (PACK, 2, b'', {})]),
                         f'1 0 000000  {GAME:016x} {EDITION:016x}')

    def test_damaged_files(self):
        good = nup([(GAME, 0, facts((3, png(RED)), (10, icons(ja=png(RED)))), {'icon.jpg': png(BLUE)})])
        for at in range(128, len(good), 7):
            bad = bytearray(good)
            bad[at] ^= 0xFF
            self.cover(bytes(bad))


if __name__ == '__main__':
    unittest.main()
