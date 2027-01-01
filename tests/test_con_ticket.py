#!/usr/bin/env python3
"""C receiver + actual libsodium and Rust default config, no Sony access."""
import base64,importlib.util,os,pathlib,socket,struct,subprocess,tempfile
root=pathlib.Path(__file__).resolve().parents[1]
port=root/'ports/con-nx2'
spec=importlib.util.spec_from_file_location('sender',port/'bridge/send_ticket.py')
sender=importlib.util.module_from_spec(spec);spec.loader.exec_module(sender)
obj=dict(host='8.8.8.8',port=2053,prefix=1,ps5=1,mtuIn=1454,mtuOut=1254,rttMs=30,sessionID='synthetic-id',launchSpecification='{}',handshakeKey=base64.b64encode(bytes([42])*16).decode())
key=bytes([7])*32;nonce=bytes([8])*24
plain=sender.ticket(obj)
def packet(data,k=key):
    cipher=sender.seal(data,k,nonce)
    return struct.pack('!I',len(cipher))+nonce+cipher
with tempfile.TemporaryDirectory() as d:
    exe=pathlib.Path(d)/'ticket'
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-pthread','-I'+os.environ['CON_ENGINE_INCLUDE'],str(port/'con_ticket.c'),str(root/'tests/test_con_ticket.c'),os.environ['CON_HOST_ARCHIVE'],*os.environ.get('CON_SODIUM_LIBS','-lsodium').split(),'-ldl','-lm','-lrt','-lutil','-o',str(exe)],check=True)
    good=packet(plain)
    variants=[(good,1),(good[:-1]+bytes([good[-1]^1]),0),(packet(plain,bytes([9])*32),0),(packet(plain[:-1]),0),(packet(plain[:8]+bytes([127,0,0,1])+plain[12:]),0),(good[:20],0),(struct.pack('!I',0xffffffff)+nonce,0)]
    for data,expected in variants:
        a,b=socket.socketpair()
        with a,b:
            a.sendall(data);a.shutdown(socket.SHUT_WR)
            subprocess.run([str(exe),str(b.fileno()),str(expected)],pass_fds=(b.fileno(),),check=True)
print('Encrypted desktop ticket -> native C receiver: 7/7 valid/tampered/wrong-key/truncated/oversize/private-address cases PASS (real libsodium/Rust)')
