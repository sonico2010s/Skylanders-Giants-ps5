#!/usr/bin/env bash
# Compiles the PC's portal and settings menus (skylanders-portal and the game's
# own pages) into a static library.
# Usage: menu/build-menu.sh ps5|host   (from port/; GiantsRecomp in ../game)
set -uo pipefail
cd "$(dirname "$0")/.."
port=$PWD; game=$port/../game; P=$game/thirdparty/skylanders-portal; R=$port/rexglue-sdk; T=$R/thirdparty
target=${1:?ps5 or host}
python3 -I menu/gen-assets.py "$P" menu/generated
out=build/obj-menu-$target; mkdir -p $out
INC="-Imenu/include -Imenu/generated -I$game -I$game/src -I$game/generated/default -I$P/src -I$R/include -I$R -I$R/src
 -I$T/fmt/include -I$T/spdlog/include -I$T/simde -I$T/tomlplusplus/include -I$T/imgui -I$T/renderdoc -I$T/sdl3/include
 -I$T/vulkan-headers/include -I$T/vulkan-memory-allocator/include -I$T/spirv-headers/include -I$T/stb -I$T/aes_128
 -I$T/libmspack/cabextract -I$T/FFmpeg -I../probe/.deps/native/zlib/root/usr/include -I$T/disruptorplus/include -I$T/utfcpp/source -I$T/xxHash"
DEF="-DSKYLANDERS_PS5 -DSKYLANDERS_GAME_TITLE=\"Skylanders:Giants\" -D_GNU_SOURCE -DFMT_HEADER_ONLY -DSPDLOG_FMT_EXTERNAL
 -DREX_HAS_VULKAN=1 -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS"
if [[ $target == ps5 ]]; then
    export PS5_PAYLOAD_SDK=${PS5_PAYLOAD_SDK:-$port/../probe/.deps/native/ps5-payload-sdk}
    CXX="sh $port/../probe/tooling/prospero-clang18"; CC=$CXX; AR=$PS5_PAYLOAD_SDK/bin/llvm-ar
    OPT="-O2 -DNDEBUG -g0"; INC="$INC -Ibuild/include -Ibuild/ffmpeg-overlay"
else
    CXX="clang++-20 -march=x86-64-v3"; CC="clang-20"; AR=ar; OPT="-O1 -g"
    host=$port/../host; INC="-Ideps/zlib -I$host/stub -I$host/b/include -Ibuild/ffmpeg-overlay $INC"
    DEF="$DEF -DREX_HEADLESS_DISPLAY"
fi
export CXX CC OPT INC DEF out
export CXXFLAGS="-std=c++23 -fexperimental-library -fexceptions -frtti -ferror-limit=4"
srcs="$(ls $P/src/portal/*.cpp $P/src/portal/{software,hybrid}/*.cpp $P/src/portal/usb/usb_portal.cpp $P/src/alchemy/*.cpp)
$(for s in portal_rex one_copy_guard portal_overlay_dialog portal_menu portal_menu_input network_pad network_figures menu_draw portal_look element_shape stone_portal achievements_ui discord_presence input_pictures player_menu settings_file settings_menu settings_schema button_prompts sharper_pictures title_music title_icon png_file pc_facts problem_note problem_report movie_skip file_watch soul_gems run_files run_rules no_healing mods remapper_check sdl_audio_sink speaker_overlay extra_player_hud player_places dev_overlay; do echo $P/src/portal_rex/$s.cpp; done)
$(ls $P/src/dev/*.cpp $game/src/game/*.cpp $game/src/{settings_pages,localization}.cpp)
$(for s in imgui_drawer imgui_dialog keybinds windowed_app_context image_decode overlay/achievement_icon_cache; do echo $R/src/ui/$s.cpp; done)
$port/menu/stubs.cpp
$(printf "%s\n" $T/libmspack/cabextract/md5.c)
$([[ $target == host ]] && for s in adler32 crc32 deflate inflate inftrees inffast trees zutil compress uncompr; do echo $port/deps/zlib/$s.c; done)"
: > build/menu-errors.log
echo "$srcs" | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c '
    src=$1
    # One name per source: portal/ and portal_rex/ share some.
    o=$out/$(basename "$(dirname "$src")")-$(basename "${src%.*}").o
    [[ -f $o && $o -nt $src ]] && exit 0
    if [[ $src == *.c ]]; then cmd="$CC -x c -std=c11 $OPT $INC -D_GNU_SOURCE -c"; else cmd="$CXX $CXXFLAGS $OPT $DEF $INC -c"; fi
    if $cmd "$src" -o "$o" 2>"$o.log"; then rm "$o.log"
    else rm -f "$o"; { echo "=== $src"; grep -m4 -A2 "error:" "$o.log"; } >>build/menu-errors.log; fi' _ {}
total=$(echo "$srcs" | grep -c .); n=$(ls $out/*.o | wc -l)
echo "compiled $n of $total"
[[ $n == "$total" ]] || exit 1
rm -f build/libmenu-$target.a
$AR rcs build/libmenu-$target.a $out/*.o && echo build/libmenu-$target.a
