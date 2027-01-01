#!/bin/sh
# Build the EXPERIMENTAL desktop-authorized direct streaming client, not a release.
set -eu
[ "$#" = 3 ] || { echo "Usage: $0 GENERATED_CON_ENGINE_HEADER_DIRECTORY ARM64_ENGINE_ARCHIVE NEW_OUTPUT_DIRECTORY" >&2; exit 2; }
: "${DEVKITPRO:?Set DEVKITPRO}"
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
inc=$(realpath "$1")
archive=$(realpath "$2")
test -f "$inc/con_engine.h"
test -f "$archive"
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
aarch64-none-elf-readelf -h "$archive" | awk '/Machine:/ { n++; if ($2 != "AArch64") bad=1 } END { if (!n || bad) exit 1 }'
mkdir -- "$3"
out=$(realpath "$3")
portlibs="$DEVKITPRO/portlibs/switch"
for f in con_nx2 con_horizon_shim con_media con_output_nx2 con_player_core con_player_nx2 con_ticket con_client_nx2; do
    aarch64-none-elf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ -I"$inc" -I"$root" -isystem "$DEVKITPRO/libounce/include" -isystem "$portlibs/include" -c "$root/$f.c" -o "$out/$f.o"
done
aarch64-none-elf-gcc -specs="$DEVKITPRO/libounce/switch.specs" -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -Wl,--gc-sections,-Map,"$out/client.map" \
    "$out"/*.o -L"$portlibs/lib" -L"$DEVKITPRO/libounce/lib" \
    -Wl,--start-group "$archive" -lavcodec -lswscale -lavutil -lswresample -ldav1d -lz -lsodium -lounce -lm -lc -lgcc -Wl,--end-group -o "$out/client.elf"
test -z "$(aarch64-none-elf-nm -u "$out/client.elf")"
nacptool --create "Con NX2 Experimental Client" "NUPlay" "0.0.5" "$out/client.nacp"
elf2nro "$out/client.elf" "$out/con-nx2.nro" --nacp="$out/client.nacp"
python3 "$root/verify-probe.py" "$out/con-nx2.nro" 0.0.5
