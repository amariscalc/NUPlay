#!/usr/bin/env python3
"""Generate original synthetic low-delay streams and exact FFmpeg packet boundaries."""
import json,pathlib,subprocess,sys
out=pathlib.Path(sys.argv[1]).resolve()
with (out/'bench_fixtures.h').open('w') as header, (out/'bench_fixtures.S').open('w') as asm:
    header.write('#include "con_media_bench.h"\n')
    asm.write('.section .rodata.bench_fixtures,"a"\n')
    for codec,fmt,name in [('libx264','h264','h264'),('libx265','hevc','h265')]:
        f=out/f'{name}.bin'
        opts=['-x264-params','aud=1:repeat-headers=1:scenecut=0'] if name=='h264' else ['-x265-params','aud=1:repeat-headers=1:scenecut=0:pools=none:frame-threads=1:log-level=error']
        subprocess.run(['ffmpeg','-v','error','-f','lavfi','-i','testsrc2=size=1280x720:rate=60',
            '-frames:v','120','-c:v',codec,'-threads','2','-preset','ultrafast','-tune','zerolatency',
            '-g','60','-bf','0','-b:v','10M','-maxrate','12M','-bufsize','2M',*opts,'-f',fmt,str(f)],check=True)
        packets=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_packets','-show_entries','packet=pos,size,flags','-of','json',str(f)]))['packets']
        end=0;rows=[]
        for packet in packets:
            pos,n=int(packet['pos']),int(packet['size'])
            assert pos==end and 0<n<2*1024*1024
            rows.append((pos,n,int('K' in packet['flags'])))
            end=pos+n
        assert end==f.stat().st_size and len(rows)==120 and rows[0][2] and rows[60][2]
        header.write(f'extern const unsigned char bench_{name}[{end}];\n')
        header.write(f'static const ConBenchPacket packets_{name}[]={{\n')
        for row in rows:header.write('    {%d,%d,%d},\n'%row)
        header.write('};\n')
        # Absolute paths may include backslashes/quotes; escape for assembler.
        path=str(f).replace('\\','\\\\').replace('"','\\"')
        asm.write(f'.balign 16\n.global bench_{name}\nbench_{name}:\n.incbin "{path}"\n')
    asm.write('.section .note.GNU-stack,""\n')
