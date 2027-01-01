#!/usr/bin/env python3
"""Compare target C/newlib and Rust libc object symbol sizes, without running either.
Usage: DEVKITPRO=... python3 audit-libc-abi.py BUILD_DIR HORIZON_CHECKOUT
Requires a completed --dev or --dev-opus build from check-engine-horizon.sh.
"""
import os
import pathlib
import subprocess
import sys
import tempfile

build, horizon = map(lambda v: pathlib.Path(v).resolve(), sys.argv[1:])
dkp = pathlib.Path(os.environ["DEVKITPRO"]).resolve()
bin_dir = dkp / "devkitA64/bin"
target = horizon / "switch/aarch64-nintendo-switch-newlib.json"
cargo_build = build / "engine/target/aarch64-nintendo-switch-newlib/debug/build"
libc_source = build / "libc-0.2.191/src/lib.rs"
types = {
    "pthread_t": "pthread_t", "pthread_attr_t": "pthread_attr_t",
    "pthread_mutex_t": "pthread_mutex_t", "pthread_mutexattr_t": "pthread_mutexattr_t",
    "pthread_cond_t": "pthread_cond_t", "pthread_condattr_t": "pthread_condattr_t",
    "pthread_key_t": "pthread_key_t", "timespec": "struct timespec",
    "timeval": "struct timeval", "sockaddr": "struct sockaddr",
    "sockaddr_in": "struct sockaddr_in", "sockaddr_in6": "struct sockaddr_in6",
    "sockaddr_storage": "struct sockaddr_storage", "socklen_t": "socklen_t",
    "sa_family_t": "sa_family_t", "pollfd": "struct pollfd", "nfds_t": "nfds_t",
}
fields = {
    "sockaddr_in": ["sin_family", "sin_port", "sin_addr"],
    "sockaddr_in6": ["sin6_family", "sin6_port", "sin6_flowinfo", "sin6_addr", "sin6_scope_id"],
    "pollfd": ["fd", "events", "revents"], "timespec": ["tv_sec", "tv_nsec"],
    "timeval": ["tv_sec", "tv_usec"],
}
constants = ["AF_INET", "AF_INET6", "SOCK_STREAM", "SOCK_DGRAM", "SOL_SOCKET",
             "SO_RCVBUF", "SO_SNDBUF", "SO_ERROR", "POLLIN", "POLLOUT", "POLLERR",
             "POLLHUP", "CLOCK_MONOTONIC", "CLOCK_REALTIME", "_SC_PAGESIZE"]
c = ["#include <switch.h>", "#include <stddef.h>", "#include <pthread.h>",
     "#include <sys/socket.h>", "#include <netinet/in.h>", "#include <poll.h>",
     "#include <time.h>", "#include <sys/time.h>", "#include <unistd.h>"]
r = ["#![no_std]", "extern crate libc;", "use core::mem::{size_of,align_of,offset_of};"]

def add(name, ce, re):
    # Offset/constant zero still yields a nonzero ELF symbol length.
    c.append(f"const unsigned char abi_{name}[({ce})+1]={{0}};")
    r.append(f"#[no_mangle] pub static abi_{name}:[u8;({re}) as usize+1]=[0;({re}) as usize+1];")

for t, ct in types.items():
    add("size_" + t, f"sizeof({ct})", f"size_of::<libc::{t}>()")
    add("align_" + t, f"_Alignof({ct})", f"align_of::<libc::{t}>()")
for t, fs in fields.items():
    for f in fs:
        add("offset_" + t + "_" + f, f"offsetof({types[t]},{f})", f"offset_of!(libc::{t},{f})")
for x in constants:
    add("const_" + x, x, "libc::" + x)

def latest(crate, source=None):
    vals = list((cargo_build / crate).glob("*/out/lib" + crate + "-*.rmeta"))
    if source:
        vals = [v for v in vals if str(source) in v.with_name(v.name[3:-6] + ".d").read_text()]
    if not vals:
        raise RuntimeError(f"No target metadata for {crate} from the corrected build")
    return max(vals, key=lambda x: x.stat().st_mtime_ns)

def symbols(path):
    out = subprocess.check_output([str(bin_dir / "aarch64-none-elf-nm"), "-S", "--defined-only", str(path)], text=True)
    return {a[3]: int(a[1], 16)-1 for line in out.splitlines()
            if len(a := line.split()) == 4 and a[3].startswith("abi_")}

with tempfile.TemporaryDirectory(prefix="con-abi-") as tmp:
    p = pathlib.Path(tmp)
    (p / "abi.c").write_text("\n".join(c))
    (p / "abi.rs").write_text("\n".join(r))
    subprocess.run([str(bin_dir / "aarch64-none-elf-gcc"), "-std=gnu11", "-mcpu=cortex-a78c+crypto",
                    "-mtp=soft", "-D__SWITCH__", "-D__SWITCH2__", "-isystem", str(dkp / "libounce/include"),
                    "-c", str(p / "abi.c"), "-o", str(p / "c.o")], check=True)
    dependencies = [arg for path in cargo_build.glob("*/*/out") for arg in ("-L", "dependency=" + str(path))]
    subprocess.run(["rustc", "+nightly-2026-10-25", "-Zunstable-options", "--target", str(target),
                    "--crate-type", "lib", "--emit=obj", "--extern", f"core={latest('core')}",
                    "--extern", f"libc={latest('libc', libc_source)}", "--extern",
                    f"compiler_builtins={latest('compiler_builtins')}", *dependencies,
                    str(p / "abi.rs"), "-o", str(p / "rust.o")], check=True)
    cv, rv = symbols(p / "c.o"), symbols(p / "rust.o")
    mismatches = [k for k in sorted(cv.keys() | rv.keys()) if cv.get(k) != rv.get(k)]
    for k in mismatches:
        print(f"{k}: C={cv.get(k)} Rust={rv.get(k)}")
    expected = 2*len(types) + sum(map(len, fields.values())) + len(constants)
    print(f"libc ABI: {expected-len(mismatches)}/{expected} matches ({len(cv)} C, {len(rv)} Rust)")
    if mismatches or len(cv) != expected or len(rv) != expected:
        raise SystemExit(1)
