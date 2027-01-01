#!/bin/bash
# Interactive local pairing for an already built patched Con Linux client.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
[[ -x "$root/con" && -x "$root/con-login" && -f "$root/send_ticket.py" ]] || {
    echo "Missing desktop build (con, con-login or send_ticket.py)." >&2; exit 1;
}
python3 - <<'PY'
import ctypes,ctypes.util
s=ctypes.util.find_library("sodium")
if not s: raise SystemExit("Install libsodium (Ubuntu: sudo apt install libsodium23).")
ctypes.CDLL(s)
PY
read -rp 'Switch IPv4 address: ' CON_NX2_TARGET
read -rp 'Switch port: ' CON_NX2_PORT
read -rsp 'One-use key (64 hex characters): ' CON_NX2_KEY
printf '\n'
[[ "$CON_NX2_KEY" =~ ^[[:xdigit:]]{64}$ && "$CON_NX2_PORT" =~ ^[0-9]{1,5}$ ]] || { echo "Invalid pairing details."; exit 1; }
export CON_NX2_TARGET CON_NX2_PORT CON_NX2_KEY
export CON_NX2_HELPER="$root/send_ticket.py"
cd "$root"
# Forward optional CLI arguments (including upstream --play), never the key.
./con "$@"
