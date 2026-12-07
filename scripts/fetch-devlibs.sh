#!/bin/sh
# Copy the handheld's aarch64 SDL2/SDL2_ttf/freetype libraries for cross-linking.
set -eu
HOST=${1:-192.168.124.62}
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CONNECT="$ROOT/../testbed/connect.sh"
OUT="$ROOT/build/devlibs"
mkdir -p "$OUT"
get() { "$CONNECT" "$HOST" "cat /$1" > "$OUT/$2"; }
get usr/lib64/libSDL2-2.0.so.0     libSDL2-2.0.so.0
get usr/lib64/libSDL2_ttf-2.0.so.0 libSDL2_ttf-2.0.so.0
get usr/lib64/libfreetype.so.6     libfreetype.so.6
get usr/lib64/libbz2.so.1.0        libbz2.so.1.0
get usr/lib64/libpng16.so.16       libpng16.so.16
get usr/lib64/libz.so.1            libz.so.1
ln -sf libSDL2-2.0.so.0 libSDL2.so
ln -sf libSDL2_ttf-2.0.so.0 libSDL2_ttf.so
ln -sf libfreetype.so.6 libfreetype.so
ln -sf libbz2.so.1.0 libbz2.so
ln -sf libpng16.so.16 libpng16.so
ln -sf libz.so.1 libz.so
echo "device libraries in $OUT"
