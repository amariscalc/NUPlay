#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""A made-up SD card and console for the tests: random keys, a donor game signed with a key made here. Nothing of Nintendo's."""
import hashlib, os, struct, sys
from pathlib import Path
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import padding, rsa, utils

GAME = 0x0400123456780000


def npdm(program, key, low, high, bits):
    n = key.public_key().public_numbers().n.to_bytes(bits // 8, 'big')
    aci = bytearray(0x40); aci[:4] = b'ACI0'; struct.pack_into('<Q', aci, 0x10, program)
    fac = bytes(0x20); srv = b'\x07fsp-srv\0'.ljust(16, b'\0'); ker = struct.pack('<I', 0xffffffff)
    struct.pack_into('<IIIIII', aci, 0x20, 0x40, len(fac), 0x60, len(srv), 0x70, len(ker))
    aci += fac + srv + ker
    k = bits // 8
    acid = bytearray(2 * k + 0x40)
    acid[:k] = os.urandom(k); acid[k:2 * k] = n
    b = 2 * k; acid[b:b + 4] = b'ACID'
    struct.pack_into('<QQ', acid, b + 0x10, low, high)
    off = b + 0x40
    struct.pack_into('<IIIIII', acid, b + 0x20, off, len(fac), off + 0x20, len(srv), off + 0x30, len(ker))
    acid += fac + srv + ker
    struct.pack_into('<I', acid, b + 4, len(acid) - k)
    head = bytearray(0x80); head[:4] = b'META'; head[0x0c] = 0x37; head[0x0e] = 0x2c
    struct.pack_into('<I', head, 0x14, 0x04000000); struct.pack_into('<I', head, 0x1c, 0x100000)
    a = 0x80; c = (a + len(aci) + 15) & ~15
    struct.pack_into('<IIII', head, 0x70, a, len(aci), c, len(acid))
    return bytes(head + aci).ljust(c, b'\0') + bytes(acid)


def game(root, program, bits=3072, low=0x0400000000010000, high=0x04ffffffffffffff):
    key = rsa.generate_private_key(public_exponent=65537, key_size=bits)
    digest = hashlib.sha256(os.urandom(64)).digest()
    sig = key.sign(digest, padding.PSS(mgf=padding.MGF1(hashes.SHA256()), salt_length=32), utils.Prehashed(hashes.SHA256()))
    d = root / f'{program:016x}'; d.mkdir(parents=True)
    (d / 'codeinfo.bin').write_bytes(sig.ljust(0x180, b'\0') + digest + b'\1\0\0\0')
    (d / 'main.npdm').write_bytes(npdm(program, key, low, high, bits))


out = Path(sys.argv[1])
for d in ('sd/switch/NUPlay', 'saves', 'home', 'programs'): (out / d).mkdir(parents=True)
(out / 'sd/switch/prod.keys').write_text('header_key = ' + os.urandom(32).hex() + '\n' +
    ''.join(f'key_area_key_application_{i:02x} = {os.urandom(16).hex()}\n' for i in range(0x20)))
(out / 'sd/switch/NUPlay/NUPlay.nro').write_bytes(Path(sys.argv[2]).read_bytes())
game(out / 'programs', GAME)
