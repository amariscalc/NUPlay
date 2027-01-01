"""The languages: the tables (lang.h, lang_ja.h, lang_fr.h), the Japanese letters (font_ja.h), how a Japanese line is broken, and the window that
asks for the language the first time (lang_pick.h), with NUPlay's own code built for this computer."""
import pathlib
import re
import subprocess
import tempfile
import unittest

from test_pick_cover import ROOT, STUBS, SWITCH

V = ROOT / 'source/v29'
PAIR = re.compile(r'\{((?:"(?:[^"\\]|\\.)*"|\s*PRI\w+\s*)+),((?:"(?:[^"\\]|\\.)*"|\s*PRI\w+\s*)+)\}')
MAIN = r'''
static void say(const char *s){printf("%s|%d%d|%s\n",s,ui_lang,lg_open,T("Settings"));}
int main(int c,char **v){
 if(!graphics_init())return 1;
 if(!strcmp(v[1],"wrap")){char line[200];const char *s=v[2];while(*s){wrap_line(&s,atoi(v[3]),F_TEXT,line,sizeof(line));puts(line);}return 0;}
 if(!strcmp(v[1],"code")){for(int i=2;i<c;i++)printf("%d",lang_of(v[i]));return 0;}
 if(!strcmp(v[1],"letters")){  /* every letter of the table has its picture */
  const char *const (*list[])[2]={lang_es,lang_ja,lang_fr};size_t count[]={sizeof(lang_es)/sizeof(*lang_es),sizeof(lang_ja)/sizeof(*lang_ja),sizeof(lang_fr)/sizeof(*lang_fr)};
  for(int l=0;l<3;l++)for(size_t i=0;i<count[l];i++)
   for(const char *s=list[l][i][1];*s;){const char *a=s;if(glyph_index(&s)==GLYPH_COUNT-1&&*a!='?'){printf("%s\n",a);break;}}
  for(int l=0;l<LANGS;l++)for(int i=0;i<3;i++)if(textwidth(lg_text[l][i],i?i==1?F_TEXT:F_SMALL:F_HEAD)>LG_W-60)printf("wide %d %d\n",l,i);
  return 0;}
 prefs_load();lg_first();draw();say("start");
 for(char *k=v[2];*k;k++){
  if(*k=='t')lg_keys(lg_touch(LG_X+100,lg_row(LANG_EN)+20),0);
  else if(*k=='o')lg_keys(lg_touch(5,5),0);
  else lg_keys(*k=='a'?HidNpadButton_A:*k=='b'?HidNpadButton_B:0,*k=='d'?1:*k=='u'?-1:0);
  draw();}
 say("end");return 0;}
'''


def table(name):
    return PAIR.findall((V / name).read_text(encoding='utf-8'))


def formats(s):
    return [f[-1] if 'PRI' not in f else f for f in re.findall(r'%(?:%|[-0-9.]*(?:" PRI\w+|[a-zA-Z]))', s)]


class LangTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.base = pathlib.Path(cls.tmp.name)
        source = (V / 'inspector_hybrid.c').read_text(encoding='utf-8')
        prefs = re.search(r'^static int lang_known;.*?^static __attribute__\(\(unused\)\) void lg_first.*?^\}$', source, re.M | re.S)[0]
        (cls.base / 'switch.h').write_text(SWITCH)
        stubs = STUBS + prefs
        (cls.base / 'main.c').write_text('#include <stdint.h>\nstatic void cover_load(void);static void input_log(const char *a,uint64_t b,int c,int d);\n#define main preview\n'
                                         '#include "inspector_hybrid.c"\n#undef main\n' + stubs + MAIN, encoding='utf-8')
        zstd = ROOT / 'third_party/zstd-v1.5.7/lib'
        subprocess.run(['gcc', '-std=gnu11', '-w', '-Werror=implicit-function-declaration', '-DHOST_TEST', '-DUI_PREVIEW', '-DNX2_STB_IMAGE', '-DZSTD_DISABLE_ASM=1',
                        '-fsanitize=address,undefined', '-I', cls.base, '-I', V, '-I', ROOT / 'third_party/stb-nx2', '-I', zstd, '-o', cls.base / 'lang',
                        cls.base / 'main.c', *zstd.glob('common/*.c'), *zstd.glob('decompress/*.c'), '-Wl,--unresolved-symbols=ignore-all', '-lcrypto', '-lm'], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_it(self, *args, saved=None):
        with tempfile.TemporaryDirectory(dir=self.base) as card:
            cfg = pathlib.Path(card, 'settings.cfg')
            if saved: cfg.write_text(saved)
            out = subprocess.run([self.base / 'lang', *args], cwd=card, capture_output=True, text=True, env={'ASAN_OPTIONS': 'detect_leaks=0'})
            self.assertEqual((out.returncode, out.stderr), (0, ''), out.stdout)
            return out.stdout, cfg.read_text() if cfg.exists() else ''

    def test_the_tables(self):
        es, ja, fr = table('lang.h'), table('lang_ja.h'), table('lang_fr.h')
        self.assertGreater(len(es), 600)
        self.assertEqual({k for k, _ in es}, {k for k, _ in ja})
        self.assertEqual({k for k, _ in es}, {k for k, _ in fr})
        for k, v in es + ja + fr: self.assertEqual(formats(k), formats(v), k)

    def test_the_letters_are_in_the_font(self):
        self.assertEqual(self.run_it('letters')[0], '')

    def test_where_a_line_breaks(self):
        out = self.run_it('wrap', 'カードを抜いて、もう一度「設定」を開いてください。', '110')[0].split('\n')[:-1]
        self.assertGreater(len(out), 2)
        self.assertEqual(''.join(out), 'カードを抜いて、もう一度「設定」を開いてください。')
        for line in out:
            self.assertNotIn(line[0], '、。」ー')
            self.assertNotEqual(line[-1], '「')
        self.assertEqual(self.run_it('wrap', 'one two three', '75')[0].split('\n')[:-1], ['one two', 'three'])

    def test_the_consoles_language(self):
        self.assertEqual(self.run_it('code', 'es', 'es-419', 'ja', 'en-US', 'fr', 'fr-CA', 'de', '')[0], '00213311')

    def test_asked_once(self):
        self.assertEqual(self.run_it('pick', 'bo')[0], 'start|01|Ajustes\nend|01|Ajustes\n')       # (B or a touch outside don't close it)
        self.assertEqual(self.run_it('pick', '')[1], '')
        out, cfg = self.run_it('pick', 'ua', saved='1 1 1 0 1 1\n')   # (settings of a version that didn't ask)
        self.assertEqual(out, 'start|01|Ajustes\nend|30|Réglages\n')
        self.assertEqual(cfg, '1 1 1 3 1 1 1\n')
        self.assertEqual(self.run_it('pick', 't', saved='1 1 1 2 1 1\n')[0], 'start|21|設定\nend|10|Settings\n')
        self.assertEqual(self.run_it('pick', '', saved='1 1 1 2 1 1 1\n')[0], 'start|20|設定\nend|20|設定\n')


if __name__ == '__main__': unittest.main()
