#!/usr/bin/env bash
# Compiles rexglue's Xenos GPU emulation and its Vulkan presenter for PS5 into
# build/librexgpu-ps5.a.
set -uo pipefail
cd "$(dirname "$0")"
R=rexglue-sdk
T=$R/thirdparty
export PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$PWD/../probe/.deps/native/ps5-payload-sdk}
export CXX="sh $PWD/../probe/tooling/prospero-clang18"
export FLAGS="-std=c++23 -O2 -DNDEBUG -DNDEBUG -g0 -ferror-limit=6 -fexperimental-library -fexceptions -frtti -fno-strict-aliasing
 -ffp-model=strict -fno-char8_t -D_GNU_SOURCE -DSPDLOG_FMT_EXTERNAL -DFMT_HEADER_ONLY -DREX_HAS_VULKAN=1
 -DREXGLUE_BUILD_CONFIG=\"Release\" -DREX_HAS_FIDELITYFX_SDK=1 -include rex/ps5_atomic_ref.h -I$R/include -Ibuild/include -I$R -I$R/src -I$T
 -I$T/fmt/include -I$T/spdlog/include -I$T/simde -I$T/tomlplusplus/include -I$T/disruptorplus/include
 -I$T/utfcpp/source -I$T/xxHash -I$T/imgui -I$T/stb -I$T/renderdoc -I$T/glslang -I$T/spirv-tools/include
 -I$T/vulkan-headers/include -I$T/vulkan-memory-allocator/include -I$T/spirv-headers/include"
srcs=$(python3 - <<'PY'
import re
g=re.sub(r'#.*','',open('rexglue-sdk/src/graphics/CMakeLists.txt').read())
def lst(name): return re.search(r'set\('+name+r'\s(.*?)\)',g,re.S).group(1).split()
out=['src/graphics/'+s for n in ('REXGPU_NATIVE_BASE_SOURCES',) for s in lst(n)]
x=re.search(r'set\(REXGPU_XENOS_SOURCES(.*?)\n\)',g,re.S).group(1)
out+=['src/graphics/'+s for s in x.split() if s.endswith('.cpp') and s!='plugin_main.cpp']
out+=['src/graphics/'+s for n in ('REXGPU_XENOS_SPIRV_SOURCES','REXGPU_XENOS_VULKAN_SOURCES') for s in lst(n)]
u=re.sub(r'#.*','',open('rexglue-sdk/src/ui/CMakeLists.txt').read())
out+=['src/ui/'+s for s in re.search(r'set\(REXUI_VULKAN_SOURCES(.*?)\)',u,re.S).group(1).split() if 'moltenvk' not in s]
out+=['src/ui/%s.cpp'%s for s in ('graphics_upload_buffer_pool','graphics_util','presenter','renderdoc_api')]
out+=['thirdparty/glslang/SPIRV/%s.cpp'%s for s in ('SpvBuilder','SpvPostProcess','InReadableOrder','Logger','doc','disassemble','GlslangToSpv','SpvTools')]
# The GLSL front end: the command processor compiles its own helper shaders.
import glob, os
for d in ('MachineIndependent','MachineIndependent/preprocessor','GenericCodeGen'):
    out+=sorted(os.path.relpath(f,'rexglue-sdk') for f in glob.glob('rexglue-sdk/thirdparty/glslang/glslang/%s/*.cpp'%d))
out+=['thirdparty/glslang/glslang/OSDependent/Unix/ossource.cpp','thirdparty/glslang/OGLCompilersDLL/InitializeDll.cpp','src/ui/immediate_drawer.cpp']
print('\n'.join(dict.fromkeys(out)))
PY
)
# CMake normally writes glslang's version header.
mkdir -p build/obj-gpu build/include/glslang
sed 's/<major>/15/;s/<minor>/0/;s/<patch>/0/;s/<flavor>//' $T/glslang/build_info.h.tmpl > build/include/glslang/build_info.h
: > build/gpu-errors.log
echo "$srcs" | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c '
    s=$1; o=build/obj-gpu/$(echo "$s" | tr / _).o
    [[ -f $o && $o -nt rexglue-sdk/$s ]] && exit 0
    if $CXX $FLAGS -c "rexglue-sdk/$s" -o "$o" 2>"$o.log"; then rm "$o.log"
    else rm -f "$o"; { echo "=== $s"; grep -m4 -A2 "error:" "$o.log"; } >>build/gpu-errors.log; fi' _ {}
total=$(echo "$srcs" | grep -c .); n=$(ls build/obj-gpu/*.o 2>/dev/null | wc -l)
echo "compiled $n of $total"
[[ $n == "$total" ]] || exit 1
rm -f build/librexgpu-ps5.a
"$PS5_PAYLOAD_SDK/bin/llvm-ar" rcs build/librexgpu-ps5.a build/obj-gpu/*.o && echo build/librexgpu-ps5.a
