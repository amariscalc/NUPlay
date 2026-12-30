"""A Switch 2 Edition's NUP file, made here: its upgrade pack told from other add-on content, and laid over the game's files by the
loader's own functions (taken out of game.c, which itself builds only for the console)."""
import pathlib
import re
import struct
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
RUNTIME = ROOT / 'third_party/nx2-flow-loader/loader/runtime'
GAME = (RUNTIME / 'game.c').read_text()


def between(first, last):
    """What game.c has from the struct (or the line) that ends so to the end of a function."""
    at = GAME.index(first)
    at = GAME.rindex('\ntypedef struct {', 0, at) + 1 if first.startswith('}') else at
    return GAME[at:re.compile(r'^\}.*$', re.M).search(GAME, GAME.index(last, at)).end()] + '\n'


def toc(packages):
    """packages: (title, kind, {path: size}) -> a table of contents; each package's files are under a romfs folder of its own."""
    dirs, files, pool, children = [], [], bytearray(), []

    def name(text):
        at = len(pool)
        pool.extend(text.encode())
        return at, len(text)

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

    rows = []
    for title, kind, paths in packages:
        tree = {}
        for path, size in paths.items():
            *up, last = path.split('/')
            at = tree
            for part in up:
                at = at.setdefault(part, {})
            at[last] = size
        rows.append((title, kind, folder('romfs', tree)))
    out = b''.join(struct.pack('<QIIIIB39x', t, 0, 0xFFFFFFFF, r, 0, k) for t, k, r in rows)
    out += b''.join(struct.pack('<IIII8x', *d) for d in dirs)
    out += b''.join(struct.pack('<IIQQQ48x', n, l, size, 0, size) for n, l, size in files)
    out += b''.join(struct.pack('<I', i if k == 'd' else len(dirs) + i) for k, i in children)
    head = b'TOC\x01' + struct.pack('<IQQQQ8x', len(rows), len(dirs), len(files), 0x30 + len(out), len(pool))
    return head + out + bytes(pool)


STUBS = r'''
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nup_title.h"
#include "nup_upgrade.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int64_t s64;
static void nx2_log(const char *f, ...) { (void)f; }
static void *nx2_big_alloc(u64 n, int a) { (void)a; return malloc(n); }
static void nx2_big_free(void *p) { free(p); }
static struct { u8 *toc; const u8 *packages, *dirs, *files, *pool; u64 toc_size, ndirs, nfiles, children_at, pool_size; Nx2NupLayout layout; } nup;
'''
R64 = 'static u64 r64(const u8 *p) { return r32(p) | (u64)r32(p + 4) << 32; }\n'
GROWN = '''static void *big_grown(void *was, u64 had, u64 room, int a) { (void)had, (void)a; return realloc(was, room); }
'''
MAIN = r'''
static u64 size_of(Rom *r, const char *path) {
    u32 at = 0, slot;
    for (const char *p = path;;) {
        const char *e = strchr(p, '/');
        const u32 n = e ? (u32)(e - p) : (u32)strlen(p), i = child_find(r, at, (const u8 *)p, n, e != NULL, &slot);
        if (i == NONE) return 0;
        if (!e) return r->files[i].size;
        at = i, p = e + 1;
    }
}
int main(int c, char **v) {
    static u8 b[1 << 20];
    FILE *f = fopen(v[1], "rb");
    const u64 n = fread(b, 1, sizeof b, f);
    fclose(f);
    Nx2NupLayout l;
    assert(!nx2_nup_layout(b, n, nx2_nup_r32(b + 4), &l) && !nx2_nup_entries_ok(b, n, &l));
    nup.toc = b, nup.toc_size = n, nup.layout = l, nup.ndirs = l.ndirs, nup.nfiles = l.nfiles, nup.children_at = l.children_at;
    nup.packages = b + 0x30, nup.dirs = b + l.dirs_at, nup.files = b + l.files_at, nup.pool = b + l.pool_at;
    static Rom r;
    assert(!rom_init(&r, 1, 0));
    for (u32 k = 0; k < nx2_nup_r32(b + 4); k++) {
        const Package p = nup_package(k);
        const int pack = nx2_nup_upgrade_pack(b, &l, p.romfs);
        printf("%d ", pack);
        if (p.kind != 2 || pack) assert(!lay_nup(&r, p.romfs, 0, 0));
    }
    printf("%u", r.nfiles);
    for (int k = 2; k < c; k++) printf(" %llu", (unsigned long long)size_of(&r, v[k]));
    assert(nx2_edition_program(0x040015100B514001ull) && !nx2_edition_program(0x010015100B514000ull) && !nx2_edition_program(0x040074A01BF12000ull));
    return 0;
}
'''


class NupUpgradeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.base = pathlib.Path(cls.tmp.name)
        code = (STUBS + between('static u32 r32(', 'static u64 r64(').split('static u64 r64(')[0] + R64 + between('} NupFile;', 'static Package nup_package(') +
                GROWN + between('} Dir;', 'static int lay_nup(') + MAIN)
        (cls.base / 'main.c').write_text(code)
        subprocess.run(['gcc', '-std=gnu11', '-Wall', '-Werror', '-Wno-unused', '-fsanitize=address,undefined', '-I', RUNTIME, '-o',
                        cls.base / 'lay', cls.base / 'main.c'], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def lay(self, packages, *paths):
        (self.base / 'toc').write_bytes(toc(packages))
        env = {'ASAN_OPTIONS': 'detect_leaks=0'}
        return subprocess.run([self.base / 'lay', self.base / 'toc', *paths], check=True, capture_output=True, text=True, env=env).stdout

    GAME_FILES = {'System/AddressTable/nx.atbl': 1, 'System/HeapSize/Product.Nin_NX_NVN.HeapDef.byml.zs': 2, 'Pack/A.pack': 3}

    def test_the_pack_goes_over_the_game(self):
        pack = {'System/AocUpgradeVersion.txt': 9, 'System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs': 7, 'Pack/A.pack': 8}
        other = {'Pack/A.pack': 50, 'Extra.bin': 51}
        out = self.lay([(0x010015100B514000, 0, self.GAME_FILES), (0x040015100B514001, 0, {'System/RegionLangMask.txt': 4}),
                        (0x010015100B515001, 2, pack), (0x010015100B515002, 2, other)],
                       'Pack/A.pack', 'System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs', 'System/AddressTable/nx.atbl', 'Extra.bin')
        self.assertEqual(out, '0 0 1 0 6 8 7 1 0')

    def test_the_other_spelling_and_no_pack(self):
        self.assertEqual(self.lay([(1, 0, self.GAME_FILES), (2, 2, {'System/AoCUpgradeVersion.txt': 1})]), '0 1 4')
        self.assertEqual(self.lay([(1, 0, self.GAME_FILES), (2, 2, {'AocUpgradeVersion.txt': 1, 'System/Version.txt': 1})]), '0 0 3')


if __name__ == '__main__':
    unittest.main()
