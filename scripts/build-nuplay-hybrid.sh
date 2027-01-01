#!/usr/bin/env bash
set -eo pipefail

set -e
export DEVKITPRO=/opt/devkitpro
export DEVKITA64=$DEVKITPRO/devkitA64
export PATH=$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH
P=$DEVKITPRO/portlibs/switch2
export PKG_CONFIG_PATH="$P/lib/pkgconfig"
export PKG_CONFIG_LIBDIR="$P/lib/pkgconfig"
FLAGS="-I$P/include"
ILIBS=""
GLIBS=""
MLIBS=""
# Multimedia libraries only; keep the Switch 2 graphics and libounce toolchain.
PC=$(command -v pkg-config || command -v aarch64-none-elf-pkg-config || true)
if [ -z "$PC" ]; then echo "ERROR: pkg-config not found"; exit 1; fi
MP=""
for CANDIDATE in "$P" "$DEVKITPRO/portlibs/switch"; do
 if [ -f "$CANDIDATE/include/libavformat/avformat.h" ] && [ -f "$CANDIDATE/lib/libavformat.a" ] &&
    PKG_CONFIG_PATH="$CANDIDATE/lib/pkgconfig" PKG_CONFIG_LIBDIR="$CANDIDATE/lib/pkgconfig" "$PC" --static --exists libavformat libavcodec libswscale libswresample libavutil; then
  MP="$CANDIDATE"; break
 fi
done
if [ -z "$MP" ]; then echo "ERROR: FFmpeg archives or pkg-config dependencies missing; refusing metadata-only build"; exit 1; fi
media_pc() { PKG_CONFIG_PATH="$MP/lib/pkgconfig" PKG_CONFIG_LIBDIR="$MP/lib/pkgconfig" "$PC" "$@"; }
echo "FFmpeg prefix: $MP"
media_pc --modversion libavformat libavcodec libswscale libswresample libavutil
if [ "$MP" != "$P" ]; then echo "WARNING: testing Switch 1 multimedia archives with libounce; ABI/runtime compatibility unverified"; fi
MCFLAGS=$(media_pc --cflags libavformat libavcodec libswscale libswresample libavutil)
MRAW=$(media_pc --static --libs libavformat libavcodec libswscale libswresample libavutil)
# Avoid accidentally using the Switch 1 system library or its headers.
for arg in $MCFLAGS; do
 case "$arg" in *"/libnx/"*|*"/libnx") ;; *) FLAGS="$FLAGS $arg" ;; esac
done
FLAGS="$FLAGS -I$MP/include -DNX2_MEDIA"
MLIBS="-Wl,--start-group"
for arg in $MRAW; do
 case "$arg" in
  -lnx|*"/libnx/"*|*"/libnx") ;;
  -l*) name=${arg#-l}; if [ -f "$MP/lib/lib$name.a" ]; then MLIBS="$MLIBS $MP/lib/lib$name.a"; else MLIBS="$MLIBS $arg"; fi ;;
  *) MLIBS="$MLIBS $arg" ;;
 esac
done
# Downloading covers and multimedia releases: curl, over the console's TLS service.
if [ ! -f "$MP/lib/libcurl.a" ] || [ ! -f "$MP/include/curl/curl.h" ]; then echo "ERROR: libcurl missing"; exit 1; fi
FLAGS="$FLAGS -DNX2_NET"
MLIBS="$MLIBS $MP/lib/libcurl.a"
# Official ZIP releases use the existing portlibs zlib (raw DEFLATE).
if [ ! -f "$MP/include/zlib.h" ] || [ ! -f "$MP/lib/libz.a" ]; then echo "ERROR: zlib missing"; exit 1; fi
MLIBS="$MLIBS $MP/lib/libz.a"
MLIBS="$MLIBS -lnx -lm -Wl,--end-group"
echo "FFmpeg static link: $MLIBS"
echo "WebM playback enabled in compilation; runtime not yet verified"
if [ "$IMAGE_MODE" = system ]; then
 ILIBS="-L$P/lib -lpng -lz -ljpeg"
else
 FLAGS="$FLAGS -DNX2_STB_IMAGE"
fi
if [ "$GPU_MODE" != off ] && [ -f "$P/lib/libEGL.a" ] && [ -f "$P/include/EGL/egl.h" ] && [ -f "$P/include/GLES2/gl2.h" ]; then
 GLIBS="-L$P/lib -lEGL"
 if command -v pkg-config >/dev/null && pkg-config --exists egl; then GLIBS=$(pkg-config --static --libs egl); fi
 FLAGS="$FLAGS -DNX2_GPU"
 echo "EGL GPU presentation enabled"
fi
make -B -f Makefile.hybrid EXTRA_CPP="$FLAGS" IMAGE_LIBS="$ILIBS" GPU_LIBS="$GLIBS" MEDIA_LIBS="$MLIBS"
echo "Media-enabled NRO linked successfully"

