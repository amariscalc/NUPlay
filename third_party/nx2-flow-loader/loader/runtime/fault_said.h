// (NUPlay) Where a program was when it faulted, out of the console's report of it (erpt.c): the registers, what the processor said and
// the callers. A report is a map of names and values (MessagePack); only the names below are read, and nothing else of it is kept:
// a report also has the console's serial number and its network.
#ifndef NX2_FAULT_SAID_H
#define NX2_FAULT_SAID_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// A number at `at` (its kind, then its bytes, the highest first): where the next thing starts, or 0 if it isn't a number.
static inline size_t nx2_report_number(const uint8_t *b, size_t size, size_t at, uint64_t *v) {
    if (at >= size) return 0;
    const uint8_t kind = b[at++];
    if (kind < 0x80) return *v = kind, at;
    if (kind < 0xCC || kind > 0xCF) return 0;
    const size_t n = (size_t)1 << (kind - 0xCC);
    if (size - at < n) return 0;
    *v = 0;
    for (size_t k = 0; k < n; k++) *v = *v << 8 | b[at + k];
    return at + n;
}

// The names' values in words, a line each, into `to`: how many of them there were.
static inline int nx2_fault_said(const uint8_t *b, size_t size, char *to, size_t room) {
    static const char *const names[] = {"ProgramMappedAddr64", "ExceptionInfoAarch64", "GeneralRegisterAarch64", "StackBacktrace64"};
    int found = 0;
    size_t len = 0;
    if (room) to[0] = 0;
    for (unsigned n = 0; n < sizeof names / sizeof *names; n++) {
        const size_t l = strlen(names[n]);
        for (size_t at = 1; at + l < size; at++) {
            if (b[at - 1] != (0xA0 | l) || memcmp(b + at, names[n], l)) continue;
            size_t p = at + l;
            uint64_t count = 1, v = 0;
            if ((b[p] & 0xF0) == 0x90) count = b[p++] & 15;
            else if (b[p] == 0xDC && size - p > 2) count = (uint64_t)b[p + 1] << 8 | b[p + 2], p += 3;
            if (len + l + 8 >= room) return found;
            len += (size_t)snprintf(to + len, room - len, "\n  %s:", names[n]);
            for (uint64_t k = 0; k < count && k < 64 && len + 20 < room && (p = nx2_report_number(b, size, p, &v)); k++)
                len += (size_t)snprintf(to + len, room - len, " %llx", (unsigned long long)v);
            found++;
            break;
        }
    }
    return found;
}
#endif
