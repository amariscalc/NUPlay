#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""nuplay-home on a made-up console: putting the icon, putting it again, taking it off, and every way it can fail."""
import os, shutil, struct, subprocess, sys, tempfile
from pathlib import Path
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

here = Path(__file__).parent; exe, nro = sys.argv[1], sys.argv[2]
top = Path(tempfile.mkdtemp()); n = 0
subprocess.run([sys.executable, here / 'make_card.py', top / 'model', nro], check=True)
APP = '0400fa34d76b9000'; GAME = '0400123456780000'


class Card:
    def __init__(self):
        global n; n += 1; self.d = top / f'c{n}'; shutil.copytree(top / 'model', self.d, copy_function=os.link)
        self.home = self.d / 'sd/switch/NUPlay/home'
    def run(self, do, **env):
        e = dict(os.environ, SEEDSWAP_SD=f'{self.d}/sd', SEEDSWAP_SAVES=f'{self.d}/saves', SEEDSWAP_HOME=f'{self.d}/home',
                 SEEDSWAP_PROGRAMS=f'{self.d}/programs', SEEDSWAP_SCRIPT=','.join('_' * 12), SEEDSWAP_KLFS='3', SEEDSWAP_SIG='plugin',
                 SEEDSWAP_APPS=f'{GAME}=Demo Game,0100000000001000=Old Game', SEEDSWAP_SWITCH2=GAME, ASAN_OPTIONS='detect_leaks=0')
        for k, v in env.items():
            if v is None: e.pop('SEEDSWAP_' + k, None)
            else: e['SEEDSWAP_' + k] = v
        (self.home / 'result.txt').unlink(missing_ok=True)
        p = subprocess.run([exe, f'do={do}', 'menu=sdmc:/switch/NUPlay/NUPlay.nro'], env=e, capture_output=True, text=True, timeout=60)
        assert p.returncode == 0 and 'ERROR' not in p.stderr and 'runtime error' not in p.stderr, p.stderr
        assert 'next=sdmc:/switch/NUPlay/NUPlay.nro' in p.stdout  # (NUPlay always comes back)
        assert not (self.home / 'new.nsp').exists() and not (self.home / 'new.npdm').exists()
        t = (self.home / 'result.txt').read_text().splitlines()
        return t[0].removeprefix('status='), t[1].removeprefix('detail=')
    def console(self): return sorted(p.name for p in (self.d / 'home').rglob('*') if p.is_file() and p.parent.name != 'launch')
    def added(self): return (self.home / 'icon.ini').exists()
    def verification(self): return (self.d / f'sd/kaihen/contents/{APP}/code_verification.bin').exists()


def clean(c, what):
    assert not c.console() and not c.added() and not c.verification() and not list((c.home / 'home').glob('*.ini')), (what, c.console())


# put, look inside, put again, take off
# (with NUPlay's screens this once: show.h draws them, and the bar)
c = Card(); c.home.mkdir(parents=True, exist_ok=True)
(c.home / 'frames.bin').write_bytes(struct.pack('<8s12I', b'NUPHOME2', 1920, 1080, 525, 240, 870, 630, 6, 615, 642, 690, 15, 0xffffe268) + bytes((1920 * 1080 + 870 * 630 * 6) * 4))
assert c.run('add') == ('added', 'Demo Game') and not (c.home / 'frames.bin').exists(); first = c.console(); assert len(first) == 5 and c.added() and c.verification()
key = bytes.fromhex((c.d / 'sd/switch/prod.keys').read_text().split('\n')[0].split('= ')[1])
kinds = {}
for f in (c.d / 'home/nand/contents').iterdir():
    raw = f.read_bytes(); h = b''
    for s in range(6):
        d = Cipher(algorithms.AES(key), modes.XTS(s.to_bytes(16, 'big'))).decryptor(); h += d.update(raw[s * 512:s * 512 + 512])
    assert h[0x200:0x203] == b'NCA' and struct.unpack_from('<Q', h, 0x208)[0] == len(raw); kinds[h[0x205]] = raw
