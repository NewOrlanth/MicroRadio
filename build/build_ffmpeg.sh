#!/usr/bin/env bash
# Compile une version minimale et statique de FFmpeg pour MicroRadio.
# A lancer depuis un shell MSYS2 UCRT64 :  ./build/build_ffmpeg.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/third_party/ffmpeg-src"
BUILD="$ROOT/third_party/ffmpeg-build"
PREFIX="$ROOT/third_party/ffmpeg"

mkdir -p "$BUILD"
cd "$BUILD"

# Pas de -fdata-sections : avec MinGW, il envoie les tables vides (.bss)
# dans .data et ajoute ~1,5 Mo de zeros dans l'exe.
"$SRC/configure" \
  --prefix="$PREFIX" \
  --enable-static --disable-shared \
  --disable-autodetect \
  --disable-programs --disable-doc --disable-debug \
  --disable-avdevice --disable-avfilter --disable-swscale \
  --disable-x86asm \
  --enable-small --enable-lto \
  --disable-everything \
  --enable-schannel \
  --enable-protocol=http,https,tcp,tls,hls,crypto,file \
  --enable-demuxer=mp3,aac,ogg,flac,hls,mpegts,mov,matroska,wav \
  --enable-decoder=mp3float,aac,aac_latm,vorbis,opus,flac,pcm_s16le \
  --enable-parser=mpegaudio,aac,aac_latm,vorbis,opus,flac \
  --enable-swresample \
  --extra-cflags="-Os -ffunction-sections"

make -j"$(nproc)"
make install

# Chemins relatifs a ${prefix} dans les .pc : avec pkgconf --define-prefix, le projet
# reste compilable si son dossier est deplace ou renomme.
sed -i -e 's#^libdir=.*#libdir=${prefix}/lib#' -e 's#^includedir=.*#includedir=${prefix}/include#' \
    "$PREFIX"/lib/pkgconfig/*.pc

echo
echo "FFmpeg installe dans $PREFIX"
ls -l "$PREFIX/lib"
