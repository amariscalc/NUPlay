#!/usr/bin/env python3
"""Real FFmpeg host decode with generated synthetic patterns; no streaming service."""
import os,pathlib,re,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parents[1]
def split(data,hevc):
    starts=[m.start() for m in re.finditer(rb'\x00\x00\x00\x01|\x00\x00\x01',data)]+[len(data)]
    params=[];picture=[]
    for a,b in zip(starts,starts[1:]):
        p=data[a:b]; i=4 if p.startswith(b'\0\0\0\1') else 3
        t=((p[i]>>1)&63) if hevc else p[i]&31
        (params if t in ([32,33,34] if hevc else [7,8]) else picture).append(p)
    assert params and picture
    return b''.join(params),b''.join(picture)
with tempfile.TemporaryDirectory() as tmp:
    p=pathlib.Path(tmp);files=[]
    for codec,fmt in [('libx264','h264'),('libx265','hevc')]:
        f=p/f'fixture.{fmt}'
        cmd=['ffmpeg','-v','error','-f','lavfi','-i','testsrc2=size=320x180:rate=1','-frames:v','1','-c:v',codec,'-threads','1','-preset','ultrafast']
        if fmt=='hevc':cmd+=['-x265-params','pools=none:frame-threads=1:log-level=error']
        subprocess.run(cmd+['-f',fmt,'-y',str(f)],check=True)
        for i,data in enumerate(split(f.read_bytes(),fmt=='hevc')):
            q=p/f'{fmt}-{i}';q.write_bytes(data);files.append(str(q))
    flags=os.environ.get('CON_MEDIA_CFLAGS','').split()
    libs=os.environ.get('CON_MEDIA_LIBS','').split()
    if not flags:flags=subprocess.check_output(['pkg-config','--cflags','libavcodec','libswscale','libavutil'],text=True).split()
    if not libs:libs=subprocess.check_output(['pkg-config','--libs','libavcodec','libswscale','libavutil'],text=True).split()
    header=os.environ.get('CON_ENGINE_INCLUDE',str(root/'tests/fixtures/con'))
    subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-I'+header,*flags,
        str(root/'ports/con-nx2/con_media.c'),str(root/'tests/test_con_media.c'),*libs,'-o',str(p/'test')],check=True)
    subprocess.run([str(p/'test'),*files],check=True)
