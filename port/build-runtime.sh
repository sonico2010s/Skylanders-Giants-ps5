#!/usr/bin/env bash
# Compiles the Xbox kernel, system and filesystem parts of rexglue for PS5 into
# build/librexruntime-ps5.a. Run build-core.sh first.
set -uo pipefail
cd "$(dirname "$0")"
R=rexglue-sdk
export PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$PWD/../probe/.deps/native/ps5-payload-sdk}
export CXX="sh $PWD/../probe/tooling/prospero-clang18"
export CC="$CXX -x c"
T=$R/thirdparty
export INC="-I$R/include -Ibuild/include -I$R -I$R/src -I$T -I$T/fmt/include -I$T/spdlog/include -I$T/simde
 -I$T/tomlplusplus/include -I$T/disruptorplus/include -I$T/utfcpp/source -I$T/xxHash -I$T/sdl3/include
 -I$T/imgui -I$T/o1heap/o1heap -I$T/libmspack/cabextract/mspack -I$T/vulkan-headers/include
 -I$T/vulkan-memory-allocator/include -I$T/spirv-headers/include -I$R/src/filesystem/devices"
export CXXF="-std=c++23 -O2 -DNDEBUG -DNDEBUG -g0 -ferror-limit=6 -fexperimental-library -fexceptions -frtti -fno-strict-aliasing
 -ffp-model=strict -fno-char8_t -D_GNU_SOURCE -DSPDLOG_FMT_EXTERNAL -DFMT_HEADER_ONLY -DREX_HAS_VULKAN=1
 -DREXGLUE_BUILD_CONFIG=\"Release\""
srcs=$(python3 - <<'PY'
import re
r='rexglue-sdk/'
def block(f, pat): return [l for l in re.search(pat, re.sub(r'#.*','',open(r+f).read()), re.S).group(1).split() if l.endswith(('.cpp','.c'))]
for s in block('src/system/CMakeLists.txt', r'set\(REXSYSTEM_SOURCES(.*?)\n\)'): print('src/system/'+s)
for s in block('src/kernel/CMakeLists.txt', r'set\(REXKERNEL_SOURCES(.*?)\n\)'): print('src/kernel/'+s)
for s in block('src/filesystem/CMakeLists.txt', r'add_library\(rexfilesystem OBJECT(.*?)\n\)'): print('src/filesystem/'+s)
for s in ['thirdparty/crypto/rijndael-alg-fst.c','thirdparty/crypto/rc4.c',
          'thirdparty/aes_128/aes.c','thirdparty/libmspack/cabextract/mspack/lzxd.c','thirdparty/o1heap/o1heap/o1heap.c']:
    print(s)
PY
)
mkdir -p build/obj-rt
: > build/runtime-errors.log
for s in $srcs; do [[ -f $R/$s ]] && echo "$s" || echo "missing $s" >&2; done |
xargs -P "${JOBS:-$(nproc)}" -I{} bash -c '
    R=rexglue-sdk; s=$1; o=build/obj-rt/$(echo "$s" | tr / _).o
    [[ -f $o && $o -nt $R/$s ]] && exit 0
    if [[ $s == *.c ]]; then
        extra=""; [[ $s == *o1heap* ]] && extra="-DO1HEAP_CONFIG_HEADER=\"$PWD/$R/include/rex/o1heap_config.h\""
        $CC -O2 -DNDEBUG -g0 -D_GNU_SOURCE $INC $extra -w -c "$R/$s" -o "$o" 2>"$o.log"
    else $CXX $CXXF $INC -c "$R/$s" -o "$o" 2>"$o.log"; fi
    if [[ $? == 0 ]]; then rm "$o.log"; else rm -f "$o"; echo "=== $s" >>build/runtime-errors.log; grep -m4 -A3 "error:" "$o.log" >>build/runtime-errors.log; fi' _ {}
total=$(echo "$srcs" | grep -c .); n=$(ls build/obj-rt/*.o 2>/dev/null | wc -l)
echo "compiled $n of $total"
[[ $n == "$total" ]] || exit 1
rm -f build/librexruntime-ps5.a
"$PS5_PAYLOAD_SDK/bin/llvm-ar" rcs build/librexruntime-ps5.a build/obj-rt/*.o && echo build/librexruntime-ps5.a
