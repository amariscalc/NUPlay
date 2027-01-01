#!/usr/bin/env python3
"""Verify the Switch 2 startup marker and NACP of the diagnostic NRO."""
import hashlib
import pathlib
import struct
import sys

p = pathlib.Path(sys.argv[1])
b = p.read_bytes()
def u32(offset):
    return struct.unpack_from("<I", b, offset)[0]
if len(b) < 128 or b[16:20] != b"NRO0":
    raise SystemExit("Invalid NRO")
end, mod = u32(24), u32(4)
if not (128 <= end <= len(b) and mod + 28 <= min(end, 4096) and b[mod:mod+4] == b"MOD0"):
    raise SystemExit("Invalid MOD0")
for offset in range(mod+28, mod+28+8*12, 12):
    if offset + 12 > min(end, 4096):
        raise SystemExit("Truncated MOD0 extensions")
    if b[offset:offset+4] == b"OUN0":
        if (u32(offset+4), u32(offset+8)) != (2, 1):
            raise SystemExit("Not a Switch 2 platform-2 version-1 build")
        break
    if b[offset:offset+3] != b"LNY":
        raise SystemExit("OUN0 missing")
else:
    raise SystemExit("OUN0 missing")
if b[end:end+4] != b"ASET" or end+40 > len(b):
    raise SystemExit("ASET missing")
nacp, size = struct.unpack_from("<QQ", b, end+24)
if nacp < 40 or size < 0x3070 or end+nacp+size > len(b):
    raise SystemExit("Invalid NACP")
version = b[end+nacp+0x3060:end+nacp+0x3070].split(b"\0", 1)[0]
if version != (sys.argv[2] if len(sys.argv) > 2 else "0.0.1").encode():
    raise SystemExit("Unexpected diagnostic version")
print(f"{p.name}: {len(b)} bytes, Switch 2 OUN0, NACP {version.decode()}, SHA-256 {hashlib.sha256(b).hexdigest()}")
