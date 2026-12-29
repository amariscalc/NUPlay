#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
[[ $(cat VERSION) == 0.6.0 ]]
export JOBS=${JOBS:-6}
[[ $JOBS =~ ^[1-9][0-9]*$ ]] || exit 2
docker image inspect ounce-devkit >/dev/null
mkdir -p build dist
AURORA_RUN=$(mktemp -d "$PWD/build/run-XXXXXX")
export AURORA_RUN
echo "Build directory: $AURORA_RUN"
stage(){
  local name=$1
  shift
  echo ">>> $name"
  bash "scripts/build-$name.sh" "$@" 2>&1 | tee "$AURORA_RUN/$name.log"
}
stage cores
stage aurora "$AURORA_RUN/cores"
stage psp
stage ps2 "${OUNCEVK_DIR:-}"
stage flycast
stage 3ds
python3 scripts/package.py "$AURORA_RUN"
python3 scripts/package-sd.py
(cd dist && sha256sum -c SHA256SUMS)
