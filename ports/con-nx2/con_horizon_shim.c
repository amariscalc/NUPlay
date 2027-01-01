/* Compile with libounce/newlib, not as part of NUPlay. These two symbols
 * are required by the pinned Rust std and getrandom patches. */
#include <switch.h>
#include <errno.h>
#include <stdint.h>
#include <sys/types.h>

/* Both pinned Rust consumers request flags=0. libounce randomGet is the
 * OS-seeded ChaCha RNG; do not fall back to a timestamp or weak PRNG. */
ssize_t getrandom(void *buf, size_t len, unsigned int flags)
{
    if (flags || len > (SIZE_MAX >> 1)) {
        errno = EINVAL;
        return -1;
    }
    if (!buf && len) {
        errno = EFAULT;
        return -1;
    }
    if (len) randomGet(buf, len);
    return (ssize_t)len;
}

/* Rust std calls this to determine available_parallelism. Query the actual
 * process core mask, rather than assuming a Switch 1 or Switch 2 core count. */
size_t nxshim_cpu_count(void)
{
    u64 mask = 0;
    if (R_FAILED(svcGetInfo(&mask, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0)))
        return 1;
    size_t count = (size_t)__builtin_popcountll(mask);
    return count ? count : 1;
}

/* newlib does not supply sysconf here. Rust std queries the page size when
 * setting thread stacks; Horizon memory mapping uses 4 KiB pages.
 * Unknown keys fail rather than inventing POSIX capabilities. */
#include <unistd.h>
long sysconf(int name)
{
    switch (name) {
    case _SC_PAGESIZE: return 0x1000;
    case _SC_NPROCESSORS_CONF:
    case _SC_NPROCESSORS_ONLN: return (long)nxshim_cpu_count();
    default: errno=EINVAL; return -1;
    }
}
