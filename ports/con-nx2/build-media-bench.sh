#!/bin/sh
set -eu
[ "$#" = 2 ] || { echo "Usage: $0 GENERATED_CON_ENGINE_HEADER_DIRECTORY NEW_OUTPUT_DIRECTORY" >&2; exit 2; }
: "${DEVKITPRO:?Set DEVKITPRO}"
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
inc=$(realpath "$1")
test -f "$inc/con_engine.h"
mkdir -- "$2"
out=$(realpath "$2")
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"
portlibs="$DEVKITPRO/portlibs/switch"
python3 "$root/generate-bench-fixtures.py" "$out"
aarch64-none-elf-gcc -c "$out/bench_fixtures.S" -o "$out/bench_fixtures.o"
for f in con_media con_output_nx2 con_media_bench con_media_bench_probe; do
    aarch64-none-elf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ -I"$out" -I"$inc" -I"$root" -isystem "$DEVKITPRO/libounce/include" -isystem "$portlibs/include" -c "$root/$f.c" -o "$out/$f.o"
done
aarch64-none-elf-gcc -specs="$DEVKITPRO/libounce/switch.specs" -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -Wl,--gc-sections,-Map,"$out/bench.map" \
    "$out/con_media.o" "$out/con_output_nx2.o" "$out/con_media_bench.o" "$out/con_media_bench_probe.o" "$out/bench_fixtures.o" -L"$portlibs/lib" -L"$DEVKITPRO/libounce/lib" \
    -Wl,--start-group -lavcodec -lswscale -lavutil -lswresample -ldav1d -lz -lounce -lm -lc -lgcc -Wl,--end-group -o "$out/bench.elf"
test -z "$(aarch64-none-elf-nm -u "$out/bench.elf")"
nacptool --create "Con NX2 Media Benchmark" "NUPlay" "0.0.3" "$out/bench.nacp"
elf2nro "$out/bench.elf" "$out/con-nx2-bench.nro" --nacp="$out/bench.nacp"
python3 "$root/verify-probe.py" "$out/con-nx2-bench.nro" 0.0.3
