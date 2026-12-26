#!/usr/bin/env bash
set -euo pipefail
out="${AURORA_RUN:?Use bash switch2.sh}/flycast"
mkdir "$out"
echo "Resultados en $out"
docker run --rm -i -v "$out:/out" -e JOBS="${JOBS:-6}" --entrypoint /bin/bash ounce-devkit -s <<'DOCKER' 2>&1 | tee "$out/flycast.log"
set -eo pipefail
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export SW2_REPO=/tmp/retroarch SW2_WORK=/tmp
checkout(){
  git init -q "$1"
  git -C "$1" fetch --no-tags --depth=1 "$2" "$3"
  git -C "$1" checkout -q --detach FETCH_HEAD
  test "$(git -C "$1" rev-parse HEAD)" = "$3"
}
checkout "$SW2_REPO" https://github.com/NerdsMcGee/retroarch-s2.git 424b87a773a5e6122903302d84abe5f22fe03cd2
cd "$SW2_REPO"
source switch2/env.sh
set -u
read -r path url revision patch sub < <(awk '$1=="cores/libretro-flycast-jit"{print}' switch2/cores.lock)
[[ $url == https://github.com/libretro/flycast.git && $revision == 6db95c11aba218bc5d0eecb1c7502a5114ae5bc3 && $sub == - ]]
core="$SW2_WORK/$path"
mkdir -p "$(dirname "$core")"
checkout "$core" "$url" "$revision"
git -C "$core" apply --whitespace=nowarn "$SW2_REPO/switch2/patches/$patch"
make -C "$core" -f Makefile platform=libounce -j"$JOBS"
archive="$core/parallel_dc_libretro_libnx.a"
test -s "$archive"
aarch64-none-elf-nm -g --defined-only "$archive" > /tmp/core.syms
for sym in retro_run retro_init retro_load_game; do grep -E " T $sym$" /tmp/core.syms; done
dest=dist-hybrid/switch/retroarch
mkdir -p "/out/$dest/cores"
make -f Makefile.libounce HAVE_STATIC_DUMMY=1 -j"$JOBS"
cp retroarch_switch.nro "/out/$dest/"
cp "$archive" libretro_libnx.a
rm -f cores/dynamic_dummy.o retroarch_switch.elf retroarch_switch.nro
make -f Makefile.libounce -j"$JOBS"
aarch64-none-elf-readelf -h retroarch_switch.elf | grep 'Machine:.*AArch64'
cp retroarch_switch.nro "/out/$dest/cores/flycast_libretro_libnx.nro"
cd /out
python3 - "$dest" <<'PY'
from pathlib import Path
import sys
root=Path(sys.argv[1])
a,b=root/'retroarch_switch.nro',root/'cores/flycast_libretro_libnx.nro'
for p in (a,b):
    with p.open('rb') as f: h=f.read(32)
    if h[16:20]!=b'NRO0' or not 128<=int.from_bytes(h[24:28],'little')<=p.stat().st_size:
        raise SystemExit(f'Invalid NRO: {p}')
if a.read_bytes()==b.read_bytes(): raise SystemExit('Flycast matches dummy frontend')
PY
sha256sum "$dest/retroarch_switch.nro" "$dest/cores/flycast_libretro_libnx.nro" > SHA256SUMS
sha256sum -c SHA256SUMS
echo "OK Flycast y RetroArch NRO"
DOCKER