assert set(kinds) == {0, 1, 2}
at = kinds[0].find(b'SW2FWD01'); assert at > 0
assert kinds[0][at + 8:].split(b'\0')[0] == b'sdmc:/switch/NUPlay/NUPlay.nro' and kinds[0][at + 520:].split(b'\0')[0] == b'"sdmc:/switch/NUPlay/NUPlay.nro"'
def room(raw): m = raw.find(b'META'); assert m > 0; return raw[m + 0x0c], *(x >> 20 for x in struct.unpack_from('<II', raw, m + 0x10))
assert room(kinds[0]) == (0x37, 320, 64)  # (the donor's own, where it asks for more)
assert b'NUPlay Aurora\0' in kinds[2] and b'\xff\xd8\xff' in kinds[2]
assert c.run('add')[0] == 'added' and c.console() == first
assert c.run('add', OWN_PROGRAM=APP)[0] == 'open' and c.run('remove', OWN_PROGRAM=APP)[0] == 'open' and c.console() == first
assert c.run('remove')[0] == 'removed'; clean(c, 'removed'); assert c.run('remove')[0] == 'removed'
# deleted from the HOME menu itself: what it left on the card goes, and it can be put again
c.run('add'); shutil.rmtree(c.d / 'home/nand'); assert c.run('remove')[0] == 'removed'; clean(c, 'deleted from HOME')
c.run('add'); shutil.rmtree(c.d / 'home/nand'); assert c.run('add')[0] == 'added' and c.console() == first
# a donor that asks for no memory of the system's
c = Card(); f = c.d / f'programs/{GAME}/main.npdm'; b = bytearray(f.read_bytes()); b[0x0c] = 7; struct.pack_into('<II', b, 0x10, 48 << 20, 0)
f.unlink(); f.write_bytes(b); assert c.run('add') == ('added', 'Demo Game')
raws = [x.read_bytes() for x in (c.d / 'home/nand/contents').iterdir()]; assert [room(x) for x in raws if b'SW2FWD01' in x] == [(0x37, 320, 64)]
assert (c.home / f'hosts/{GAME}/main.npdm').read_bytes() == b  # (the donor's permissions are kept as they are)
# what is missing
c = Card(); (c.d / 'sd/switch/prod.keys').unlink(); assert c.run('add')[0] == 'nokeys'; clean(c, 'nokeys')
c = Card(); assert c.run('add', APPS='0100000000001000=Old Game')[0] == 'nodonor'; assert c.run('add', PROGRAMS=None)[0] == 'nodonor'; clean(c, 'nodonor')
c = Card(); assert c.run('add', KLFS='2', SIG='none')[0] == 'kaihen' and c.run('add', HEN_PROTOCOL='13', SIG='none')[0] == 'kaihen' and c.run('add', KLFS='0')[0] == 'layeredfs'; clean(c, 'kaihen')
# the plugin: put on the card, a restart, and then the icon; or still not there after it
c = Card(); assert c.run('add', SIG='none')[0] == 'restart' and (c.home / 'waiting.txt').exists() and (c.d / 'sd/kaihen/plugins/seedswap-sig.nso').exists()
clean(c, 'restart'); assert c.run('add', SIG='none')[0] == 'restart'  # (not restarted yet)
(c.home / 'waiting.txt').write_text('boot=1000\n'); assert c.run('add', SIG='none')[0] == 'plugin'; clean(c, 'plugin')
assert c.run('add')[0] == 'added' and not (c.home / 'waiting.txt').exists()
c = Card(); assert c.run('add', SIG='plugin-outdated')[0] == 'restart'; assert c.run('add', SIG='plugin-nofs')[0] == 'fail'; clean(c, 'plugin')
# kaiHEN 1.0.0 starts the plugin itself: the icon is added at once, also when the plugin is in the folder it moves it to
loose = 'sd/kaihen/plugins/seedswap-sig.nso'; folder = 'sd/kaihen/plugins/seedswap-sig'
c = Card(); assert c.run('add', SIG='none', HEN_PROTOCOL='15')[0] == 'added' and c.console() == first and not (c.home / 'waiting.txt').exists()
c = Card(); assert c.run('add', SIG='none', HEN_PROTOCOL='15', START='no')[0] == 'restart' and (c.home / 'waiting.txt').exists(); clean(c, 'not started')
(c.d / folder).mkdir(); (c.d / loose).rename(c.d / folder / 'seedswap-sig.nso')
(c.home / 'waiting.txt').write_text('boot=1000\n'); assert c.run('add', SIG='none', HEN_PROTOCOL='15', START='no')[0] == 'plugin'
assert c.run('add', SIG='none', HEN_PROTOCOL='15')[0] == 'added' and not (c.home / 'waiting.txt').exists()
# the console refusing each thing: nothing is left behind, and it works afterwards
for call in ('home_open', 'home_open_nand', 'home_record_exists', 'home_placeholder_create', 'home_placeholder_write', 'home_content_register', 'home_meta_set', 'home_record_push'):
    c = Card(); s, why = c.run('add', HOME_FAIL=call); assert s == 'fail' and why, call
    clean(c, call); assert c.run('add')[0] == 'added'
c = Card(); assert c.run('add', NAND_FREE='1000')[0] == 'fail'; clean(c, 'no room')
# taken off only in part: it is still known, and trying again ends it
for call in ('home_record_delete', 'home_content_delete'):
    c = Card(); c.run('add'); assert c.run('remove', HOME_FAIL=call)[0] == 'fail' and c.added(); assert c.run('remove')[0] == 'removed'; clean(c, call)
shutil.rmtree(top); print('home icon: OK')
