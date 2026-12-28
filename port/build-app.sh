#!/usr/bin/env bash
# Compiles audio, input and GiantsRecomp's game hooks for PS5 into build/libgiants-app.a.
# Usage: ./build-app.sh /path/to/GiantsRecomp
set -uo pipefail
game=$(cd "${1:?path to GiantsRecomp}" && pwd)
cd "$(dirname "$0")"
R=rexglue-sdk
T=$R/thirdparty
export PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$PWD/../probe/.deps/native/ps5-payload-sdk}
export CXX="sh $PWD/../probe/tooling/prospero-clang18"
export FLAGS="-std=c++23 -O2 -DNDEBUG -DNDEBUG -g0 -ferror-limit=6 -fexperimental-library -fexceptions -frtti -fno-strict-aliasing
 -ffp-model=strict -fno-char8_t -D_GNU_SOURCE -DSPDLOG_FMT_EXTERNAL -DFMT_HEADER_ONLY -DREX_HAS_VULKAN=1
 -DREXGLUE_BUILD_CONFIG=\"Release\" -I$game -I$game/src -I$game/generated/default
 -I$game/thirdparty/skylanders-portal/src -I$R/include -Ibuild/include -I$R -I$R/src -I$T -I$T/fmt/include
 -I$T/spdlog/include -I$T/simde -I$T/tomlplusplus/include -I$T/disruptorplus/include -I$T/utfcpp/source
 -I$T/xxHash -I$T/imgui -I$T/FFmpeg -I$T/sdl3/include -I$T/vulkan-headers/include
 -I$T/vulkan-memory-allocator/include -I$T/spirv-headers/include"
srcs="$(for s in audio_driver audio_system downmix xma_context xma_decoder xma_register_file nop/nop_audio_system; do echo $R/src/audio/$s.cpp; done)
$(for s in input_system device_assignment state_merge nop/nop_input_driver; do echo $R/src/input/$s.cpp; done)
$(ls "$game"/src/hooks/*.cpp)"
mkdir -p build/obj-app
: > build/app-errors.log
echo "$srcs" | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c '
    o=build/obj-app/$(basename "$1" .cpp).o
    [[ -f $o && $o -nt $1 ]] && exit 0
    if $CXX $FLAGS -c "$1" -o "$o" 2>"$o.log"; then rm "$o.log"
    else rm -f "$o"; { echo "=== $1"; grep -m4 -A2 "error:" "$o.log"; } >>build/app-errors.log; fi' _ {}
total=$(echo "$srcs" | wc -l); n=$(ls build/obj-app/*.o 2>/dev/null | wc -l)
echo "compiled $n of $total"
[[ $n == "$total" ]] || exit 1
rm -f build/libgiants-app.a
"$PS5_PAYLOAD_SDK/bin/llvm-ar" rcs build/libgiants-app.a build/obj-app/*.o && echo build/libgiants-app.a
