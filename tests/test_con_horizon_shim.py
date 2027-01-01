#!/usr/bin/env python3
"""Host contract test with an explicit mock SDK; not a Switch 2 runtime test."""
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
HEADER = r"""
#include <stddef.h>
#include <stdint.h>
typedef uint64_t u64;
typedef unsigned Result;
#define InfoType_CoreMask 0
#define CUR_PROCESS_HANDLE 0
#define R_FAILED(r) ((r) != 0)
void randomGet(void *, size_t);
Result svcGetInfo(u64 *, unsigned, unsigned, u64);
"""
TEST = r"""
#include <switch.h>
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
ssize_t getrandom(void *, size_t, unsigned);
size_t nxshim_cpu_count(void);
static unsigned rng_calls, fail;
static u64 cores;
void randomGet(void *p, size_t n) { rng_calls++; memset(p, 0xa5, n); }
Result svcGetInfo(u64 *m, unsigned t, unsigned h, u64 s) {
    (void)t; (void)h; (void)s;
    *m = cores;
    return fail;
}
int main(void) {
    unsigned char b[17] = {0};
    assert(getrandom(b, sizeof(b), 0) == sizeof(b));
    for (size_t i = 0; i < sizeof(b); i++) assert(b[i] == 0xa5);
    assert(rng_calls == 1);
    assert(getrandom(NULL, 0, 0) == 0 && rng_calls == 1);
    assert(getrandom(NULL, 1, 0) == -1 && errno == EFAULT);
    assert(getrandom(b, 1, 1) == -1 && errno == EINVAL);
    assert(getrandom(b, SIZE_MAX, 0) == -1 && errno == EINVAL);
    assert(rng_calls == 1);
    cores = 0x97; assert(nxshim_cpu_count() == 5);
    cores = 0; assert(nxshim_cpu_count() == 1);
    cores = 0xff; fail = 1; assert(nxshim_cpu_count() == 1);
    fail=0; assert(sysconf(_SC_NPROCESSORS_ONLN)==8);
    assert(sysconf(_SC_NPROCESSORS_CONF)==8);
    assert(sysconf(_SC_PAGESIZE)==4096);
    assert(sysconf(-1)==-1 && errno==EINVAL);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    path = pathlib.Path(tmp)
    (path / "switch.h").write_text(HEADER)
    (path / "test.c").write_text(TEST)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-Dsysconf=con_test_sysconf", "-I", str(path), str(ROOT / "ports/con-nx2/con_horizon_shim.c"),
                    str(path / "test.c"), "-o", str(path / "test")], check=True)
    subprocess.run([str(path / "test")], check=True)
print("Horizon shim contract passed (mock SDK; no actual RNG/hardware test)")
