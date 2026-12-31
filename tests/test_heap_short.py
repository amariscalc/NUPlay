"""A heap with a hole, for a game that asks for more than there is (heap_short.h, and svc.c's short_heap against a made-up kernel)."""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
RUNTIME = ROOT / 'third_party/nx2-flow-loader/loader/runtime'
SVC = (RUNTIME / 'svc.c').read_text()
CODE = SVC[SVC.index('static u64 short_base;'):SVC.index('#endif\n\nu64 nx2_heap_left')]
MAIN = r'''
#include <assert.h>
#include <stdio.h>
#include "heap_short.h"
typedef uint64_t u64;typedef uint32_t u32;typedef uint32_t Result;
typedef struct {u64 addr,size;u32 type;} MemoryInfo;
enum {MemType_Unmapped,CUR_PROCESS_HANDLE=1,InfoType_AliasRegionAddress=2,InfoType_AliasRegionSize=3,InfoType_TotalMemorySize=6,InfoType_UsedMemorySize=7};
#define R_FAILED(r) ((r)!=0)
#define nx2_log(...) ((void)0)
#define MB(n) ((u64)(n)<<20)
static const u64 region=0x1000000000,room=MB(65536);
static u64 total,used,refuse_after;
static struct {u64 at,size;} maps[64];static int n;
static Result svcGetInfo(u64 *o,int t,int h,u64 s){(void)h;(void)s;*o=t==2?region:t==3?room:t==6?total:used;return 0;}
static Result svcMapPhysicalMemory(void *p,u64 size){
 u64 at=(u64)p;assert(at>=region&&at+size<=region+room);
 if(used+size>total||used+size>refuse_after)return 0x10801;
 for(int i=0;i<n;i++)assert(at+size<=maps[i].at||at>=maps[i].at+maps[i].size);
 maps[n].at=at;maps[n++].size=size;used+=size;return 0;}
static Result svcUnmapPhysicalMemory(void *p,u64 size){for(int i=0;i<n;i++)if(maps[i].at==(u64)p){assert(maps[i].size==size);used-=size;maps[i]=maps[--n];return 0;}assert(0);return 1;}
static Result svcQueryMemory(MemoryInfo *m,u32 *pi,u64 at){
 *pi=0;u64 low=0,high=1ull<<39;
 for(int i=0;i<n;i++){u64 a=maps[i].at,b=a+maps[i].size;if(at>=a&&at<b){m->addr=a;m->size=b-a;m->type=5;return 0;}
  if(b<=at&&b>low)low=b;if(a>at&&a<high)high=a;}
 m->addr=low;m->size=high-low;m->type=MemType_Unmapped;return 0;}
@CODE@
static int there(u64 at){for(int i=0;i<n;i++)if(at>=maps[i].at&&at<maps[i].at+maps[i].size)return 1;return 0;}
int main(void){
 const u64 asked=0x22d800000;                               /* Breath of the Wild's, and the console of 2026-12-31 */
 total=MB(8896);used=MB(220);refuse_after=~0ull;
 maps[n].at=region+MB(100)+0x1000;maps[n++].size=0x1000;     /* the SDK's own page */
 u64 at=short_heap(asked);
 assert(at&&!(at%MB(2))&&at>=region+MB(102)&&at+asked<=region+room);
 assert(total-used==MB(16));                                /* what is left to the SDK */
 assert(there(at)&&there(at+asked-1)&&there(at+asked-MB(128))&&!there(at+asked-MB(128)-1));
 u64 none=0;for(u64 k=0;k<asked;k+=MB(2))none+=!there(at+k);
 assert(none*2==8920-8660);
 /* refused half way: everything is given back */
 n=0;used=MB(220);refuse_after=MB(4000);assert(!short_heap(asked)&&n==0&&used==MB(220));
 /* started over a Switch game, far too little: refused with nothing mapped */
 refuse_after=~0ull;total=MB(6900);assert(!short_heap(asked)&&n==0);
 /* enough for all of it: no hole */
 total=MB(9400);nx2_short_heap p;assert(nx2_short_heap_plan(&p,asked,MB(9180))&&!p.hole&&p.head==asked&&!p.tail);
 assert(short_heap(asked)&&total-used==MB(9180)-asked);
 assert(!nx2_short_heap_plan(&p,asked+4096,MB(9180)));
 assert(nx2_short_heap_program(0x04007ef00011e001)&&!nx2_short_heap_program(0x040015100b514001));
 (void)short_base;return 0;}
'''


class HeapShortTest(unittest.TestCase):
    def test_heap(self):
        with tempfile.TemporaryDirectory() as folder:
            base = pathlib.Path(folder)
            (base / 'main.c').write_text(MAIN.replace('@CODE@', CODE))
            subprocess.run(['gcc', '-Wall', '-Wno-misleading-indentation', '-g', '-I', RUNTIME, '-o', base / 'heap', base / 'main.c'], check=True)
            subprocess.run([base / 'heap'], check=True)


if __name__ == '__main__':
    unittest.main()
