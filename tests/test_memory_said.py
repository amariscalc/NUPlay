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
 /* the console of 2026-12-31: a total of 128 + told + 3072 MB, of which nnCompat keeps 3072 + 512 */
 uint64_t told=nx2_switch_told(MB(4714)),avail=MB(128)+told+MB(3072)-MB(3072)-MB(512);
 assert(avail==MB(3285));
 assert(nx2_switch_told(MB(2000))==MB(2000));                      /* never more than there was */
 uint64_t heap=avail-MB(74)-MB(1750);
 assert(heap>=MB(1212));                                           /* its fixed heaps fit */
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
