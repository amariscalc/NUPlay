#!/usr/bin/env python3
"""Real Rust engine + FFmpeg in same Linux process, offline loopback only.
Provide the pinned, already built HOST engine archive and generated ABI header.
"""
import os,pathlib,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parents[1]
port=root/'ports/con-nx2'
archive=pathlib.Path(os.environ['CON_HOST_ARCHIVE']).resolve(strict=True)
inc=pathlib.Path(os.environ['CON_ENGINE_INCLUDE']).resolve(strict=True)
assert (inc/'con_engine.h').is_file()
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp)
    subprocess.run(['python3',str(port/'generate-bench-fixtures.py'),str(p)],check=True)
    flags=os.environ.get('CON_MEDIA_CFLAGS','').split()
    libs=os.environ.get('CON_MEDIA_LIBS','').split()
    rust_libs=os.environ.get('CON_RUST_HOST_LIBS','-ldl -lm -lrt -lutil').split()
    if not flags:flags=subprocess.check_output(['pkg-config','--cflags','libavcodec','libswscale','libavutil'],text=True).split()
    if not libs:libs=subprocess.check_output(['pkg-config','--libs','libavcodec','libswscale','libavutil'],text=True).split()
    sources=['con_nx2','con_media','con_player_core','con_local_worker','con_media_bench']
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-pthread','-I'+str(inc),'-I'+str(p),'-I'+str(port),*flags,*[str(port/(f+'.c')) for f in sources],str(root/'tests/test_con_player_real.c'),str(p/'bench_fixtures.S'),str(archive),*libs,*rust_libs,'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test')],check=True)
