"""A cover chosen from the card, and the original restored (pick.h): NUPlay's own menu and browser, built for this computer, on a card
made here. The console's functions they need are left out (STUBS)."""
import hashlib
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, str(pathlib.Path(__file__).parent))
from test_nup_cover import BLUE, GAME, GREEN, RED, ROOT, facts, nup, png

SWITCH = r'''
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;typedef int32_t s32;typedef int64_t s64;typedef u32 Result;typedef u32 Handle;typedef int Thread;
#define R_SUCCEEDED(r) ((r)==0)
#define R_FAILED(r) ((r)!=0)
#define MAKERESULT(a,b) (((a)&0x1FF)|((b)&0x1FFF)<<9)
enum {Module_Libnx=345,LibnxError_OutOfMemory=2};
enum {UsbState_Detached,UsbState_Attached,UsbState_Powered,UsbState_Default,UsbState_Address,UsbState_Configured,UsbState_Suspended};
'''
STUBS = r'''
static void cover_load(void){current_art=art_get(selected);}static void input_log(const char *a,uint64_t b,int c,int d){(void)a;(void)b;(void)c;(void)d;}
static int fop_ask_name(char *o,size_t c){(void)o;(void)c;return 0;}static void fop_waiting(void){}static int ns1_put_back_waits(void){return 0;}
void mtpGetProgress(MtpProgress *o){(void)o;}static int present(void){return 1;}static int home_play(const HomeGame *g){(void)g;return 0;}static void pop_deleted(void){}
static void fold_use(const char *d){(void)d;}static void fold_leave(void){}static void change_tab(int t){tab=t;}static void select_archive(int i){selected=i;}
'''
MAIN = r'''
#define A HidNpadButton_A
static void go(int what){int row[POP_ROWS],n=pop_rows(row);pop_pos=0;while(pop_pos<n&&row[pop_pos]!=what)pop_pos++;if(pop_pos==n){puts("no such row");exit(1);}pop_keys(A,0,0);draw();}
static void at(const char *name){fold_pos=0;while(fold_pos<fold_n&&strcmp(fold_names[fold_pos].name,name))fold_pos++;if(fold_pos==fold_n){printf("no %s\n",name);exit(1);}fold_keys(A,0,0);draw();}
/* the cover on the first screen (its middle and its left edge) and the one in its console's list */
static void say(const char *what,const HomeGame *g){
 EmuCover c={0};home_covers_drop();home_cover_load(&c,g);const Artwork *a=g->where==HOME_SW2?art_get(selected):g->where==HOME_SW1?ns1_cover(ns1_pos,0):NULL;
 printf("%s %06x %06x %06x %d\n",what,c.px?c.px[c.h/2*c.w+c.w/2]&0xFFFFFF:0,c.px?c.px[c.h/2*c.w]&0xFFFFFF:0,a&&a->art?a->pixels[THUMB*THUMB/2+THUMB/2]&0xFFFFFF:0,pop_orig);free(c.px);}
static void choose(const char *name){
 go(POP_PICK);if(!fold_on||!fold_pick)exit(2);
 if(!fold_dir[0])at("Pictures");for(int i=0;i<fold_n;i++)printf("%s ",fold_names[i].name);
 at(name);printf("%d%d%d ",pk,pk_whole,pk_square);}
static void game(void){
 HomeGame g;draw();pop_open();g=pop_game;say("before",&g);
 choose("bad.png");fold_keys(A,0,0);
 at("tall.png");fold_keys(A,0,0);draw();pop_open();say("whole",&g);
 choose("tall.png");pk_pos=0;fold_keys(A,0,0);pk_pos=1;fold_keys(A,0,0);if(fold_on)exit(3);pop_open();say("filled",&g);
 choose("square.JPG");fold_keys(HidNpadButton_B,0,0);if(pk||!fold_on)exit(4);fold_keys(HidNpadButton_B,0,0);fold_keys(HidNpadButton_B,0,0);if(fold_on)exit(5);
 pop_open();go(POP_ORIG);if(pop!=POP_MENU)exit(6);{int row[POP_ROWS];pop_rows(row);if(row[pop_pos]!=POP_PICK)exit(7);}
 say("restored",&g);pop=POP_NONE;}
int main(int c,char **v){
 (void)c;if(!graphics_init())return 1;ui_lang=LANG_ES;content_focus=1;
 if(!strcmp(v[1],"sw2")){tab=0;archives_read();selected=atoi(v[2]);cover_load();game();}
 else if(!strcmp(v[1],"sw1")){tab=SWITCH1_TAB;ns1_refresh_ui();ns1_pos=0;if(!ns1_count)return 8;game();}
 else if(!strcmp(v[1],"emu")){tab=EMU_TAB;emu_sys=0;emu_refresh();emu_top=0;if(!emu_list.n)return 9;game();}
 else{  /* a camera's picture held on its side, in both orders of bytes; and one cut short */
  uint8_t j[64]={0xFF,0xD8,0xFF,0xE1,0,34,'E','x','i','f',0,0,'M','M',0,42,0,0,0,8,0,1,1,0x12,0,3,0,0,0,1,0,6},k[64]={0xFF,0xD8,0xFF,0xE1,0,34,'E','x','i','f',0,0,'I','I',42,0,8,0,0,0,1,0,0x12,1,3,0,1,0,0,0,8};
  printf("%d %d",pick_turn(j,64),pick_turn(k,64));for(size_t n=0;n<40;n++){uint8_t *q=malloc(n?n:1);memcpy(q,j,n);if(n<30&&pick_turn(q,n)!=1)return 9;free(q);}
  uint8_t px[2*3*4];for(int i=0;i<6;i++)px[i*4]=(uint8_t)i;  /* 0 1 / 2 3 / 4 5 */
  for(int t=1;t<=8;t++){PickSrc s={px,2,3,t,t>4?3:2,t>4?2:3};putchar(' ');for(int y=0;y<s.th;y++)for(int x=0;x<s.tw;x++)printf("%d",pick_at(&s,x,y)[0]);}}
 return 0;}
'''


