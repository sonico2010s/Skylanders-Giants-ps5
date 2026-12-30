#!/usr/bin/env bash
# Compila tutto, dal tuo default.xex alla cartella SGPS00002.
# Uso: bash build-all.sh /percorso/default.xex   (o la cartella del disco estratto)
# Si puo' rilanciare: cio' che e' gia' fatto non si rifa'. Registro: build-all.log
# Il risultato contiene codice del gioco: tienilo per te.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

GIANTS_COMMIT=aaad7656522b72b0df0ae5599742ce3a022b2086
VULKAN_COMMIT=7f492b4c6f67a4e8c8c67a4272cfeef22abea9cc
MESA_COMMIT=1ba9874f478657ccf6da72ce55f0260164cc0bd0
XEX_SHA256=12d1e29e4f07fbc559bc1a4988dd6bf346c3d16e30cbf862e2683e862f9fc09e
PACKAGES="git curl wget unzip ca-certificates make rsync bison flex pkg-config cmake ninja-build
 binutils build-essential python3 python3-venv clang-18 clang lld-18 lld llvm-18 libclang-rt-18-dev
 clang-20 lld-20 llvm-20-dev libclang-20-dev libclang-cpp20-dev libclc-20-dev
 libllvmspirvlib-20-dev spirv-tools glslang-tools libx11-xcb-dev libwayland-dev libusb-1.0-0-dev
 libcurl4-openssl-dev libssl-dev libarchive-dev libgl1-mesa-dev libudev-dev zlib1g-dev
 fonts-dejavu-core"

[[ $# == 1 ]] || { echo "uso: bash build-all.sh /percorso/default.xex" >&2; exit 2; }
if [[ -d $1 ]]; then input=$(cd "$1" && pwd)/default.xex; else input=$(realpath "$1"); fi
[[ -f $input ]] || { echo "non trovo $input" >&2; exit 2; }
root=$(cd "$(dirname "$0")" && pwd)
cd "$root"

step() { echo; echo "=== $(date +%H:%M) $*"; }
exec > >(tee -a build-all.log) 2>&1

step "controllo dei pacchetti"
missing=()
for p in $PACKAGES; do dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p"); done
if (( ${#missing[@]} )); then
    echo "mancano dei pacchetti (provato su Ubuntu 24.04). Installali con:"
    echo "  sudo apt-get update && sudo apt-get install -y ${missing[*]}"
    exit 2
fi
got=$(sha256sum "$input" | cut -d' ' -f1)
[[ $got == "$XEX_SHA256" ]] || {
    echo "questo default.xex non e' la versione con cui il port e' stato provato" >&2
    echo "  atteso $XEX_SHA256"; echo "  trovato $got"; exit 2; }

step "strumenti Python (meson, ninja, mako)"
[[ -x .venv/bin/meson ]] || {
    python3 -m venv .venv
    .venv/bin/pip install -q meson ninja mako pyyaml packaging pillow
}
export PATH="$root/.venv/bin:$PATH"

# clone <cartella> <url> <commit>: scarica solo quel commit.
clone() {
    [[ -d $1/.git ]] || git init -q "$1"
    git -C "$1" cat-file -e "$3^{commit}" 2>/dev/null ||
        git -C "$1" fetch -q --depth 1 "$2" "$3"
    [[ $(git -C "$1" rev-parse -q --verify HEAD || true) == "$3" ]] || git -C "$1" checkout -q "$3"
}

step "sorgenti"
clone game https://github.com/tsapZ/GiantsRecomp "$GIANTS_COMMIT"
git -C game submodule update --init --recursive
[[ -d PS5_PayloadSDK ]] || git clone -q https://github.com/mihawk-99/PS5_PayloadSDK
clone PS5_Vulkan https://github.com/mihawk-99/PS5_Vulkan "$VULKAN_COMMIT"
clone PS5_Mesa https://github.com/mihawk-99/PS5_Mesa "$MESA_COMMIT"

# zlib dalla release ufficiale su GitHub (gli script la controllano con SHA-256).
for d in probe/.deps/native/zlib PS5_Vulkan/.deps/native/zlib; do
    [[ -s $d/zlib-1.3.2.tar.gz ]] || {
        mkdir -p $d
        curl -fsSL https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz -o $d/zlib-1.3.2.tar.gz.part
        mv $d/zlib-1.3.2.tar.gz.part $d/zlib-1.3.2.tar.gz
    }
done

step "traduzione del default.xex in C++"
mkdir -p game/rom
cmp -s "$input" game/rom/default.xex || { rm -f game/rom/default.xex; cp "$input" game/rom/default.xex; }
# La patch PS5 cambia anche il modello del codice tradotto (indirizzi della
# memoria fisica): va messa PRIMA di tradurre, o il gioco compila ma non funziona.
rexglue=game/thirdparty/rexglue-sdk
template=resources/templates/codegen/pch_h.inja
git -C $rexglue apply -R --check --include=$template "$root/port/rexglue-ps5.patch" 2>/dev/null ||
    git -C $rexglue apply --include=$template "$root/port/rexglue-ps5.patch"
pch=game/generated/default/giantsrecomp_pch.h
if [[ ! -f game/generated/default/sources.cmake ]] || ! grep -q REX_PLATFORM_PS5 $pch; then
    rm -rf game/generated/default port/build/obj-game port/build/obj-app port/build/obj-menu-ps5
    ( cd game
      cmake --preset linux-amd64-release -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20
      cmake --build --preset linux-amd64-release --target giantsrecomp_codegen )
fi
grep -q REX_PLATFORM_PS5 $pch || { echo "il codice tradotto non ha la modifica PS5" >&2; exit 1; }

step "modifica PS5 a skylanders-portal"
portal=game/thirdparty/skylanders-portal
git -C $portal apply -R --check "$root/port/skylanders-portal-ps5.patch" 2>/dev/null ||
    git -C $portal apply "$root/port/skylanders-portal-ps5.patch"

step "driver Vulkan (RADV)"
bash PS5_Vulkan/tools/setup-native-dependencies.sh >/dev/null
bash PS5_Vulkan/tools/build-radv.sh release

step "SDK e programma di prova"
bash probe/build-probe.sh

step "rexglue per PS5"
cd port
bash setup-rexglue.sh
bash build-core.sh
bash build-runtime.sh
bash build-xma.sh
bash build-gpu.sh
step "codice del gioco (la parte piu' lunga)"
bash build-game.sh ../game
bash build-app.sh ../game
step "collegamento finale"
PS5_RADV="$root/PS5_Vulkan/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a" bash build-title.sh ../game

step "fatto"
echo "La cartella del gioco: $root/port/game-title/dist/SGPS00002"
echo "Copia in game/ i file estratti dal tuo disco, poi mettila sulla PS5 in /data/homebrew/."
