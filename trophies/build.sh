#!/usr/bin/env bash
# Builds relay.elf (installs the trophies) and watcher.elf (unlocks them while
# playing). SPDX-License-Identifier: GPL-3.0-or-later
# Usage: build.sh PS5_PAYLOAD_SDK RecompTrophy
#   PS5_PAYLOAD_SDK  ps5-payload-dev/sdk, installed, recent enough for your firmware
#   RecompTrophy     a clone of it
# The achievement names come from your own default.xex: put the small one the
# game writes (SGPS00002/UserData/giants/game/default.xex) next to this script.
set -euo pipefail
sdk=$(cd "$1" && pwd); R=$(cd "$2" && pwd)
cd "$(dirname "$0")"
[[ -f default.xex ]] || { echo "default.xex is missing (see above)" >&2; exit 2; }
mkdir -p out
cat > out/text.cpp <<'CPP'
const char* T(const char* a, const char*) { return a; }
namespace text { bool Portuguese() { return false; } }
CPP
cc -O1 -c "$R/third_party/libmspack/lzxd.c" -I"$R/third_party/libmspack" -o out/lzxd.o
cc -O1 -c "$R/third_party/tiny-aes-c/aes.c" -o out/aes.o
c++ -std=c++20 -O1 -I"$R/src" -I"$R/third_party/libmspack" -I"$R/third_party/tiny-aes-c" \
    names.cpp out/text.cpp "$R/src/game.cpp" out/lzxd.o out/aes.o -o out/names
out/names default.xex > map.inc
"$sdk/bin/prospero-clang" -O2 -o out/relay.elf relay.c
"$sdk/bin/prospero-clang" -O2 -o out/watcher.elf watcher.c -lSceNotification
echo "out/relay.elf out/watcher.elf"
