#!/usr/bin/env bash
set -euo pipefail
p=third_party/ppsspp-nx2
[[ -f $p/cmake/Modules/SwitchPostoffice.cmake && -f patches/ppsspp/tracked.patch && $(cat VERSION) == 0.5.5 ]] || { echo "Ejecuta desde la raíz limpia 0.5.5"; exit 2; }
for inc in aemu_postoffice/ext/enet/enet.h OpenXR-SDK/include/openxr/openxr.h; do
  [[ -s "$p/ext/$inc" ]] || { echo "Missing $p/ext/$inc"; exit 1; }
done
out="${AURORA_RUN:?Use bash switch2.sh}/psp"
mkdir "$out"
echo "Resultados en $out"
image=ounce-devkit
id=$(docker image inspect -f '{{.Id}}' "$image")
key=$(printf '%s\n' "$id" "$(sha256sum "$p/scripts/build-switch2.sh" patches/ppsspp/tracked.patch)" | sha256sum | cut -c1-16)
vol=nuplay-054-psp-deps-$key
echo "Caché Docker $vol"
docker run --rm -i --network bridge -e JOBS="${JOBS:-6}" -v "$PWD:/src:ro" -v "$out:/out" \
  -v "$vol:/tmp/ppsspp-nx2/build-switch2-deps" --entrypoint /bin/bash "$image" -s <<'DOCKER' 2>&1 | tee "$out/psp.log"
set -eo pipefail
export DEVKITPRO=/opt/devkitpro DEVKITA64=/opt/devkitpro/devkitA64
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH"
export CMAKE_BUILD_PARALLEL_LEVEL="$JOBS" MAKEFLAGS="-j$JOBS"
cd /tmp/ppsspp-nx2
tar -C /src/third_party/ppsspp-nx2 --exclude=./build-switch2-deps --exclude=./build-switch2-release --exclude=./.git -cf - . | tar -xf -
git apply /src/patches/ppsspp/tracked.patch
cp -a /src/patches/ppsspp/overlay/. .
test -s ext/aemu_postoffice/ext/enet/enet.h
bash scripts/build-switch2.sh
nro=build-switch2-release/PPSSPP-switch2.nro
test -s "$nro"
[[ $(dd if="$nro" bs=1 skip=16 count=4 status=none) == NRO0 ]] || { echo "Cabecera NRO incorrecta"; exit 1; }
target=/out/dist-hybrid/switch/NUPlay/emulators
mkdir -p "$target"
cp "$nro" "$target/nuplay-psp.nro"
if [[ -d build-switch2-release/assets ]]; then cp -a build-switch2-release/assets /out/; fi
cd /out
sha256sum dist-hybrid/switch/NUPlay/emulators/nuplay-psp.nro | tee SHA256SUMS
echo "OK PSP NRO"
DOCKER
