#!/usr/bin/env python3
"""Offline synthetic fixtures; no console, Internet, or copyrighted binaries needed."""
import pathlib
import random
import struct
import subprocess
import tempfile
import zipfile
import warnings

ROOT = pathlib.Path(__file__).resolve().parents[1]
def main():
    with tempfile.TemporaryDirectory() as work:
        d=pathlib.Path(work)
        # Synthetic NRO + ASET/NACP display version.
        nro=bytearray(128+40+0x3070)
        nro[16:20]=b"NRO0"
        struct.pack_into("<I",nro,24,128)
        nro[128:132]=b"ASET"
        struct.pack_into("<QQ",nro,152,40,0x3070)
        nro[168+0x3060:168+0x3065]=b"1.2.3"
        entries=[("switch/ouncetube/ouncetube.nro",nro),
                 ("switch/ouncetube/libcobalt.img",b"resource contents")]
        def pack(name, files, method=zipfile.ZIP_DEFLATED):
            with zipfile.ZipFile(d/name,"w",compression=method) as z:
                for path, data in files:
                    z.writestr(path,data)
        pack("good.zip",entries)
        pack("traversal.zip",entries+[("../escape",b"bad")])
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            pack("duplicate.zip",entries+[entries[0]])
        pack("missing.zip",entries[:1])
        link=zipfile.ZipInfo("switch/ouncetube/link")
        link.create_system=3
        link.external_attr=0o120777 << 16
        pack("symlink.zip",entries+[(link,b"../elsewhere")])
        pack("cloud.zip",[("switch/green-nx/green-nx.nro",nro),("switch/green-nx/green-nx-switch2.nro",nro)])
        pack("wrong-cloud.zip",[("switch/green-nx/green-nx.nro",nro)])
        pack("single.zip",[("KaiVideo.nro",nro)],zipfile.ZIP_STORED)
        # Exercise multiple input/output blocks, both incompressible and highly compressible.
        pack("large.zip",[("KaiVideo.nro",nro+random.Random(42).randbytes(262144)+bytes(196608))])
        exe=d/"test"
        subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Wno-unused-function","-Werror",
                        "-o",str(exe),str(ROOT/"tests/test_multimedia.c"),"-lz"],check=True)
        subprocess.run([str(exe)],cwd=d,check=True)
if __name__=="__main__":
    main()
