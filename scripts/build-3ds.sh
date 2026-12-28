#!/usr/bin/env bash
# The Nintendo 3DS emulator: Toronja (GPL-2.0-or-later) at the commit below, with patches/toronja/nuplay.patch.
# Its source is not kept in this repository: it is fetched once, into build/toronja, and built there.
set -euo pipefail
commit=fae8a27ba3c8f63ec5d3188f96c0ef63ca4f7f8b
repository=https://github.com/Olmectron/toronja.git
[[ -f patches/toronja/nuplay.patch && $(cat VERSION) == 0.5.6 ]] || { echo "Ejecuta desde la raíz limpia 0.5.6"; exit 2; }
out="${AURORA_RUN:?Use bash switch2.sh}/3ds"
mkdir "$out"
echo "Resultados en $out"
src=build/toronja
if [[ ! -d $src/.git ]]; then
  git init -q "$src"
  git -C "$src" remote add origin "$repository"
fi
git -C "$src" fetch -q --depth 1 origin "$commit"
git -C "$src" checkout -qf "$commit"
git -C "$src" submodule sync -q --recursive
git -C "$src" submodule update -q --init --recursive --depth 1 --force --jobs 8
git -C "$src" apply "$PWD/patches/toronja/nuplay.patch"
# the devkit packages Toronja names in docker/switch2/Dockerfile: they are linked into the NRO
pkg=build/toronja-devkit
mkdir -p "$pkg"
base=https://github.com/ouncebrew
for url in \
  libounce/releases/download/20261117.1/libounce-20261117.1-1-any.pkg.tar.zst \
  ouncevk/releases/download/20261118/ouncevk-20261118-1-any.pkg.tar.zst \
  kaihen/releases/download/20261117.1/libkaihen-20261117.1-1-any.pkg.tar.zst; do
  [[ -s $pkg/${url##*/} ]] || curl -fsSL --retry 5 -o "$pkg/${url##*/}" "$base/$url"
done
(cd "$pkg" && sha256sum -c) < patches/toronja/devkit.sha256
cp patches/toronja/Dockerfile "$pkg/Dockerfile"
docker build -q -t nuplay-toronja "$pkg"
docker run --rm -w /src -v "$PWD/$src:/src" --entrypoint /bin/bash nuplay-toronja docker/switch2/build.sh
nro=$src/build/switch/src/citra_switch/toronja.nro
[[ $(dd if="$nro" bs=1 skip=16 count=4 status=none) == NRO0 ]] || { echo "Cabecera NRO incorrecta"; exit 1; }
target=$out/dist-hybrid/switch/NUPlay/emulators
mkdir -p "$target"
cp "$nro" "$target/nuplay-3ds.nro"
(cd "$out" && sha256sum dist-hybrid/switch/NUPlay/emulators/nuplay-3ds.nro | tee SHA256SUMS)
echo "OK 3DS NRO"
