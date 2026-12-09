#!/usr/bin/env bash
# Compile dist/MicroRadio.exe. A lancer depuis un shell MSYS2 UCRT64 :  ./build/build.sh
# (FFmpeg doit avoir ete compile avant avec ./build/build_ffmpeg.sh)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
# Chemins relatifs : un chemin absolu avec des espaces ("00 - Developpement") casserait
# les options renvoyees par pkgconf.
export PKG_CONFIG_PATH="third_party/ffmpeg/lib/pkgconfig"
PC="pkgconf --define-variable=prefix=third_party/ffmpeg"
mkdir -p out dist

windres -O coff -I src src/resource.rc out/resource.o

g++ -std=c++17 -Os -flto -ffunction-sections -fno-exceptions -fno-rtti \
    -municode -mwindows -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN \
    -Wall -Wno-missing-field-initializers \
    $($PC --cflags libavformat) \
    src/*.cpp out/resource.o \
    -o dist/MicroRadio.exe \
    $($PC --static --libs libavformat libavcodec libswresample libavutil) \
    -lole32 -lshell32 -luser32 -ladvapi32 -lbcrypt \
    -static -s -Wl,--gc-sections

ls -l dist/MicroRadio.exe
