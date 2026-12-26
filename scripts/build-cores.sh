#!/usr/bin/env bash
# Run from the Aurora 0.5.4 source root.
set -euo pipefail
[[ -f VERSION && $(cat VERSION) == 0.5.4 && -f Makefile.hybrid ]] || { echo 'Ejecuta desde la raíz limpia 0.5.4'; exit 2; }
out="${AURORA_RUN:?Use bash switch2.sh}/cores"
mkdir "$out"
echo "Resultados en $out"
docker run --rm -i --network none -v "$PWD:/src:ro" -v "$out:/out" -e JOBS="${JOBS:-8}" -e KAIHEN="${KAIHEN:-1}" --entrypoint /bin/bash ounce-devkit -s <<'DOCKER'
set -euo pipefail
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH" LC_ALL=C
P=aarch64-none-elf-
mkdir /tmp/nuplay
cd /tmp/nuplay
mkdir -p build-emu/{out,multicore}
cp -a /src/source .
cp /src/{Makefile.emu,VERSION} /src/scripts/build-multicore-frontends.sh .
sed -i 's/"0\.40\.4"/"0.5.4"/g' Makefile.emu
export MAKEFLAGS="-j$JOBS"
out=build-emu/multicore
ids=(gb gba md nes saturn snes)
bad=0
run(){
  local key=$1 log=/out/$1.log rc
  shift
  echo ">>> $key"
  set +e
  ( set -e; "$@" ) >"$log" 2>&1
  rc=$?
  set -e
  if ((rc)); then
    bad=1
    { echo "FALLO $key ($rc)"; grep -iE 'error:|undefined reference|multiple definition|fatal:|no rule|no such file|FALTA|Traceback' "$log" | head -8 || true; tail -5 "$log"; } | cut -c1-240 | tee -a /out/resumen.txt
  else
    echo "OK $key" | tee -a /out/resumen.txt
  fi
}
verify(){
  "${P}readelf" -h "$1" | awk '/Machine:/{n++; if($NF!="AArch64") bad=1} END{exit (!n||bad)}'
  "${P}nm" -g --defined-only "$1" > /tmp/defs
  for sym in retro_run retro_init retro_load_game; do
    grep -E " T ${2:-}$sym$" /tmp/defs || { echo "FALTA ${2:-}$sym en $1"; return 1; }
  done
}
build_core(){
  local id=$1 repo=$2 core=$3 mf plat
  cp -a "/src/third_party/$repo" "build-emu/$id"
  if [[ $id == psx ]]; then ln -s "$DEVKITPRO/portlibs/switch2/include" build-emu/kinc; fi
  if [[ $id == psx ]]; then python3 source/v29/psx_core.py build-emu/psx; fi
  (
    cd "build-emu/$id"
    if [[ $id == saturn ]]; then cd yabause/src/libretro; fi
    for mf in Makefile.libretro Makefile Makefile.libretro.common; do
      [[ -f $mf ]] || continue
      for plat in libnx switch; do
        if grep -Ei 'if(eq|neq)|findstring|filter' "$mf" | grep -Ei "(^|[^a-zA-Z0-9])$plat([^a-zA-Z0-9]|$)" >/dev/null; then
          echo "$mf platform=$plat"
          make -j"$JOBS" -f "$mf" platform="$plat" CC=${P}gcc CXX=${P}g++ AR=${P}ar RANLIB=${P}ranlib
          exit 0
        fi
      done
    done
    echo "FALTA plataforma libnx/switch en $repo"; exit 1
  )
  archive=$(find "build-emu/$id" -type f -name "$core" -size +0 -print -quit)
  [[ -n $archive ]] || { echo "FALTA $core"; find "build-emu/$id" -name '*.a'; return 1; }
  verify "$archive"
}
psx(){
  build_core psx pcsx_rearmed pcsx_rearmed_libretro_libnx.a
  lrc=build-emu/psx/deps/libretro-common
  [[ -s $lrc/include/libretro.h ]] || { echo "FALTA $lrc/include/libretro.h"; return 1; }
  rev=$(awk '$1=="pcsx_rearmed"{print $2}' /src/docs/build/emulator-sources.tsv)
  [[ $rev == 830e0d7cc37e0437efca0298a1de2664ce007586 ]]
  make -f Makefile.emu NAME=psx CORE="$archive" LRC="$lrc" SYS=PSX SYSNAME=PlayStation CORENAME=PCSX-ReARMed COMMIT="$rev" KAIHEN="$KAIHEN"
  "${P}readelf" -h build-emu/out/nuplay-psx.elf | grep -E 'Machine:.*AArch64'
  python3 - <<'PY'
from pathlib import Path
p=Path('build-emu/out/nuplay-psx.nro')
with p.open('rb') as f: h=f.read(32)
if h[16:20]!=b'NRO0' or not 128<=int.from_bytes(h[24:28],'little')<=p.stat().st_size:
    raise SystemExit('NRO incorrecto')
PY
  d=dist-hybrid/switch/NUPlay/emulators
  mkdir -p "/out/$d"
  cp build-emu/out/nuplay-psx.nro "/out/$d/"
  (cd /out; sha256sum "$d/nuplay-psx.nro" | tee SHA256SUMS; sha256sum -c SHA256SUMS)
}
internal(){
  local id=$1 raw="$out/$1-raw.o" map="$out/$1-map.txt" dst="$out/$1-isolated.o"
  build_core "$@"
  libs=("$archive")
  lrc=$(find "build-emu/$id" -type d -name libretro-common -print -quit)
  if [[ -n $lrc && -d $lrc/include ]]; then
    make -f Makefile.emu NAME="$id" LRC="$lrc" CORE="$archive" "build-emu/out/$id-lrc.a"
    libs+=("build-emu/out/$id-lrc.a")
  fi
  "${P}g++" -mcpu=cortex-a78c+crypto -mtp=soft -nostdlib -r -o "$raw" -Wl,-u,retro_init,-u,retro_run,-u,retro_load_game -Wl,--start-group "${libs[@]}" -Wl,--end-group
  "${P}nm" -g --defined-only "$raw" | awk -v prefix="$id" '$2 ~ /^[TDBRWVSCG]$/ && $3 !~ /^(_Z|__|_GLOBAL_)/ {print $3,"np_" prefix "_" $3}' | sort -u > "$map"
  "${P}objcopy" --redefine-syms="$map" "$raw" "$dst"
  verify "$dst" "np_${id}_"
  cp "$dst" /out/build-emu/multicore/
}
link_all(){
  objs=()
  for id in "${ids[@]}"; do
    for obj in "$out/$id-isolated.o" "$out/frontend_$id.o"; do
      [[ -s $obj ]] || { echo "FALTA $obj"; return 1; }
      objs+=("$obj")
    done
  done
  "${P}g++" -nostdlib -r -o /tmp/all.o "${objs[@]}"
  "${P}nm" -u /tmp/all.o > /out/externos.txt
  if grep -E '[[:space:]](np_[a-z]+_)?retro_' /out/externos.txt; then echo 'FALTA resolver API Libretro'; return 1; fi
  "${P}nm" -g --defined-only /tmp/all.o > /tmp/all.def
  for id in "${ids[@]}"; do grep -E " T nuplay_${id}_run$" /tmp/all.def; done
}
mkdir -p /out/build-emu/multicore
run psx psx
run gb internal gb gambatte-libretro gambatte_libretro_libnx.a
run gba internal gba gpsp gpsp_libretro_libnx.a
run md internal md Genesis-Plus-GX genesis_plus_gx_libretro_libnx.a
run nes internal nes libretro-fceumm fceumm_libretro_libnx.a
run saturn internal saturn yabause yabause_libretro_libnx.a
run snes internal snes snes9x2010 snes9x2010_libretro_libnx.a
run frontends bash build-multicore-frontends.sh
for obj in "$out"/frontend_*.o; do if [[ -s $obj ]]; then cp "$obj" /out/build-emu/multicore/; fi; done
run enlace-parcial link_all
exit "$bad"
DOCKER
