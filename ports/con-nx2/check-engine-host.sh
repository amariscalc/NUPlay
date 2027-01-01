#!/bin/sh
# Linux host only: build and link the pinned actual Rust engine (default Opus).
# This test deliberately supplies no cloud allocation; local UDP loopback only.
set -eu
pin=7910b0686a4e4bf3e82febc035724fe82453a4b2
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ] || { [ "$#" -eq 2 ] && [ "$2" != "--without-opus" ]; }; then
    echo "Usage: sh $0 /path/to/Con-app [--without-opus]" >&2
    exit 2
fi
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
up=$(CDPATH= cd -- "$1" && pwd)
test "$(git -C "$up" rev-parse HEAD)" = "$pin" || { echo "Unexpected upstream revision" >&2; exit 1; }
git -C "$up" diff --quiet "$pin" -- Engine || { echo "Upstream Engine modified" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
target="${CARGO_TARGET_DIR:-$up/Engine/target}"
mkdir -p "$target"
target=$(CDPATH= cd -- "$target" && pwd)
export CARGO_TARGET_DIR="$target"
(cd "$up/Engine" && cbindgen --config cbindgen.toml src/ffi/mod.rs > "$tmp/con_engine.h")
features=
if [ "${2:-}" = "--without-opus" ]; then features=--no-default-features; fi
if ! (cd "$up/Engine" && cargo rustc --locked --release --lib $features -- --print native-static-libs) >"$tmp/build.log" 2>&1; then
    cat "$tmp/build.log" >&2
    exit 1
fi
cat "$tmp/build.log"
# rustc emits the linker arguments for the native dependencies. Restrict
# the tokens to library/linker flags before passing them to the host C compiler.
libs=$(sed -n 's/^.*native-static-libs: //p' "$tmp/build.log" | tail -n 1)
test -n "$libs"
for lib in $libs; do
    case "$lib" in -l*|-Wl,*|-pthread) ;; *) echo "Unexpected native linker token: $lib" >&2; exit 1;; esac
done
"${HOST_CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -I "$tmp"     "$root/con_nx2.c" "$root/../../tests/test_con_nx2_real.c"     "$target/release/libcon_engine.a" $libs -o "$tmp/con_nx2_real"
"$tmp/con_nx2_real"
