#!/bin/bash
# Build the original pinned Con Linux desktop shell with only the opt-in NX2
# handoff patch. Does not sign in, allocate, or access an account.
set -euo pipefail
[ "$#" = 1 ] || { echo "Usage: $0 NEW_BUILD_DIRECTORY" >&2; exit 2; }
root=$(cd "$(dirname "$0")" && pwd)
mkdir -- "$1";out=$(realpath "$1")
git clone https://github.com/houqai/Con-app.git "$out/Con-app"
git -C "$out/Con-app" checkout --detach 7910b0686a4e4bf3e82febc035724fe82453a4b2
python3 "$root/patch-con-desktop.py" "$out/Con-app"
cd "$out/Con-app"
arch=$(uname -m)
Engine/build.sh "$arch-unknown-linux-gnu"
Platform/build.sh "$arch-unknown-linux-gnu"
./Scripts/build-linux.sh
mkdir "$out/desktop"
cp -a "work/linux/$arch/con/." "$out/desktop/"
cp "$root/send_ticket.py" "$root/run-on-switch.sh" "$root/README.md" "$out/desktop/"
cp LICENSE.txt THIRD-PARTY-NOTICES.md "$out/desktop/"
chmod +x "$out/desktop/run-on-switch.sh"
printf 'Linux desktop bridge: %s/desktop\n' "$out"
