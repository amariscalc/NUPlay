#!/bin/sh
# Compile the adapter against the actual upstream generated header.
# This is an ABI/compile check, not an engine link, an NRO or a service test.
set -eu
pin=7910b0686a4e4bf3e82febc035724fe82453a4b2
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ] || { [ "$#" -eq 2 ] && [ "$2" != "--host-test" ]; }; then
    echo "Usage: sh $0 /path/to/Con-app (checkout $pin) [--host-test]" >&2
    exit 2
fi
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
up=$(CDPATH= cd -- "$1" && pwd)
test "$(git -C "$up" rev-parse HEAD)" = "$pin" || { echo "Unexpected upstream revision" >&2; exit 1; }
git -C "$up" diff --quiet "$pin" -- Engine || { echo "Upstream Engine modified" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
(cd "$up/Engine" && cbindgen --config cbindgen.toml src/ffi/mod.rs > "$tmp/con_engine.h")
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -I "$tmp" -c "$root/con_nx2.c" -o "$tmp/con_nx2.o"
echo "Con ABI adapter compiled against upstream $pin (object only)"
if [ "${2:-}" = "--host-test" ]; then
    "${HOST_CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -I "$tmp" "$root/con_nx2.c" "$root/../../tests/test_con_nx2.c" -o "$tmp/con_nx2_test"
    "$tmp/con_nx2_test"
fi
