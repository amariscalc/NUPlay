// (NUPlay) The upgrade pack of a Switch 2 Edition, told from any other add-on content of a NUP file.
//
// A Switch 2 Edition is a Switch game's files, a Switch 2 program with next to none of its own, and the pack, which is add-on content.
// On its console the program finds the game's files apart from its own, sees so that they aren't put together, and opens the pack over
// them. This loader gives a program all of the game's files as its own: the program then takes them for a cartridge's, where the pack
// is already in them, opens no pack, and ends for want of its Switch 2 files. So the pack is laid over them here too (game.c). What a
// pack has and other add-on content hasn't is a file System/AocUpgradeVersion.txt (Super Mario Bros. Wonder's; "AoC" in Breath of the
// Wild's), as nxnative's docs/reference/packing.md found (seedds/nxnative); Lichii lays packs over the game in the same way.
#ifndef NX2_NUP_UPGRADE_H
#define NX2_NUP_UPGRADE_H
#include <stdint.h>
#include <string.h>

#include "nup_toc.h"

// A folder's child of that name (letters' case aside): its number among the folders, or the files; -1 when there is none.
// The table has been held to its size already (nx2_nup_entries_ok).
static inline int64_t nx2_nup_child_named(const uint8_t *toc, const Nx2NupLayout *l, uint64_t dir, const char *name, int folder) {
    if (dir >= l->ndirs) return -1;
    const uint8_t *d = toc + l->dirs_at + 0x18 * dir;
    const uint64_t first = nx2_nup_r32(d + 8), count = nx2_nup_r32(d + 12);
    const size_t len = strlen(name);
    for (uint64_t i = 0; i < count; i++) {
        const uint64_t node = nx2_nup_r32(toc + l->children_at + 4 * (first + i));
        if ((node < l->ndirs) != !!folder) continue;
        const uint8_t *e = folder ? toc + l->dirs_at + 0x18 * node : toc + l->files_at + 0x50 * (node - l->ndirs);
        if (nx2_nup_r32(e + 4) != len) continue;
        const uint8_t *n = toc + l->pool_at + nx2_nup_r32(e);
        size_t k = 0;
        for (; k < len; k++) {
            const unsigned a = n[k], b = (unsigned char)name[k];
            if ((a >= 'A' && a <= 'Z' ? a + 32 : a) != (b >= 'A' && b <= 'Z' ? b + 32 : b)) break;
        }
        if (k == len) return (int64_t)(folder ? node : node - l->ndirs);
    }
    return -1;
}

// Whether the files of a package (its romfs folder) are an upgrade pack's.
static inline int nx2_nup_upgrade_pack(const uint8_t *toc, const Nx2NupLayout *l, uint32_t romfs) {
    const int64_t system = nx2_nup_child_named(toc, l, romfs, "System", 1);
    return system >= 0 && nx2_nup_child_named(toc, l, (uint64_t)system, "AocUpgradeVersion.txt", 0) >= 0;
}

// Whether a program is a Switch 2 Edition's: 04..., and not the first of its application's (its number is in the last digits).
static inline int nx2_edition_program(uint64_t npdm_program_id) { return (npdm_program_id >> 56) == 0x04 && (npdm_program_id & 0xFFF); }
#endif
