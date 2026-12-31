// (NUPlay) A game that asks for one fixed heap, larger than what the console has left beside this loader.
//
// Breath of the Wild's Switch 2 Edition asks the kernel for a heap of 8920 MB at its start, whatever it is told it has, and doesn't
// look at the answer: refused, it used a heap it hadn't got and ended with a data abort (logs, 2026-12-31). A console started over
// another title with this loader in it has some 8676 MB to give. The game is given an address range of the size it asks, with memory
// everywhere but in one hole, of the size that is missing: 128 MB before the range's end, as an allocator hands out a heap from its
// start and, for some blocks, from its end. (512 MB before it at first: the game came as far as its first scene and ended there, with
// memory in use up to 386 MB before the hole; log, 2026-12-31.) A game that comes to use the hole ends there, which is no worse than before.
// Only for the programs named here: a game that tries sizes until one is given must go on being refused.
#ifndef NX2_HEAP_SHORT_H
#define NX2_HEAP_SHORT_H
#include <stdint.h>

#define NX2_SHORT_STEP (2ull << 20)       // the kernel's large page: every part is a whole number of them
#define NX2_SHORT_LEFT (16ull << 20)      // left to the kernel, for what the game's SDK maps as it runs
#define NX2_SHORT_TAIL (128ull << 20)     // memory after the hole
#define NX2_SHORT_HOLE_MAX (640ull << 20) // more missing than this: refused, as before

typedef struct {
    uint64_t head, hole, tail;  // head + hole + tail is the size asked
} nx2_short_heap;

static inline int nx2_short_heap_program(uint64_t title) { return title == 0x04007ef00011e001ull; }

// 1 and the three parts, or 0 when the size can't be given so. `free` is what the kernel has left for this process.
static inline int nx2_short_heap_plan(nx2_short_heap *p, uint64_t size, uint64_t free) {
    p->head = p->hole = p->tail = 0;
    if (!size || size % NX2_SHORT_STEP || free <= NX2_SHORT_LEFT) return 0;
    const uint64_t have = (free - NX2_SHORT_LEFT) & ~(NX2_SHORT_STEP - 1);
    if (have >= size) {
        p->head = size;
        return 1;
    }
    if (size - have > NX2_SHORT_HOLE_MAX || have <= 2 * NX2_SHORT_TAIL) return 0;
    p->tail = NX2_SHORT_TAIL, p->head = have - NX2_SHORT_TAIL, p->hole = size - have;
    return 1;
}
#endif
