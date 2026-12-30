"""Which NUP files the game loader runs with the console's code for Switch games (nup_title.h), on synthetic main.npdm files."""
import pathlib
import struct
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
RUNTIME = ROOT / 'third_party/nx2-flow-loader/loader/runtime'
MAIN = r'''
#include <stdio.h>
#include "nup_title.h"
int main(int argc,char **argv){static uint8_t b[4096];(void)argc;FILE *f=fopen(argv[1],"rb");size_t n=fread(b,1,sizeof b,f);fclose(f);
 uint64_t id=nx2_npdm_program_id(b,n);printf("%016llx %d\n",(unsigned long long)id,nx2_switch_program(id));return 0;}
'''


def npdm(program_id):
    head = bytearray(0x80)
    head[:4] = b'META'
    head[0x0C] = 0x27
    struct.pack_into('<II', head, 0x70, 0x80, 0x40)
    aci = bytearray(0x40)
    aci[:4] = b'ACI0'
    struct.pack_into('<Q', aci, 0x10, program_id)
    return bytes(head + aci)


class NupProgramTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.base = pathlib.Path(cls.tmp.name)
        (cls.base / 'main.c').write_text(MAIN)
        subprocess.run(['gcc', '-Wall', '-Werror', '-I', RUNTIME, '-o', cls.base / 'program', cls.base / 'main.c'], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def said(self, data):
        (self.base / 'main.npdm').write_bytes(data)
        return subprocess.run([self.base / 'program', self.base / 'main.npdm'], check=True, capture_output=True, text=True).stdout.split()

    def test_switch_program(self):
        self.assertEqual(self.said(npdm(0x010015100B514000)), ['010015100b514000', '1'])

    def test_switch_2_programs(self):
        for program in (0x040015100B514001, 0x04004D300C5AE001):
            self.assertEqual(self.said(npdm(program)), [f'{program:016x}', '0'])

    def test_unreadable_is_left_as_it_was(self):
        good = npdm(0x010015100B514000)
        for data in (b'', good[:0x7F], good[:0x90], b'XXXX' + good[4:]):
            self.assertEqual(self.said(data), ['0' * 16, '0'])


if __name__ == '__main__':
    unittest.main()
