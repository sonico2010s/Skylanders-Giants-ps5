#!/usr/bin/env bash
# Uso: bash build.sh /percorso/ps5-payload-sdk [sha256-del-tuo-default.xex]
set -euo pipefail
cd "$(dirname "$0")"
sdk=${1:?percorso di ps5-payload-sdk}
"$sdk/bin/prospero-clang" -O2 -Wall ${2:+-DXEX_SHA256=\"$2\"} installer.c -o giants-installer.elf
echo giants-installer.elf
