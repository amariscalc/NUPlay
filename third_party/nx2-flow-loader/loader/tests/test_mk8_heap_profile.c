#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../runtime/mk8_heap_profile.h"

int main(void) {
    const uint64_t mib = UINT64_C(1) << 20;
    const uint64_t size = NX2_MK8_HEAP_SITE + 12;
    uint8_t *text = calloc(1, (size_t)size);
    assert(text);
    uint8_t *site = text + NX2_MK8_HEAP_SITE;
    nx2_mk8_put_word(site, 0xd2a69800);
    nx2_mk8_put_word(site + 4, 0xf2c00040);
    nx2_mk8_put_word(site + 8, 0x940b013a);
    uint8_t original[12];
    memcpy(original, site, sizeof original);
    uint64_t applied = 123;
    assert(nx2_mk8_startup_budget(8288 * mib) == 8288 * mib);
    assert(nx2_mk8_startup_budget(8289 * mib) == 8288 * mib);
    assert(nx2_mk8_startup_budget(9036 * mib) == 0);
    assert(nx2_mk8_startup_budget(10000 * mib) == 0);
    assert(nx2_mk8_startup_budget(8191 * mib) == 0);
    assert(nx2_mk8_startup_budget(0) == 0);
    assert(!nx2_mk8_patch_startup_heap(text, size, 8191 * mib, &applied));
    assert(!applied && !memcmp(original, site, sizeof original));
    assert(nx2_mk8_patch_startup_heap(text, size - 1, 8288 * mib, &applied) == -1);
    assert(!applied && !memcmp(original, site, sizeof original));
    site[8] ^= 1;
    assert(nx2_mk8_patch_startup_heap(text, size, 8288 * mib, &applied) == -1);
    assert(!applied && !memcmp(original, site, 8));
    memcpy(site, original, sizeof original);
    assert(nx2_mk8_patch_startup_heap(text, size, 8288 * mib, &applied) == 1);
    assert(applied == 8288 * mib);
    uint32_t lo = nx2_mk8_get_word(site), hi = nx2_mk8_get_word(site + 4);
    assert((lo & 0xffe0001fu) == 0xd2a00000u);
    assert((hi & 0xffe0001fu) == 0xf2c00000u);
    uint64_t decoded = ((uint64_t)((lo >> 5) & 0xffffu) << 16) |
                       ((uint64_t)((hi >> 5) & 0xffffu) << 32);
    assert(decoded == 8288 * mib && decoded <= 8288 * mib);
    assert(nx2_mk8_get_word(site + 8) == 0x940b013au);
    assert(nx2_mk8_patch_startup_heap(text, size, 8288 * mib, &applied) == -1);
    assert(NX2_MK8_BLOCK_RESERVE == 280 * mib);
    assert(nx2_mk8_block_budget(8288 * mib, 8756 * mib, 8756 * mib) == 8008 * mib);
    assert(nx2_mk8_block_budget(8192 * mib, 8756 * mib, 8756 * mib) == 7912 * mib);
    assert(nx2_mk8_block_budget(8289 * mib, 8756 * mib, 8756 * mib) == 8008 * mib);
    assert(nx2_mk8_block_budget(9036 * mib, 8756 * mib, 8756 * mib) == 8756 * mib);
    assert(nx2_mk8_block_budget(8191 * mib, 8756 * mib, 8756 * mib) == 8756 * mib);
    assert(nx2_mk8_block_budget(8288 * mib, 64 * mib, 64 * mib) == 64 * mib);
    assert(nx2_mk8_block_budget(8288 * mib, 8756 * mib, 1) == 8756 * mib);
    uint8_t helper[NX2_MK8_BLOCK_FN_SIZE];
    const uint32_t ops[] = {
        0xd503237f, 0xa9be7bfd, 0xa9014ff4, 0x910003fd,
        0x12bffc08, 0xaa0103f3, 0xaa0003f4, 0x8b080028,
        0x926ba901, 0x9415e03f, 0xf9000693, 0xa9414ff4,
        0xa8c27bfd, 0xd65f0fff
    };
    for (unsigned j = 0; j < sizeof ops / sizeof ops[0]; j++)
        nx2_mk8_put_word(helper + j * 4, ops[j]);
    assert(nx2_mk8_block_signature(helper, sizeof helper));
    assert(!nx2_mk8_block_signature(helper, sizeof helper - 1));
    for (unsigned j = 0; j < sizeof helper; j++) {
        helper[j] ^= 1;
        assert(!nx2_mk8_block_signature(helper, sizeof helper));
        helper[j] ^= 1;
    }
    free(text);
    return 0;
}
