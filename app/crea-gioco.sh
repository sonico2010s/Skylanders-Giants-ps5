#!/usr/bin/env bash
# Dalla ISO alla cartella SGPS00002, accanto a questo programma.
# Uso: bash app/crea-gioco.sh [gioco.iso [cartella_di_uscita]] [--rifai]
# Su Windows non si lancia a mano: ci pensa "Crea gioco.bat" (dentro WSL).
# Il risultato contiene il gioco: tienilo per te.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

redo=0
args=()
for a in "$@"; do [[ $a == --rifai ]] && redo=1 || args+=("$a"); done
src=$(cd "$(dirname "$0")/.." && pwd)
out=${args[1]:-$src}
out=$(cd "$out" && pwd)
game=$out/SGPS00002

if (( ! redo )) && [[ -f $game/eboot.bin && -f $game/game/default.xex ]]; then
    echo "Il gioco e' gia' pronto in: $game"
    echo "Per ricompilarlo aggiungi --rifai."
    exit 0
fi

iso=${args[0]:-}
if [[ -z $iso ]]; then
    if command -v zenity >/dev/null && [[ -n ${DISPLAY:-}${WAYLAND_DISPLAY:-} ]]; then
        iso=$(zenity --file-selection --title="Scegli la ISO di Skylanders: Giants" \
              --file-filter="ISO | *.iso *.ISO") || exit 1
    else
        read -rp "Percorso della ISO del gioco: " iso
        iso=${iso%\"}; iso=${iso#\"}; iso=${iso%\'}; iso=${iso#\'}
    fi
fi
[[ -f $iso ]] || { echo "non trovo $iso" >&2; exit 2; }
iso=$(realpath "$iso")

SUDO=
(( EUID == 0 )) || SUDO=sudo
# La compilazione avviene nel disco di Linux: su quello di Windows e' lentissima.
work=${GIANTS_WORK:-$HOME/giants-build}
mkdir -p "$work"

if [[ -z ${GIANTS_SKIP_APT:-} ]]; then
    list=$(sed -n '/^PACKAGES="/,/"$/p' "$src/build-all.sh" | sed 's/^PACKAGES="//; s/"$//')
    missing=()
    for p in $list; do dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p"); done
    if (( ${#missing[@]} )); then
        echo "=== installo i programmi che servono (${#missing[@]} pacchetti)"
        $SUDO apt-get update
        $SUDO apt-get install -y "${missing[@]}"
    fi
fi

free=$(df -Pk "$work" | awk 'NR==2 {print int($4/1048576)}')
if (( free < 15 )) && [[ ! -d $work/port/build && -z ${GIANTS_SKIP_APT:-} ]]; then
    echo "poco spazio: servono circa 15 GB liberi, ce ne sono $free" >&2
    exit 2
fi

echo "=== estraggo il gioco dalla ISO"
python3 -I "$src/app/estrai_iso.py" "$iso" "$work/disco"

# Un compilatore ogni 2 GB di memoria, o si resta senza.
ram=$(awk '/^MemTotal/ {print int($2/1048576)}' /proc/meminfo)
jobs=$(( ram / 2 )); (( jobs < 1 )) && jobs=1
(( jobs > $(nproc) )) && jobs=$(nproc)
export JOBS=${JOBS:-$jobs} CMAKE_BUILD_PARALLEL_LEVEL=${JOBS:-$jobs}

echo "=== compilo il gioco ($JOBS processi; ci vuole da mezz'ora in su)"
for f in build-all.sh port probe trophies LICENSE; do cp -r "$src/$f" "$work/"; done
bash "$work/build-all.sh" "$work/disco/default.xex"

echo "=== copio la cartella del gioco in $out"
built=$work/port/game-title/dist/SGPS00002
[[ -f $built/eboot.bin ]] || { echo "la compilazione non ha prodotto eboot.bin" >&2; exit 1; }
mkdir -p "$game"
# game/ e UserData/ di una volta precedente restano.
cp -r "$built/." "$game/"
rm -f "$game/game/LEGGIMI.txt"
cp -r "$work/disco/." "$game/game/"

echo
echo "FATTO. La cartella del gioco e' qui: $game"
echo "Copiala sulla PS5 in /data/homebrew/SGPS00002."
