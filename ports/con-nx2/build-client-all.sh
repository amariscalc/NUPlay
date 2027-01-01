#!/bin/sh
# Run with network and a devkitPro/libounce toolchain. All checkout refs pinned.
set -eu
[ "$#" = 1 ] || { echo "Usage: $0 NEW_BUILD_DIRECTORY" >&2; exit 2; }
: "${DEVKITPRO:?Set DEVKITPRO}"
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
mkdir -- "$1";out=$(realpath "$1")
git clone https://github.com/houqai/Con-app.git "$out/Con-app"
git -C "$out/Con-app" checkout --detach 7910b0686a4e4bf3e82febc035724fe82453a4b2
git clone https://github.com/MakrSas/horizon-switch.git "$out/horizon-switch"
git -C "$out/horizon-switch" checkout --detach ff30ca80c01dcaed260f4284a8157c63352dae9f
rustup toolchain install nightly-2026-10-25 --profile minimal --component rust-src
if ! command -v cbindgen >/dev/null; then cargo +nightly-2026-10-25 install --locked cbindgen --version 0.29.4; fi
sh "$root/check-engine-horizon.sh" "$out/Con-app" "$out/horizon-switch" "$out/horizon" --dev-opus
python3 "$root/audit-libc-abi.py" "$out/horizon" "$out/horizon-switch"
mkdir "$out/include"
(cd "$out/Con-app/Engine" && cbindgen --config cbindgen.toml src/ffi/mod.rs > "$out/include/con_engine.h")
archive="$out/horizon/engine/target/aarch64-nintendo-switch-newlib/debug/libcon_engine.a"
sh "$root/build-client.sh" "$out/include" "$archive" "$out/client"
sh "$root/build-combined-probe.sh" "$out/include" "$archive" "$out/combined"
printf 'Native files: %s/client/con-nx2.nro and %s/combined/con-nx2-combined.nro\n' "$out" "$out"
