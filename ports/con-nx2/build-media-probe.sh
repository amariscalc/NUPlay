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
ffmpeg -v error -f lavfi -i testsrc2=size=320x180:rate=1 -frames:v 1 -c:v libx264 -threads 1 -preset ultrafast -f h264 "$out/pattern.h264"
ffmpeg -v error -f lavfi -i color=c=blue:size=320x180:rate=1 -vf 'drawbox=x=40:y=40:w=240:h=100:color=yellow:t=fill' -frames:v 1 -c:v libx265 -threads 1 -preset ultrafast -x265-params pools=none:frame-threads=1:log-level=error -f hevc "$out/pattern.h265"
python3 - "$out" <<'PY'
import pathlib,sys
p=pathlib.Path(sys.argv[1])
with (p/'media_fixture.h').open('w') as f:
    for c in ('h264','h265'):
        f.write('static const unsigned char fixture_'+c+'[]={'+','.join(map(str,(p/('pattern.'+c)).read_bytes()))+'};\n')
PY
for f in con_media con_output_nx2 con_media_probe; do
    aarch64-none-elf-gcc -std=gnu11 -Wall -Wextra -Werror -O2 -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ffunction-sections -fdata-sections -D__SWITCH__ -D__SWITCH2__ -I"$out" -I"$inc" -isystem "$DEVKITPRO/libounce/include" -isystem "$portlibs/include" -c "$root/$f.c" -o "$out/$f.o"
done
aarch64-none-elf-gcc -specs="$DEVKITPRO/libounce/switch.specs" -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -Wl,--gc-sections,-Map,"$out/media.map" \
    "$out/con_media.o" "$out/con_output_nx2.o" "$out/con_media_probe.o" -L"$portlibs/lib" -L"$DEVKITPRO/libounce/lib" \
    -Wl,--start-group -lavcodec -lswscale -lavutil -lswresample -ldav1d -lz -lounce -lm -lc -lgcc -Wl,--end-group -o "$out/media.elf"
test -z "$(aarch64-none-elf-nm -u "$out/media.elf")"
nacptool --create "Con NX2 Media Diagnostic" "NUPlay" "0.0.2" "$out/media.nacp"
elf2nro "$out/media.elf" "$out/con-nx2-media.nro" --nacp="$out/media.nacp"
python3 "$root/verify-probe.py" "$out/con-nx2-media.nro" 0.0.2
