#!/usr/bin/env bash
# Compile et lance les tests unitaires. A lancer depuis un shell MSYS2 UCRT64 :  ./build/build_tests.sh
# (FFmpeg doit avoir ete compile avant avec ./build/build_ffmpeg.sh)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
# Chemins relatifs : un chemin absolu avec des espaces ("00 - Developpement") casserait
# les options renvoyees par pkgconf.
export PKG_CONFIG_PATH="third_party/ffmpeg/lib/pkgconfig"
PC="pkgconf --define-variable=prefix=third_party/ffmpeg"
mkdir -p out

g++ -std=c++17 -O1 -fno-exceptions -fno-rtti \
    -municode -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN \
    -Wall -Wno-missing-field-initializers \
    $($PC --cflags libavformat) \
    tools/unit_test.cpp src/config.cpp src/json_path.cpp src/youtube.cpp src/playlist.cpp src/no_exceptions.cpp \
    -o out/unit_test.exe \
    $($PC --static --libs libavformat libavcodec libswresample libavutil) \
    -lole32 -lbcrypt -static

./out/unit_test.exe
