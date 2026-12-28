#!/usr/bin/env bash
# Only run the launcher's detection function. No guest or executable payload.
set -eu
cd "$(dirname "$0")/.."
USB=$(mktemp -d)
trap 'rm -rf -- "$USB"' EXIT
mkdir "$USB/HUD" "$USB/CPL"
source <(sed -n '/^hud_ready() {$/,/^}$/p' src/copie_scr.src.sh)
lib=$USB/CPL/libcicplay.so
expect_refused() {
    if hud_ready; then echo "Unexpected acceptance: $1" >&2; exit 1; fi
}
unset CIC_BENCH_HUD
truncate -s 2552364 "$lib"
printf '1\n' > "$USB/HUD/arrows.on"
printf '8 7 8 160\n' > "$USB/HUD/hudview.on"
hud_ready
truncate -s 2588188 "$lib"
expect_refused 'legacy settings on new runtime'
printf '0\n' > "$USB/HUD/hudview.on"
expect_refused 'unreleased runtime outside bench'
CIC_BENCH_HUD=1
hud_ready
printf '0\n' > "$USB/HUD/arrows.on"
expect_refused 'wrong arrows value'
printf '1\n' > "$USB/HUD/arrows.on"
truncate -s 2588187 "$lib"
expect_refused 'short library'
truncate -s 2588188 "$lib"
rm "$USB/HUD/hudview.on"
expect_refused 'missing HUD setting'
echo 'PASS: legacy layout, isolated HUD probe and incomplete packages'
