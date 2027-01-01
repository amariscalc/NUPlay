#!/usr/bin/env python3
"""Production adapter and portable player with real FFmpeg, stub engine events."""
import os,pathlib,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parents[1]
port=root/'ports/con-nx2'
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp)
    subprocess.run(['python3',str(port/'generate-bench-fixtures.py'),str(p)],check=True)
    flags=os.environ.get('CON_MEDIA_CFLAGS','').split()
    libs=os.environ.get('CON_MEDIA_LIBS','').split()
    if not flags:flags=subprocess.check_output(['pkg-config','--cflags','libavcodec','libswscale','libavutil'],text=True).split()
    if not libs:libs=subprocess.check_output(['pkg-config','--libs','libavcodec','libswscale','libavutil'],text=True).split()
    inc=os.environ.get('CON_ENGINE_INCLUDE',str(root/'tests/fixtures/con'))
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-pthread','-I'+inc,'-I'+str(p),'-I'+str(port),*flags,str(port/'con_nx2.c'),str(port/'con_media.c'),str(port/'con_player_core.c'),str(root/'tests/test_con_player_core.c'),str(p/'bench_fixtures.S'),*libs,'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
