#!/usr/bin/env bash
# Fetches rexglue-sdk at the revision GiantsRecomp pins and applies the PS5 patch.
set -euo pipefail
cd "$(dirname "$0")"
[[ -f rexglue-sdk/.ps5-ready ]] && exit 0
rm -rf rexglue-sdk  # a run that stopped half way
url=$(curl -fsSL https://raw.githubusercontent.com/tsapZ/GiantsRecomp/main/.gitmodules | grep -A2 rexglue | sed -n 's/.*url = //p')
git clone -q "$url" rexglue-sdk
git -C rexglue-sdk checkout -q 7679feb0e977eda88729910416d0beb856b05525
git -C rexglue-sdk submodule update --init --depth 1 thirdparty/{fmt,spdlog,simde,tomlplusplus,utfcpp,xxHash,cli11,disruptorplus,sdl3,imgui,libmspack,o1heap,vulkan-headers,vulkan-memory-allocator,spirv-headers,FFmpeg,glslang,spirv-tools}
git -C rexglue-sdk apply ../rexglue-ps5.patch
git -C rexglue-sdk/thirdparty/FFmpeg apply ../../../ffmpeg-ps5.patch
touch rexglue-sdk/.ps5-ready
