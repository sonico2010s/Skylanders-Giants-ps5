#!/usr/bin/env bash
# Links the game into the title, game-title/dist/SGPS00002.
# Usage: ./build-title.sh /path/to/GiantsRecomp
# Run build-core.sh, build-runtime.sh, build-xma.sh, build-game.sh and
# build-app.sh first. The result contains your game's code: do not share it.
set -euo pipefail
game=$(cd "${1:?path to GiantsRecomp}" && pwd)
cd "$(dirname "$0")"
[[ -f ../probe/.deps/native/libclang_rt.builtins-x86_64.a ]] || { echo "run ../probe/build-probe.sh first" >&2; exit 2; }
R=rexglue-sdk
T=$R/thirdparty
D=game-title
mkdir -p $D/src $D/lib build/obj-boot
cp -r ../probe/tools ../probe/tooling ../probe/vendor ../probe/sce_sys ../probe/LICENSE ../probe/runtime $D/
ln -sfn ../../probe/.deps $D/.deps
sed -i 's/PPSA99160/PPSA99162/g; s/GIANTSPROBE00001/GIANTSBOOT000001/; s/Giants PS5 Probe/Skylanders Giants/' $D/sce_sys/param.json
printf 'int rex_boot(void);\nint main(void) { return rex_boot(); }\n' > $D/src/main.c
S=$PWD/$D/.deps/native/ps5-payload-sdk
export PS5_PAYLOAD_SDK=$S
rm -f build/obj-boot/*
# First: it writes the fonts and pictures in menu/generated that boot/ includes.
bash menu/build-menu.sh ps5
for f in boot/*.cpp $T/imgui/{imgui,imgui_draw,imgui_tables,imgui_widgets}.cpp; do
    sh ../probe/tooling/prospero-clang18 -std=c++23 -O2 -DNDEBUG -g0 -fexperimental-library -fexceptions -frtti -fno-char8_t \
        -D_GNU_SOURCE -DFMT_HEADER_ONLY -DSPDLOG_FMT_EXTERNAL -DREX_HAS_VULKAN=1 -DREXGLUE_BUILD_CONFIG=\"Release\" -DREX_HAS_FIDELITYFX_SDK=1 -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS -DSKYLANDERS_PS5 -Imenu/include -Imenu/generated \
        -I"$game" -I"$game/src" -I"$game/generated/default" -I"$game/thirdparty/skylanders-portal/src" -I$R/include -Ibuild/include -I$R -I$T/fmt/include -I$T/spdlog/include \
        -I$T/simde -I$T/tomlplusplus/include -I$T/imgui -I$T/stb -I$T/renderdoc -I$T/vulkan-headers/include -I$T/vulkan-memory-allocator/include -I$T/spirv-headers/include \
        -c "$f" -o build/obj-boot/$(basename "${f%.cpp}").o
done
rm -f $D/lib/*.a
cp build/libmenu-ps5.a $D/lib/
"$S/bin/llvm-ar" rcs $D/lib/libboot.a build/obj-boot/*.o
cp build/{libgiants-code,librexgpu-ps5,librexruntime-ps5,librexcore-ps5,libgiants-app,libxma-ps5}.a $D/lib/
cp "$S/target/lib/libc++.a" $D/lib/libcxx.a
cp "$S/target/lib/libc++abi.a" $D/lib/libcxxabi.a
cp "$S/target/lib/libc++experimental.a" $D/lib/libcxxexperimental.a
L=.deps/native/ps5-payload-sdk/target/lib
# The USB library's import stub, picked up with the SDK's own by the link.
sh ../probe/tooling/prospero-clang18 -std=c11 -O2 -fPIC -c stubs/libSceUsbd_stub.c -o build/libSceUsbd_stub.o
"$S/bin/prospero-lld" --shared -soname libSceUsbd.sprx -o $D/$L/libSceUsbd.so build/libSceUsbd_stub.o
mkdir -p $D/build/obj && cp "$S/target/lib/libpthread.a" $D/build/obj/
mkdir -p $D/tooling/psbc
cp test/radv-link.sh $D/tools/
cp "${PS5_RADV:-../gfx/PS5_Vulkan/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a}" $D/lib/libradv.a
cp test/ps5-pie-unwind.ld $D/tooling/psbc/
python3 - <<'PY'
p='game-title/tools/build.sh'; s=open(p).read()
# The runtime is linked whole: the kernel's exports and the settings register
# themselves from objects nothing else refers to.
hook = '''source "$root/tools/radv-link.sh"
radv_link_recipe "$root" "$sdk_root" "$root/lib/libradv.a"
linker_script=("${radv_linker_script[@]}")
# PS5_Vulkan: weak entry points the driver does not have stay null, not imports.
driver_link_flags=("${radv_link_flags[@]}" --no-dynamic-linker -z nodynamic-undefined-weak --error-limit=0)
link_inputs=(--whole-archive "$root/lib/libboot.a" "$root/lib/libgiants-code.a" "$root/lib/libgiants-app.a" "$root/lib/libmenu-ps5.a"
    "$root/lib/librexruntime-ps5.a" "$root/lib/librexcore-ps5.a"
    "$root/lib/librexgpu-ps5.a" "$root/lib/libradv.a" --no-whole-archive
    "${link_inputs[@]}")
'''
mark='"$sdk_root/bin/prospero-lld" "${linker_script[@]}"'
assert mark in s
open(p,'w').write(s.replace(mark, hook+mark, 1))
PY
APP_DEFINITIONS="AGC_LINKED_CANARY=1" APP_STATIC_ARCHIVES="lib/libxma-ps5.a lib/libcxx.a lib/libcxxabi.a lib/libcxxexperimental.a $L/libunwind.a $L/libps5platform.a .deps/native/libclang_rt.builtins-x86_64.a" \
    bash $D/tools/build.sh Folder
if readelf -W -l $D/build/llvm-pie.elf | grep -q 'LOAD .* RWE '; then
    echo "bad layout: writable code segment" >&2; exit 1
fi
echo "layout OK"
mkdir -p $D/dist/PPSA99162/game $D/dist/PPSA99162/user
echo "Copy your disc's files (default.xex and everything next to it) here." > $D/dist/PPSA99162/game/LEGGIMI.txt
# The folder on the console is named SGPS00002; the title keeps its ID, which
# the build tool wants in the PPSA form.
rm -rf $D/dist/SGPS00002 && cp -r $D/dist/PPSA99162 $D/dist/SGPS00002
