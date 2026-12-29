#!/bin/sh
# Usage: make_cia.sh <dir with va11ds.elf and romfs/> <icon48.png> <banner.cgfx, or a still 256x128 .png> <banner.wav, 3 s at most>
# menu_art.py makes the icon and the solid logo from the game's data, menu_view.py checks and draws it, menu_tune.py cuts the tune.
# Needs bannertool and makerom on PATH. The result contains your game data: do not share it.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); cd "$1"
bannertool makesmdh -s "VA-11 Hall-A" -l "VA-11 Hall-A (personal fan port)" -p "fan build" -i "$2" -o cia.smdh
case "$3" in *.cgfx) KIND=-ci;; *) KIND=-i;; esac
bannertool makebanner $KIND "$3" -a "$4" -o cia.bnr
rm -f romfs/.staged
makerom -f cia -o va11ds.cia -rsf "$HERE/va11ds.rsf" -target t -exefslogo -elf va11ds.elf -icon cia.smdh -banner cia.bnr -DAPP_ENCRYPTED=false
