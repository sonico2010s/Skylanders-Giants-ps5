#!/usr/bin/env bash
# Compiles the C++ generated from your default.xex for PS5 into build/libgiants-code.a.
# Usage: ./build-game.sh /path/to/GiantsRecomp   (with generated/default already there)
# Run build-core.sh first. It can be stopped and started again: finished files are kept.
set -euo pipefail
game=$(cd "${1:?path to GiantsRecomp}" && pwd)
cd "$(dirname "$0")"
export PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$PWD/../probe/.deps/native/ps5-payload-sdk}
export CXX="sh $PWD/../probe/tooling/prospero-clang18"
R=$PWD/rexglue-sdk
gen=$game/generated/default
[[ -f $gen/sources.cmake ]] || { echo "no generated code in $gen" >&2; exit 1; }
export FLAGS="-std=c++23 -O2 -DNDEBUG -DNDEBUG -g0 -fexceptions -frtti -fno-strict-aliasing -ffp-model=strict -fno-char8_t \
 -fexperimental-library -D_GNU_SOURCE -DSPDLOG_FMT_EXTERNAL -DFMT_HEADER_ONLY \
 -I$gen -I$game -I$game/src -I$R/include -I$PWD/build/include -I$R -I$R/thirdparty/fmt/include \
 -I$R/thirdparty/spdlog/include -I$R/thirdparty/simde -I$R/thirdparty/tomlplusplus/include"
mkdir -p build/obj-game
rm -f build/game-errors.log
ls "$gen"/*.cpp | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c '
    o=build/obj-game/$(basename "$1" .cpp).o
    [[ -f $o && $o -nt $1 ]] && exit 0
    if $CXX $FLAGS -c "$1" -o "$o.tmp" 2>"$o.log"; then mv "$o.tmp" "$o"; rm "$o.log"
    else echo "=== $1" >>build/game-errors.log; head -40 "$o.log" >>build/game-errors.log; fi' _ {}
total=$(ls "$gen"/*.cpp | wc -l); done_n=$(ls build/obj-game/*.o | wc -l)
echo "compiled $done_n of $total"
[[ $done_n == "$total" ]]
rm -f build/libgiants-code.a
"$PS5_PAYLOAD_SDK/bin/llvm-ar" rcs build/libgiants-code.a build/obj-game/*.o
echo build/libgiants-code.a
