#!/usr/bin/env bash
set -euo pipefail
[[ -s patches/flycast.patch && -d third_party/flycast && $(cat VERSION) == 0.5.6 ]] || { echo "Ejecuta desde la raíz limpia 0.5.6"; exit 2; }
out="${AURORA_RUN:?Use bash switch2.sh}/flycast"
mkdir "$out"
echo "Resultados en $out"
docker run --rm -i --network none -v "$PWD:/src:ro" -v "$out:/out" -e JOBS="${JOBS:-8}" --entrypoint /bin/bash ounce-devkit -s <<'DOCKER' 2>&1 | tee "$out/flycast.log"
set -eo pipefail
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH"
source "$DEVKITPRO/switch2vars.sh"
cp -a /src/third_party/flycast /tmp/flycast
cd /tmp/flycast
git apply /src/patches/flycast.patch
b=$(mktemp -d /tmp/flycast-XXXXXX)
cmake -S . -B "$b" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/libounce/cmake/Switch2.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DNINTENDO_SWITCH2=ON -DOUNCE_SHARED=OFF \
  -DLIBRETRO=ON -DNUPLAY_STATIC=ON -DBUILD_LTO=OFF \
  -DUSE_OPENGL=ON -DUSE_GLES=ON -DUSE_GLES2=OFF -DUSE_VULKAN=ON \
  -DUSE_BREAKPAD=OFF -DUSE_DISCORD=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cd "$b"
grep -E '^(NUPLAY_STATIC|USE_GL.*|USE_OPENGL|USE_VULKAN|LIBRETRO):' CMakeCache.txt
ninja -t targets all > targets.txt
awk -F: '/\/glsym\/.*\.c\.o:/{print $1}' targets.txt > /out/glsym.txt
cat /out/glsym.txt
if grep -q '/glsym_gl.c.o$' /out/glsym.txt; then
  echo 'ERROR persiste glsym_gl.c de escritorio. Revisa las condiciones siguientes.'
  grep -nE 'glsym|USE_GLES' /tmp/flycast/CMakeLists.txt || true
  exit 1
fi
mapfile -t objects < /out/glsym.txt
if ((${#objects[@]})); then ninja -j "$JOBS" "${objects[@]}"; fi
ninja -j "$JOBS" flycast_nuplay.a
a=flycast_nuplay.a
test -s "$a"
aarch64-none-elf-readelf -h "$a" | awk '/Machine:/{n++;if($NF!="AArch64") bad=1} END{exit (!n||bad)}'
aarch64-none-elf-nm -g --defined-only "$a" > symbols.txt
for sym in retro_run retro_init; do grep -E " T $sym$" symbols.txt; done
cp "$a" /out/
if [[ -s libflycast-resources.a ]]; then cp libflycast-resources.a /out/; fi
cd /out
sha256sum *.a > SHA256SUMS
ls -lh *.a
echo 'OK Flycast estático AArch64'
DOCKER
