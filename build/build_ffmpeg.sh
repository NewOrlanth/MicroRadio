#!/usr/bin/env bash
# Compile une version minimale et statique de FFmpeg pour MicroRadio.
# A lancer depuis un shell MSYS2 UCRT64 :  ./build/build_ffmpeg.sh
# Telecharge d'abord les sources (archive officielle, empreinte verifiee) si
# third_party/ffmpeg-src n'existe pas.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/third_party/ffmpeg-src"
BUILD="$ROOT/third_party/ffmpeg-build"
PREFIX="$ROOT/third_party/ffmpeg"

FFMPEG_VERSION=9.0.2
FFMPEG_SHA256=8c3850283eb25fa026482078a04051e0be17347b09ef81a0849bec15a96e002e
FFMPEG_URL="https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VERSION.tar.xz"

if [ ! -f "$SRC/configure" ]; then
  ARCHIVE="$ROOT/third_party/ffmpeg-$FFMPEG_VERSION.tar.xz"
  mkdir -p "$ROOT/third_party"
  if [ ! -f "$ARCHIVE" ]; then
    echo "Telechargement de FFmpeg $FFMPEG_VERSION..."
    curl -fL --retry 3 --connect-timeout 30 -o "$ARCHIVE.part" "$FFMPEG_URL"
    mv "$ARCHIVE.part" "$ARCHIVE"
  fi
  if ! echo "$FFMPEG_SHA256  $ARCHIVE" | sha256sum -c --status; then
    echo "Empreinte SHA-256 incorrecte pour $ARCHIVE : fichier supprime, relancer le script." >&2
    rm -f "$ARCHIVE"
    exit 1
  fi
  # Extraction a cote puis renommage : pas de dossier de sources a moitie extrait.
  rm -rf "$SRC.part"
  mkdir -p "$SRC.part"
  tar -xJf "$ARCHIVE" -C "$SRC.part" --strip-components=1
  mv "$SRC.part" "$SRC"
fi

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
