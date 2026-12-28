#!/usr/bin/env bash
# Offline integration fixture, NOT a bootable stick. No writer, identity or autorun.
set -euo pipefail
[[ $# == 2 ]] || { echo "Usage: bash tools/stage_hud.sh HUD.zip NEW_DIR" >&2; exit 2; }
root=$(cd "$(dirname "$0")/.." && pwd)
expected=b4f9d77aeaeaefaca0c3996bedb1b86a150a1dd4409d0355e00d50af126afec9
archive=$1
dest=$2
[[ -f "$archive" && ! -e "$dest" && ! -L "$dest" ]] || exit 2
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cp -- "$archive" "$tmp/input.zip"
hash=$(sha256sum < "$tmp/input.zip")
[[ ${hash%% *} == "$expected" ]] || { echo 'Unreviewed HUD archive' >&2; exit 1; }
stage=$tmp/stage
mkdir -p "$stage"/{HUD,dx,CFW,carplay}
python -I -B -m zipfile -e "$tmp/input.zip" "$tmp/package"
cp -R "$tmp/package"/{CPL,CPLSET,ICONS} "$stage/"
mv "$stage"/CPLSET/{arrows.on,hudview.on} "$stage/HUD/"
cp "$root/key/CPL/install.sh" "$root/key/CPL/cplsplash" "$stage/CPL/"
cp "$root/key/carplay/install.sh" "$stage/carplay/"
cp "$root/src/copie_scr.src.sh" "$stage/bench-launch.sh"
# Empty sentinels allow root discovery but cannot run on a CIC.
touch "$stage/dx/dxmenu" "$stage/CFW/remotehmi_writer"
[[ ! -e "$stage/CPLSET/logs.on" && ! -e "$stage/MFI" ]]
CIC_BENCH_HUD=1 bash "$stage/bench-launch.sh"
grep -Fx 'HUD bench: detected=1' "$stage/CODINGMENU.TXT"
mkdir -- "$dest"
cp -R "$stage/." "$dest/"
echo "Offline fixture only: $dest"
