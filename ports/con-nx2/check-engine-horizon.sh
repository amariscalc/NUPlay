#!/bin/sh
# Experimental compile-only stage: no libounce link, no NRO, no network session.
# The pinned Switch 1 portability patches are external build inputs, not vendored.
set -eu
con_pin=7910b0686a4e4bf3e82febc035724fe82453a4b2
horizon_pin=ff30ca80c01dcaed260f4284a8157c63352dae9f
toolchain=nightly-2026-10-25
if [ "$#" -lt 3 ] || [ "$#" -gt 4 ] || { [ "$#" -eq 4 ] && [ "$4" != "--check" ] && [ "$4" != "--dev" ]; }; then
    echo "Usage: sh $0 /path/to/Con-app /path/to/horizon-switch /path/to/new-build-dir [--check|--dev]" >&2
    exit 2
fi
up=$(CDPATH= cd -- "$1" && pwd)
horizon=$(CDPATH= cd -- "$2" && pwd)
test "$(git -C "$up" rev-parse HEAD)" = "$con_pin"
test "$(git -C "$horizon" rev-parse HEAD)" = "$horizon_pin"
git -C "$up" diff --quiet "$con_pin" -- Engine
git -C "$horizon" diff --quiet "$horizon_pin" -- switch
# Never overwrite an existing build or source directory.
mkdir -- "$3"
out=$(CDPATH= cd -- "$3" && pwd)
switch="$horizon/switch"
export SWITCH_BUILD="$out/std"
export RUST_TOOLCHAIN="$toolchain"
export __CARGO_TESTS_ONLY_SRC_ROOT="$SWITCH_BUILD/rust-src/library"
bash "$switch/scripts/prepare-std.sh"
mkdir "$out/engine"
cp "$up/Engine/Cargo.toml" "$up/Engine/Cargo.lock" "$out/engine/"
cp -R "$up/Engine/src" "$up/Engine/tests" "$out/engine/"
# Reuse upstream Horizon AArch64 std/libc/getrandom patches, keeping the
# project's libc and std on the same ABI. Change only the disposable copy.
printf '\n[patch.crates-io]\nlibc = { path = "%s/patches/libc-0.2.191" }\ngetrandom = { path = "%s/patches/getrandom-0.2.17" }\n' "$switch" "$switch" >> "$out/engine/Cargo.toml"
cd "$out/engine"
cargo +"$toolchain" update -p libc --precise 0.2.191
export CARGO_BUILD_JOBS="${CARGO_BUILD_JOBS:-1}"
export CARGO_TARGET_AARCH64_NINTENDO_SWITCH_NEWLIB_RUSTFLAGS='-C target-cpu=cortex-a78c'
if [ "${4:-}" = "--check" ]; then
    export CARGO_PROFILE_DEV_DEBUG=0
    cargo +"$toolchain" -Zbuild-std=std,panic_abort -Zjson-target-spec check --locked --no-default-features --lib --target "$switch/aarch64-nintendo-switch-newlib.json"
    exit 0
fi
profile=release
flag=--release
if [ "${4:-}" = "--dev" ]; then
    export CARGO_PROFILE_DEV_DEBUG=0
    profile=debug
    flag=
fi
cargo +"$toolchain" -Zbuild-std=std,panic_abort -Zjson-target-spec build --locked $flag --no-default-features --lib --target "$switch/aarch64-nintendo-switch-newlib.json"
archive="$out/engine/target/aarch64-nintendo-switch-newlib/$profile/libcon_engine.a"
test -s "$archive"
# GNU readelf also handles an archive member-by-member. Require ARM64 ELF
# objects if the host offers readelf; this still does not validate linking.
if command -v readelf >/dev/null 2>&1; then
    readelf -h "$archive" 2>/dev/null | awk '/Machine:/ { n++; if ($2 != "AArch64") bad=1 } END { if (!n || bad) exit 1; printf "%d AArch64 ELF objects\n", n }'
fi
printf 'Experimental Rust static archive: %s\n' "$archive"
