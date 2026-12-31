#ifndef NX2_MK8_HEAP_PROFILE_H
#define NX2_MK8_HEAP_PROFILE_H

#include <stdint.h>
#include <stddef.h>

#define NX2_MK8_HEAP_ORIGINAL (UINT64_C(9036) << 20)
#define NX2_MK8_HEAP_MINIMUM  (UINT64_C(8192) << 20)
#define NX2_MK8_HEAP_ALIGN    (UINT64_C(2) << 20)
#define NX2_MK8_HEAP_SITE     UINT64_C(0xA2A5D0)
#define NX2_MK8_BLOCK_ORIGINAL (UINT64_C(8756) << 20)
#define NX2_MK8_BLOCK_RESERVE  (NX2_MK8_HEAP_ORIGINAL - NX2_MK8_BLOCK_ORIGINAL)
#define NX2_MK8_BLOCK_FN       UINT64_C(0x772520)
#define NX2_MK8_BLOCK_SITE     UINT64_C(0x772544)
#define NX2_MK8_BLOCK_FN_SIZE  UINT64_C(56)

// The 4.0.1 startup trace from the owner's console shows main constructing
// 9036 MiB in x0 using MOVZ/MOVK and then calling the SDK's heap setter.
// Keep the original SDK behavior. Change only the caller's requested size,
// before the module is mapped, when the exact builds and instruction sequence match.
static inline uint64_t nx2_mk8_startup_budget(uint64_t ceiling) {
    const uint64_t fit = ceiling & ~(NX2_MK8_HEAP_ALIGN - 1);
    // Do not guess at a much smaller budget (e.g. a Switch 1 donor).
    if (fit < NX2_MK8_HEAP_MINIMUM || fit >= NX2_MK8_HEAP_ORIGINAL) return 0;
    return fit;
}

static inline uint32_t nx2_mk8_get_word(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline void nx2_mk8_put_word(uint8_t *p, uint32_t w) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(w >> (8 * i));
}

// Return 1 on a verified patch, 0 if no patch is needed/eligible, -1 if the
// instruction signature or bounds disagree. Never partly patch a mismatch.
// The caller additionally checks title, both NSO build IDs, version and mods.
static inline int nx2_mk8_patch_startup_heap(uint8_t *text, uint64_t text_size,
                                            uint64_t ceiling, uint64_t *applied) {
    if (applied) *applied = 0;
    const uint64_t target = nx2_mk8_startup_budget(ceiling);
    if (!target) return 0;
    const uint64_t at = NX2_MK8_HEAP_SITE;
    if (!text || text_size < at + 12) return -1;
    // The pair of size-setting instructions and following BL seen in log(4).
    // No executable bytes from another build are assumed to be compatible.
    if (nx2_mk8_get_word(text + at) != UINT32_C(0xD2A69800) ||
        nx2_mk8_get_word(text + at + 4) != UINT32_C(0xF2C00040) ||
        nx2_mk8_get_word(text + at + 8) != UINT32_C(0x940B013A)) return -1;
    // MOVZ x0,#bits[31:16],lsl #16; MOVK x0,#bits[47:32],lsl #32.
    // 2 MiB alignment guarantees the low 16 bits are zero.
    const uint32_t lo = UINT32_C(0xD2A00000) | ((uint32_t)(target >> 16) & 0xFFFFu) << 5;
    const uint32_t hi = UINT32_C(0xF2C00000) | ((uint32_t)(target >> 32) & 0xFFFFu) << 5;
    nx2_mk8_put_word(text + at, lo);
    nx2_mk8_put_word(text + at + 4, hi);
    if (applied) *applied = target;
    return 1;
}

// Test 4 captured the next startup heap allocation: 8756 MiB within
// the original 9036 MiB heap. Preserve the same 280 MiB of headroom
// (including the earlier 64 MiB reservation) in the patched real heap.
// Never change requests from any other size, or when the caller's saved
// length was not also the original size.
static inline uint64_t nx2_mk8_block_budget(uint64_t heap, uint64_t requested, uint64_t saved) {
    if (requested != NX2_MK8_BLOCK_ORIGINAL || saved != requested ||
        heap < NX2_MK8_HEAP_MINIMUM || heap >= NX2_MK8_HEAP_ORIGINAL) return requested;
    const uint64_t target = (heap - NX2_MK8_BLOCK_RESERVE) & ~(NX2_MK8_HEAP_ALIGN - 1);
    return target < requested ? target : requested;
}

// The original helper saves x19/x20, copies its input size to x19,
// aligns x1, calls AllocateMemoryBlock, stores x19 as the allocation
// length at [x20+8], then restores both saved registers. A plain size
// clamp in the SDK hook would leave the game believing it had 8756 MiB.
// Verify this full small helper before allowing the targeted hook to
// update the saved length on a SUCCESSFUL real SDK allocation.
static inline int nx2_mk8_block_signature(const uint8_t *text, uint64_t size) {
    const uint32_t expected[] = {
        0xd503237f, 0xa9be7bfd, 0xa9014ff4, 0x910003fd,
        0x12bffc08, 0xaa0103f3, 0xaa0003f4, 0x8b080028,
        0x926ba901, 0x9415e03f, 0xf9000693, 0xa9414ff4,
        0xa8c27bfd, 0xd65f0fff
    };
    if (!text || size < sizeof expected) return 0;
    for (unsigned i = 0; i < sizeof expected / sizeof expected[0]; i++)
        if (nx2_mk8_get_word(text + 4ull * i) != expected[i]) return 0;
    return 1;
}

#endif
