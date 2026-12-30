"""The memory a Switch game with a table of heaps is told of (memory_said.h)."""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
MAIN = r'''
#include <assert.h>
#include "memory_said.h"
#define MB(n) ((uint64_t)(n)<<20)
int main(void){
 /* as in the log of 2026-12-30: 4714 MB told, 1750 apart, modules of 72 MB with 2 to spare */
 uint64_t told=nx2_switch_told(MB(4714),MB(72),MB(1750));
 assert(told<=MB(3213)&&told>MB(3210));
 assert(nx2_switch_told(MB(2000),MB(72),MB(1750))==MB(2000));      /* never more than there was */
 assert(nx2_switch_told(MB(4714),MB(72),MB(3100))==MB(4714));      /* no room for a heap: left alone */
 uint64_t heap=told-MB(1750);
 nx2_memory_info a={MB(3285),heap+MB(128),heap,0,MB(128),MB(1),1};
 assert(nx2_memory_said(&a,MB(72)));
 assert(a.available==MB(3285)&&a.program==MB(72)&&a.used==heap+MB(72)&&a.heap==heap);
 assert(a.program+a.heap+MB(1750)<=a.available);                   /* everything fits */
 assert(!nx2_memory_said(&a,MB(72)));                              /* a right answer is left as it is */
 nx2_memory_info b={MB(6000),MB(100),heap,0,(uint64_t)-MB(500),0,1};  /* a program "below nothing" */
 nx2_memory_said(&b,MB(72));
 assert(b.available==MB(3285)&&b.program==MB(72)&&b.used==heap+MB(72));
 return 0;}
'''


class MemorySaidTest(unittest.TestCase):
    def test_memory(self):
        with tempfile.TemporaryDirectory() as folder:
            base = pathlib.Path(folder)
            (base / 'main.c').write_text(MAIN)
            subprocess.run(['gcc', '-Wall', '-Werror', '-Wno-overflow', '-I', ROOT / 'third_party/nx2-flow-loader/loader/runtime',
                            '-o', base / 'memory', base / 'main.c'], check=True)
            subprocess.run([base / 'memory'], check=True)


if __name__ == '__main__':
    unittest.main()
