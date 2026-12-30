// (NUPlay) The memory a Switch game with a table of heaps (System/HeapSize) is told of, run with the Switch 2's code for Switch games.
//
// Such a game adds up its heaps, its program and the address space it keeps apart, and ends itself at its start when they don't fit
// what nn::os::QueryMemoryInfo says. The Switch 2's code says the Switch's 3285 MB there, while svc.c told of 4714 MB and a program of
// 128 MB: a game that keeps 1750 MB apart took a heap of 2964 MB, where on a Switch it takes 1465 MB beside a program of some 70 MB.
#ifndef NX2_MEMORY_SAID_H
#define NX2_MEMORY_SAID_H
#include <stdint.h>

#define NX2_SWITCH_MEMORY (3285ull << 20)  // what a Switch gives a game, its program in it

typedef struct {
    uint64_t available, used, heap, heap_allocated, program, stacks;
    int32_t threads;
} nx2_memory_info;

// What the game may be told of besides its program (the 128 MB svc.c adds): the Switch 2's code for Switch games takes its own block
// (added in svc.c) and 512 MB more from the total, as on its console (6869 MB: 3072, 512 and 3285; game.c), and tells the game of the
// rest, which is then the Switch's 3285 MB. Told of 512 less, Wonder had a heap of 1004 MB for heaps of 1212, and faulted as it loaded.
static inline uint64_t nx2_switch_told(uint64_t most) {
    const uint64_t told = NX2_SWITCH_MEMORY + (512ull << 20) - (128ull << 20);
    return told < most ? told : most;
}

// The answer of nn::os::QueryMemoryInfo as a Switch would give it: 1 if it was changed.
static inline int nx2_memory_said(nx2_memory_info *info, uint64_t own) {
    const nx2_memory_info was = *info;
    if (info->available > NX2_SWITCH_MEMORY) info->available = NX2_SWITCH_MEMORY;
    if (info->program > own) {
        const uint64_t more = info->program - own, least = info->heap + own;
        info->program = own;
        info->used = info->used >= more && info->used - more >= least ? info->used - more : least;
    }
    if (info->used > info->available) info->used = info->available;
    return was.available != info->available || was.used != info->used || was.program != info->program;
}
#endif
