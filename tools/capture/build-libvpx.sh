#!/bin/bash
# Builds libvpx (BSD licence; the director approved bundling it on 24 Dec 2026) for Capture's WebM export:
# the VP9 encoder only, as static libraries, for Windows (MinGW, what the suite ships) and for this machine
# (so the native tests can encode too). Writes libs/third_party/libvpx/{include,lib/win64,lib/native,LICENSE,...}.
#   tools/capture/build-libvpx.sh [work folder]
# Needs git, nasm, make and x86_64-w64-mingw32-gcc.
set -euo pipefail
TAG=v1.17.0
COMMIT=6df3ec34557879fff673706f4a1d9fbd0f3a6f0e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
WORK=${1:-/tmp/nr-libvpx}
OUT=$ROOT/libs/third_party/libvpx
mkdir -p "$WORK"
if [ ! -d "$WORK/src" ]; then
  git clone -q --depth 1 --branch "$TAG" https://github.com/webmproject/libvpx "$WORK/src"
fi
[ "$(git -C "$WORK/src" rev-parse HEAD)" = "$COMMIT" ] || { echo "libvpx $TAG isn't the expected commit"; exit 1; }

COMMON=(--disable-vp8 --enable-vp9-encoder --disable-vp9-decoder --disable-examples --disable-tools --disable-docs
        --disable-unit-tests --disable-webm-io --disable-libyuv --enable-static --disable-shared --disable-install-docs
        --disable-install-bins --as=nasm)

build() {  # name target [extra]
  local dir=$WORK/build-$1
  rm -rf "$dir" && mkdir -p "$dir"
  (cd "$dir" && "${@:3}" "$WORK/src/configure" --target="$2" "${COMMON[@]}" > configure.log && make -j"$(nproc)" > make.log 2>&1)
  mkdir -p "$OUT/lib/$1"
  cp "$dir/libvpx.a" "$OUT/lib/$1/"
}
build win64 x86_64-win64-gcc env CROSS=x86_64-w64-mingw32-
build native x86_64-linux-gcc env CFLAGS=-fPIC CXXFLAGS=-fPIC
x86_64-w64-mingw32-strip -g "$OUT/lib/win64/libvpx.a"
strip -g "$OUT/lib/native/libvpx.a"

rm -rf "$OUT/include" && mkdir -p "$OUT/include/vpx"
for h in vpx_codec.h vpx_encoder.h vpx_image.h vpx_integer.h vp8.h vp8cx.h vpx_ext_ratectrl.h vpx_tpl.h; do
  cp "$WORK/src/vpx/$h" "$OUT/include/vpx/"
done
cp "$WORK/src/LICENSE" "$WORK/src/PATENTS" "$WORK/src/AUTHORS" "$OUT/"
echo "libvpx $TAG ($COMMIT): VP9 encoder, built with $(x86_64-w64-mingw32-gcc -dumpversion) (MinGW) and $(gcc -dumpversion)" > "$OUT/VERSION.txt"
du -sh "$OUT"/lib/*/libvpx.a
