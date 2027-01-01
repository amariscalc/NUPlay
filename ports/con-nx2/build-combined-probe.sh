#!/bin/sh
# Requires the real ARM64 Rust archive from check-engine-horizon.sh --dev-opus.
# Never links a mock engine or treats a host archive as a native build.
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
python3 "$root/generate-bench-fixtures.py" "$out"
aarch64-none-elf-gcc -c "$out/bench_fixtures.S" -o "$out/bench_fixtures.o"
for f in con_nx2 con_horizon_shim con_media con_output_nx2 con_player_core con_player_nx2 con_local_worker con_media_bench con_combined_probe; do
    aarch64-none-elf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ -I"$out" -I"$inc" -I"$root" -isystem "$DEVKITPRO/libounce/include" -isystem "$portlibs/include" -c "$root/$f.c" -o "$out/$f.o"
done
aarch64-none-elf-gcc -specs="$DEVKITPRO/libounce/switch.specs" -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -Wl,--gc-sections,-Map,"$out/combined.map" \
    "$out"/*.o -L"$portlibs/lib" -L"$DEVKITPRO/libounce/lib" \
    -Wl,--start-group "$archive" -lavcodec -lswscale -lavutil -lswresample -ldav1d -lz -lounce -lm -lc -lgcc -Wl,--end-group -o "$out/combined.elf"
test -z "$(aarch64-none-elf-nm -u "$out/combined.elf")"
nacptool --create "Con NX2 Combined Diagnostic" "NUPlay" "0.0.4" "$out/combined.nacp"
elf2nro "$out/combined.elf" "$out/con-nx2-combined.nro" --nacp="$out/combined.nacp"
python3 "$root/verify-probe.py" "$out/con-nx2-combined.nro" 0.0.4
