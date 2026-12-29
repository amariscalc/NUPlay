#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# nuplay-home for a PC, with a made-up console (plat_host.c), then its tests. Needs gcc, zstd and json-c headers, python3-cryptography,
# and build/loader_main (make).   usage: tests/build.sh NUPlay.nro
set -euo pipefail
nro=$(realpath "${1:?which NUPlay.nro?}"); cd "$(dirname "$0")/.."
O=$(mktemp -d)
SS="util home home_prebuild pkg nsp crypto hosts klfs titleinfo stage nupkg stand vfs_split wb ncz nup nup_stream fixes compat_words aoc dlcpkg dumpcheck compat/a64 compat/nsofile compat/cmpt compat/compat"
C="gcc -g -O1 -fsanitize=address,undefined -fno-sanitize=alignment -std=gnu11 -ffunction-sections -fdata-sections -include zstd_errors.h -Wall -Wno-format-truncation -DADD_TO_HOME=1 -DEDITION_HOSTS=0 -DSEEDSWAP_VERSION=\\\"1.13.0\\\" -Iseedswap -Iforwarder"
N="-Dsha256_init=fwd_sha256_init -Dsha256_update=fwd_sha256_update -Dsha256_final=fwd_sha256_final -Dsha256_oneshot=fwd_sha256_oneshot"
{ for f in $SS; do echo "$C -c seedswap/$f.c -o $O/${f//\//_}.o"; done
  echo "$C -c source/main.c -o $O/main.o"; echo "$C -c tests/plat_host.c -o $O/plat_host.o"
  for f in nsp_core lz4_min sha256; do echo "$C -Iseedswap/vendor -include seedswap/stb_cfg.h $N -c forwarder/$f.c -o $O/f_$f.o"; done
  echo "gcc -w -O2 -c seedswap/stb_impl.c -o $O/stb.o"; echo "gcc -w -O2 -c seedswap/zbic.c -o $O/zbic.full"; echo "gcc -c tests/blobs.S -o $O/blobs.o"
} | xargs -P"$(nproc)" -d '\n' -I{} sh -c '{}'
objcopy --keep-global-symbol=zbic_decompress "$O/zbic.full" "$O/zbic.o"
# (what the icon never reaches of SeedSwap isn't here: --gc-sections drops it)
gcc -fsanitize=address,undefined -no-pie -Wl,--gc-sections -Wl,--unresolved-symbols=ignore-in-object-files "$O"/*.o -o "$O/nuplay-home" -lzstd -ljson-c -lz -lm -lpthread
python3 tests/test_home.py "$O/nuplay-home" "$nro"
