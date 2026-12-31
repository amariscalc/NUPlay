#!/usr/bin/env bash
# Build the main application only. No SD release is generated.
set -euo pipefail
[[ -f Makefile.hybrid && -f VERSION && $(cat VERSION) == 0.6.0 ]] || { echo "Ejecuta desde la raíz limpia 0.6.0"; exit 2; }
cores=$(realpath "${1:?Indica el directorio de resultados cores}")
[[ -f $cores/resumen.txt ]] || { echo "Falta resumen.txt de cores"; exit 2; }
for task in gb gba md nes saturn snes frontends enlace-parcial; do
  grep -Fxq "OK $task" "$cores/resumen.txt" || { echo "Falta OK $task en cores"; exit 1; }
done
out="${AURORA_RUN:?Use bash switch2.sh}/aurora"
mkdir "$out"
echo "Resultados en $out"
docker run --rm -i --network none -v "$PWD:/src:ro" -v "$cores/build-emu/multicore:/objects:ro" -v "$out:/out" \
  -e IMAGE_MODE=stb -e GPU_MODE=auto --entrypoint /bin/bash ounce-devkit -s <<'DOCKER' 2>&1 | tee "$out/build.log"
set -eo pipefail
mkdir -p /work/{reports-v29,third_party,build-emu/multicore}
cd /work
cp -a /src/{source,AuroraExtras,home-icon,Makefile.hybrid,VERSION} /src/scripts/{build-nuplay-hybrid.sh,generate.py} .
cp -a /src/third_party/{stb-nx2,zstd-v1.5.7,nx2-flow-loader} third_party/
export PATH="/opt/devkitpro/devkitA64/bin:$PATH"
for id in gb gba md nes saturn snes; do
  for obj in "$id-isolated.o" "frontend_$id.o"; do
    aarch64-none-elf-readelf -h "/objects/$obj" | grep -E 'Machine:.*AArch64' >/dev/null
    cp "/objects/$obj" build-emu/multicore/
  done
done
z=third_party/zstd-v1.5.7/build/single_file_libs
if [[ ! -s $z/zstddeclib.c ]]; then
  # Vendored files may lose their executable bits when copied through Windows.
  # Invoke Zstandard's Python amalgamation tool explicitly.
  (cd "$z"; python3 combine.py -r ../../lib -x legacy/zstd_legacy.h -o zstddeclib.c zstddeclib-in.c)
fi
test -s "$z/zstddeclib.c"
# The program that puts NUPlay's icon on the HOME menu goes inside NUPlay.
rm -rf home-icon/build home-icon/loader/build
make -C home-icon -j4
cp home-icon/build/nuplay-home.nro .
# nx2-flow's game loader, with NUPlay's folders: it starts Switch 1 games directly.
python3 third_party/nx2-flow-loader/loader/tools/build_loader.py --out /work/direct >/dev/null
cp /work/direct/nx2-game.nro nuplay-direct.nro
export VERSION=$(cat VERSION)
python3 generate.py
cd /out
sha256sum switch/NUPlay/NUPlay.nro | tee SHA256SUMS
sha256sum -c SHA256SUMS
ls -lh switch/NUPlay/NUPlay.nro
DOCKER
