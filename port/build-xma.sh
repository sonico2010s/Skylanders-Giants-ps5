#!/usr/bin/env bash
# Compiles the parts of FFmpeg that decode the game's XMA audio into build/libxma-ps5.a.
set -uo pipefail
cd "$(dirname "$0")"
export PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$PWD/../probe/.deps/native/ps5-payload-sdk}
export CC="sh $PWD/../probe/tooling/prospero-clang18"
T=rexglue-sdk/thirdparty
export F=$T/FFmpeg
mkdir -p build/obj-xma build/ffmpeg-overlay/libavcodec
cp $T/ffmpeg-overlay/{codec,parser,bsf}_list.c build/ffmpeg-overlay/libavcodec/
srcs=$(python3 - <<'PY'
import re
t=open('rexglue-sdk/thirdparty/CMakeLists.txt').read()
a=t.index('add_library(libavutil STATIC')
b=t.index('target_include_directories(libavcodec BEFORE')
out=[]
# The plain lists and the x86-64 ones; not the Windows or ARM64 blocks.
for block in re.findall(r'(?:add_library\(libav\w+ STATIC|if\(IS_X86_64\)\s*target_sources\(libav\w+ PRIVATE)(.*?)\)\s*\n',t[a:b],re.S):
    out+=re.findall(r'\$\{FFMPEG_DIR\}/(\S+\.c)',block)
print('\n'.join(dict.fromkeys(out)))
PY
)
: > build/xma-errors.log
echo "$srcs" | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c '
    o=build/obj-xma/$(echo "$1" | tr / _).o
    [[ -f $o && $o -nt $F/$1 ]] && exit 0
    $CC -x c -std=c11 -O2 -DNDEBUG -g0 -w -D_GNU_SOURCE -DHAVE_AV_CONFIG_H -D_USE_MATH_DEFINES \
        -Ibuild/ffmpeg-overlay -I$F -I$F/compat/atomics/gcc -c "$F/$1" -o "$o" 2>"$o.log"
    if [[ $? == 0 ]]; then rm "$o.log"; else rm -f "$o"; { echo "=== $1"; grep -m3 -A2 "error:" "$o.log"; } >>build/xma-errors.log; fi' _ {}
total=$(echo "$srcs" | wc -l); n=$(ls build/obj-xma/*.o 2>/dev/null | wc -l)
echo "compiled $n of $total"
[[ $n == "$total" ]] || exit 1
rm -f build/libxma-ps5.a
"$PS5_PAYLOAD_SDK/bin/llvm-ar" rcs build/libxma-ps5.a build/obj-xma/*.o && echo build/libxma-ps5.a
