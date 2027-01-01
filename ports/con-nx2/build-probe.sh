#!/bin/sh
# Build the standalone diagnostic only; not shipped by NUPlay's manager.
set -eu
if [ "$#" -lt 3 ] || [ "$#" -gt 4 ]; then
    echo "Usage: sh $0 CON_CHECKOUT ENGINE_ARCHIVE NEW_OUTPUT_DIR [OPUS_INCLUDE_DIR]" >&2
    exit 2
fi
: "${DEVKITPRO:?Set DEVKITPRO to a devkitA64/libounce installation}"
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
up=$(CDPATH= cd -- "$1" && pwd)
archive=$(realpath "$2")
test -f "$archive"
test "$(git -C "$up" rev-parse HEAD)" = 7910b0686a4e4bf3e82febc035724fe82453a4b2
git -C "$up" diff --quiet HEAD -- Engine
opus_include=
if [ "$#" -eq 4 ]; then
    opus_include=$(realpath "$4")
    test -f "$opus_include/opus.h"
fi
mkdir -- "$3"
out=$(CDPATH= cd -- "$3" && pwd)
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
test -f "$DEVKITPRO/libounce/switch.specs"
(cd "$up/Engine" && cbindgen --config cbindgen.toml src/ffi/mod.rs > "$out/con_engine.h")
for f in con_probe con_nx2 con_horizon_shim; do
    set -- -std=gnu11 -Wall -Wextra -Werror -O2 -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ -I"$out" -I"$root" -isystem "$DEVKITPRO/libounce/include"
    if [ -n "$opus_include" ]; then set -- "$@" -DCON_NX2_WITH_OPUS -I"$opus_include"; fi
    aarch64-none-elf-gcc "$@" -c "$root/$f.c" -o "$out/$f.o"
done
aarch64-none-elf-gcc -specs="$DEVKITPRO/libounce/switch.specs" -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -Wl,-Map,"$out/con-probe.map" \
    "$out/con_probe.o" "$out/con_nx2.o" "$out/con_horizon_shim.o" -L"$DEVKITPRO/libounce/lib" \
    -Wl,--start-group "$archive" -lounce -lm -lc -lgcc -Wl,--end-group -o "$out/con-probe.elf"
# A fully linked diagnostic must not have unresolved dynamic symbols.
test -z "$(aarch64-none-elf-nm -u "$out/con-probe.elf")"
nacptool --create "Con NX2 Diagnostic" "NUPlay" "0.0.1" "$out/con-probe.nacp"
elf2nro "$out/con-probe.elf" "$out/con-probe.nro" --nacp="$out/con-probe.nacp"
python3 "$root/verify-probe.py" "$out/con-probe.nro"
