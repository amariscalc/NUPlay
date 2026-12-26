#!/usr/bin/env bash
set -euo pipefail

export DEVKITPRO=/opt/devkitpro
export DEVKITA64=$DEVKITPRO/devkitA64
export PATH=$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH

OUT=build-emu/multicore
SRC=source/v29/integrated

compile() {
    local id="$1"
    local sys="$2"
    local name="$3"
    local core="$4"
    shift 4

    echo "===== Compiling $name ====="

    aarch64-none-elf-gcc \
        -D__SWITCH__ -D__SWITCH2__ \
        -I"$DEVKITPRO/portlibs/switch2/include" \
        -I"$DEVKITPRO/libounce/include" \
        -Ibuild-emu/gb/libgambatte/libretro-common/include \
        -Isource/v29 \
        "-DNUPLAY_SYS=\"$sys\"" \
        "-DNUPLAY_SYS_NAME=\"$name\"" \
        "-DNUPLAY_CORE_NAME=\"$core\"" \
        -mcpu=cortex-a78c+crypto \
        -mtp=soft -fPIE \
        -O2 -Wall -Wextra \
        -Wno-format-truncation \
        "$@" \
        -c "$SRC/frontend_$id.c" \
        -o "$OUT/frontend_$id.o"
}

compile gb GB "Game Boy" Gambatte
compile gba GBA "Game Boy Advance" gpSP
compile md MD "Mega Drive" "Genesis Plus GX"
compile nes NES NES FCEUmm
compile saturn SATURN Saturn Yabause
compile snes SNES "Super Nintendo" "Snes9x 2010"

echo "===== Frontends compiled ====="
ls -lh "$OUT"/frontend_*.o