def picture(w, h, middle, edge):
    """A PNG: `edge` at the ends of its longer side (a quarter of it each), `middle` between."""
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = b''.join(b'\0' + (middle if h // 4 <= y < h - h // 4 else edge).to_bytes(3, 'little') * w for y in range(h))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')


def signed(data):  # the table's sum in the header, which artwork.h checks
    size = struct.unpack_from('<Q', data, 16)[0]
    return data[:24] + hashlib.sha256(data[128:128 + size]).digest() + data[56:]


class PickCoverTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.base = pathlib.Path(cls.tmp.name)
        source = (ROOT / 'source/v29/inspector_hybrid.c').read_text()
        parts = [re.search(p, source, re.M | re.S)[0] for p in (r'^static void archives_read\(void\)\{[^\n]*$', r'^static int pop_keys\(uint64_t k,int dx,int dy\)\{.*?^\}$')]
        (cls.base / 'switch.h').write_text(SWITCH)
        (cls.base / 'main.c').write_text('#include <stdint.h>\nstatic void cover_load(void);static void input_log(const char *a,uint64_t b,int c,int d);\n#define main preview\n'
                                         '#include "inspector_hybrid.c"\n#undef main\n' + STUBS + '\n'.join(parts) + MAIN)
        zstd = ROOT / 'third_party/zstd-v1.5.7/lib'
        subprocess.run(['gcc', '-std=gnu11', '-w', '-Werror=implicit-function-declaration', '-DHOST_TEST', '-DUI_PREVIEW', '-DNX2_STB_IMAGE', '-DZSTD_DISABLE_ASM=1',
                        '-fsanitize=address,undefined', '-I', cls.base, '-I', ROOT / 'source/v29', '-I', ROOT / 'third_party/stb-nx2', '-I', zstd, '-o', cls.base / 'pick',
                        cls.base / 'main.c', *zstd.glob('common/*.c'), *zstd.glob('decompress/*.c'), '-Wl,--unresolved-symbols=ignore-all', '-lcrypto', '-lm'], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(dir=self.base)
        self.addCleanup(self.tmp.cleanup)
        self.card = pathlib.Path(self.tmp.name)
        self.put('Pictures/tall.png', picture(3000, 4000, RED, BLUE))
        self.put('Pictures/square.JPG', png(GREEN))
        self.put('Pictures/bad.png', b'\x89PNG\r\n\x1a\nnot one')
        self.put('Pictures/notes.txt', b'')

    def put(self, name, data):
        path = self.card / 'sdroot' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def run_it(self, *args):
        out = subprocess.run([self.base / 'pick', *args], cwd=self.card, capture_output=True, text=True, env={'ASAN_OPTIONS': 'detect_leaks=0'})
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertEqual(out.stderr, '')
        return out.stdout

    def check(self, args, before, original, has_list=True, had=0):
        def line(name, middle, edge, orig):
            return f'{name} {middle:06x} {edge} {middle if has_list else 0:06x} {orig}'
        out = [x[x.index(x.split()[-5]):] if len(x.split()) > 5 else x for x in self.run_it(*args).strip().split('\n')]
        self.assertEqual(out[0], line('before', before, f'{before:06x}', had))
        whole = out[1].split()
        self.assertEqual((whole[0], whole[1], whole[3]), ('whole', f'{RED:06x}', f'{RED if has_list else 0:06x}'))
        self.assertNotEqual(whole[2], f'{RED:06x}')   # (at its side, the dark picture behind it)
        self.assertEqual(out[2], line('filled', RED, f'{RED:06x}', 1))
        self.assertEqual(out[3], line('restored', original, f'{original:06x}', 0))
        self.assertEqual(sorted(p.name for p in (self.card / 'sdroot/Pictures').iterdir()), ['bad.png', 'notes.txt', 'square.JPG', 'tall.png'])
        self.assertEqual([p for p in (self.card / 'covers').rglob('*') if p.is_file()], [])

    def test_the_list_and_the_preview(self):
        self.put('switch/GAMES/Game.nup', signed(nup([(GAME, 0, b'', {})])))
        out = self.run_it('sw2', '0')
        self.assertIn('.. bad.png square.JPG tall.png 300 ', out)      # PK_FAIL
        self.assertIn('.. bad.png square.JPG tall.png 210 ', out)      # shown whole at first
        self.assertIn('.. bad.png square.JPG tall.png 201 ', out)      # a square one needs no choice

    def test_switch_2(self):
        self.put('switch/GAMES/Game.nup', signed(nup([(GAME, 0, facts((3, png(GREEN))), {})])))
        self.check(['sw2', '0'], GREEN, GREEN)

    def test_a_game_with_no_picture(self):
        self.put('switch/GAMES/Game.nup', signed(nup([(GAME, 0, b'', {})])))
        self.check(['sw2', '0'], 0, 0)

    def test_a_downloaded_one_gives_way_to_the_games_own(self):
        self.put('switch/GAMES/Game.nup', signed(nup([(GAME, 0, facts((3, png(GREEN))), {})])))
        kept = self.put('switch/GAMES/covers/Game.jpg', png(BLUE))
        self.check(['sw2', '0'], BLUE, GREEN, had=1)
        self.assertEqual(kept.with_name('Game.jpg.old').read_bytes(), png(BLUE))
        self.assertFalse(kept.exists())

    def test_a_downloaded_one_stays_when_there_is_no_other(self):
        self.put('switch/GAMES/Game.nup', signed(nup([(GAME, 0, b'', {})])))
        self.put('switch/GAMES/covers/Game.jpg', png(BLUE))
        self.check(['sw2', '0'], BLUE, BLUE)

    def test_switch_1(self):
        self.put('switch/GAMES/Switch1/Game.nsp', b'PFS0')
        self.put('switch/GAMES/Switch1/Game.jpg', png(GREEN))
        self.check(['sw1'], GREEN, GREEN)

    def test_emulators(self):
        self.put('switch/GAMES/emulators/PSX/Disc.chd', b'x')
        self.put('switch/GAMES/emulators/PSX/covers/Disc.png', png(GREEN))
        self.check(['emu'], GREEN, GREEN, has_list=False)

    def test_how_a_camera_was_held(self):
        self.assertEqual(self.run_it('turn'), '6 8 012345 103254 543210 452301 024135 420531 531420 135024')


if __name__ == '__main__':
    unittest.main()
