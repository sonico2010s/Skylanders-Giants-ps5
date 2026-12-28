#!/usr/bin/env bash
# Builds the Giants PS5 probe title into dist/PPSA99160. SPDX-License-Identifier: GPL-3.0-or-later
# Needs: clang, lld, python3, git, wget, zlib, and a clone of mihawk-99/PS5_PayloadSDK
# beside this folder (or PS5_PAYLOAD_SDK_FORK pointing at it).
set -euo pipefail
cd "$(dirname "$0")"
bash tools/setup-native-dependencies.sh >/dev/null
# Emulated TLS (__emutls_get_address) comes from Clang's builtins.
compiler=${PS5_CLANG:-$(command -v clang || command -v clang-18)}
cp "$("$compiler" --print-resource-dir)/lib/linux/libclang_rt.builtins-x86_64.a" .deps/native/
APP_STATIC_ARCHIVES=".deps/native/ps5-payload-sdk/target/lib/libps5platform.a .deps/native/libclang_rt.builtins-x86_64.a" \
    bash tools/build.sh Folder
