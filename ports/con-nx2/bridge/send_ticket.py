#!/usr/bin/env python3
"""Con upstream desktop handoff. Send only allocated stream fields over a
one-time encrypted LAN connection. Never read or transmit PSN credentials."""
import base64,ctypes,ctypes.util,ipaddress,json,os,socket,struct,sys

def seal(plain,key,nonce):
    lib=ctypes.util.find_library("sodium")
    if not lib: raise RuntimeError("Install libsodium on the desktop")
    sodium=ctypes.CDLL(lib)
    fn=sodium.crypto_secretbox_easy
    fn.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_ulonglong,ctypes.c_void_p,ctypes.c_void_p]
    fn.restype=ctypes.c_int
    out=ctypes.create_string_buffer(len(plain)+16)
    if fn(out,plain,len(plain),nonce,key): raise RuntimeError("Encryption failed")
    return out.raw

def ticket(obj):
    ip=ipaddress.IPv4Address(obj["host"])
    port=int(obj["port"]);prefix=int(obj["prefix"]);ps5=int(obj["ps5"])
    mi=int(obj["mtuIn"]);mo=int(obj["mtuOut"]);rtt=int(obj["rttMs"])*1000
    session=obj["sessionID"].encode();spec=obj["launchSpecification"].encode()
    handshake=base64.b64decode(obj["handshakeKey"],validate=True)
    if not (ip.is_global and 0<port<=65535 and 0<=prefix<=255 and ps5 in (0,1) and 0<=mi<=2000 and 0<=mo<=2000 and 0<=rtt<=10000000 and 0<len(session)<=127 and 0<len(spec)<=32768 and len(handshake)==16 and any(handshake) and b"\0" not in session+spec):
        raise ValueError("Invalid allocated session")
    return struct.pack("!8s4sHBBHHIHH16s",b"CNX2T001",ip.packed,port,prefix,ps5,mi,mo,rtt,len(session),len(spec),handshake)+session+spec

def send(obj,host,port,key):
    ip=ipaddress.IPv4Address(host)
    if not (ip.is_private and not ip.is_loopback and not ip.is_unspecified and not ip.is_link_local):raise ValueError("Use the Switch LAN address")
    if len(key)!=32 or not 1<=port<=65535:raise ValueError("Invalid pairing")
    nonce=os.urandom(24);cipher=seal(ticket(obj),key,nonce)
    with socket.create_connection((str(ip),port),timeout=10) as conn:
        conn.settimeout(10)
        conn.sendall(struct.pack("!I",len(cipher))+nonce+cipher)
        if conn.recv(1)!=b"\x01":raise RuntimeError("Switch did not accept the ticket")

def main():
    # Key and session only via stdin, not command line / log / file.
    try:
        raw=sys.stdin.buffer.read(65537)
        if len(raw)>65536:raise ValueError("Oversized handoff")
        obj=json.loads(raw)
        send(obj["slot"],obj["target"],int(obj["port"]),bytes.fromhex(obj["key"]))
    except Exception:
        print("Con NX2 handoff failed; verify pairing, network and libsodium.",file=sys.stderr)
        return 1
    print("Con NX2 accepted the encrypted session.")
    return 0
if __name__=="__main__":sys.exit(main())
