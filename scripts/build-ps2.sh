#!/usr/bin/env bash
set -euo pipefail
[[ -d third_party/SW2PS2 && -f VERSION && $(cat VERSION) == 0.5.5 ]] || { echo "Ejecuta desde la raíz limpia de Aurora 0.5.5"; exit 2; }
driver=third_party/ouncevk-20261117.1
args=()
if [[ -n ${1:-} ]]; then
  driver=$1
  [[ -s $driver/lib/libouncevk.a && -s $driver/lib/libouncevk-gl.a && -d $driver/include ]] || { echo "OunceVK incompleto en $driver"; exit 2; }
fi
if [[ -d $driver ]]; then args+=(-v "$(realpath "$driver"):/driver:ro"); fi
out="${AURORA_RUN:?Use bash switch2.sh}/ps2"
mkdir "$out"
echo "Resultados en $out"
docker run --rm -i --network bridge -e JOBS="${JOBS:-6}" -v "$PWD:/src:ro" -v "$out:/out" "${args[@]}" --entrypoint /bin/bash ounce-devkit -s <<'DOCKER' 2>&1 | tee "$out/ps2.log"
set -eo pipefail
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH"
export CMAKE_BUILD_PARALLEL_LEVEL="$JOBS" MAKEFLAGS="-j$JOBS"
cp -a /src/third_party/SW2PS2 /tmp/SW2PS2
cd /tmp/SW2PS2
git apply /src/patches/ps2/tracked.patch
cp -a /src/patches/ps2/overlay/. .
ax=third_party/ouncesx2-eval
mkdir -p "$ax/src"
cp -a /src/third_party/OunceSX2/. "$ax/src/"
rev=$(awk '$1=="ouncesx2-eval/src"{print $3}' patches/upstreams.txt)
[[ $rev == a60ba8e9037c4776425cc971910d32053d00a005 ]] || { echo "Revisión inesperada $rev"; exit 1; }
patchfile=$PWD/patches/ouncesx2.patch
(
  cd "$ax/src"
  git apply --check "$patchfile"
  git apply "$patchfile"
  git apply /src/patches/ps2/ouncesx2-gcc15.patch
  grep -F 'add_library(sw2-armsx2-libretro STATIC' CMakeLists.txt
)
echo "OK parche SW2PS2 sobre OunceSX2"
ovk=/driver
if [[ ! -d /driver ]]; then
  pkg=ouncevk-20261117.1-1-any.pkg.tar.zst
  curl -fLsS --retry 3 "https://github.com/ouncebrew/ouncevk/releases/download/20261117.1/$pkg" -o "/tmp/$pkg"
  echo "061dd6a172255e272c5258578745533db043aff05e8b321d8a86850fd702ffeb  /tmp/$pkg" | sha256sum -c -
  mkdir /tmp/ovk
  # OunceVK extraction with a fallback for images without the zstd CLI.
  if command -v zstd >/dev/null; then
    zstd -dc "/tmp/$pkg" | tar -xf - -C /tmp/ovk
  elif command -v bsdtar >/dev/null; then
    bsdtar -xf "/tmp/$pkg" -C /tmp/ovk
  else
    python3 - "/tmp/$pkg" <<'UNPACK' | tar -xf - -C /tmp/ovk
import ctypes as c, sys
from pathlib import Path
lib=c.CDLL("libzstd.so.1")
lib.ZSTD_decompress.argtypes=[c.c_void_p,c.c_size_t,c.c_void_p,c.c_size_t]
lib.ZSTD_decompress.restype=c.c_size_t
lib.ZSTD_isError.argtypes=[c.c_size_t]
lib.ZSTD_isError.restype=c.c_uint
data=Path(sys.argv[1]).read_bytes()
buf=c.create_string_buffer(192*1024*1024)
n=lib.ZSTD_decompress(buf,len(buf),data,len(data))
if lib.ZSTD_isError(n): raise SystemExit("OunceVK decompression failed")
sys.stdout.buffer.write(memoryview(buf).cast("B")[:n])
UNPACK
  fi
  ovk=/tmp/ovk/opt/devkitpro/portlibs/switch2
fi
test -d "$ovk/include"
sha256sum "$ovk/lib/libouncevk.a" "$ovk/lib/libouncevk-gl.a" | tee /out/driver.sha256
# Original SW2PS2 recipe uses Switch.cmake with explicit Switch 2 CPU flags.
sed -i 's/-DSW2_CORE_ONLY=ON/-DNINTENDO_SWITCH2=ON -DSW2_CORE_ONLY=ON/' tools/build_core.sh
grep -F -- '-DNINTENDO_SWITCH2=ON -DSW2_CORE_ONLY=ON' tools/build_core.sh
bash tools/build_core.sh
for a in build-sw2-vk/libsw2-armsx2-libretro.a build-sw2-vk/pcsx2/libPCSX2_LTO.a deps-sw2/lib/libjpeg.a; do
  [[ -s "$ax/$a" ]] || { echo "FALTA $a"; exit 1; }
done
make -j"$JOBS" OUNCEVK="$ovk" ARMSX2_VK=1 TARGET=nuplay-ps2 APP_TITLE="NUPlay PS2" APP_AUTHOR="Rodpad (SW2PS2), amariscalc"
python3 - <<'PY'
from pathlib import Path
p=Path('nuplay-ps2.nro')
with p.open('rb') as f: header=f.read(32)
if header[16:20]!=b'NRO0' or not 128<=int.from_bytes(header[24:28],'little')<=p.stat().st_size:
    raise SystemExit('Cabecera o tamaño NRO incorrecto')
PY
dir=dist-hybrid/switch/NUPlay/emulators
mkdir -p "/out/$dir"
cp nuplay-ps2.nro "/out/$dir/"
cd /out
sha256sum "$dir/nuplay-ps2.nro" | tee SHA256SUMS
sha256sum -c SHA256SUMS
echo "OK PS2 NRO"
DOCKER
