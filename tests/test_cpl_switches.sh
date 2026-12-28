#!/usr/bin/env bash
# Host regression: run only the settings functions, never the installer.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
USB=$work/stick
CDIR=$work/car
mkdir -p "$USB/CPL" "$USB/CPLSET" "$USB/HUD" "$CDIR"
touch "$USB/CPL/install.sh"
printf 'arrows.on\r\nhudview.on\r\nmirror.on\r\n' > "$USB/CPLSET/switches.list"
printf '1\n' > "$USB/CPLSET/mirror.on"
for name in arrows.on hudview.on; do
    printf 'stick\n' > "$USB/CPLSET/$name"
    printf 'menu\n' > "$USB/HUD/$name"
done
inst() {
    [[ ${1##*/} != "${fail_copy:-}" ]] || return 1
    cp "$1" "$2"
}
verify() { [[ $1 == verify ]] && cmp "$2" "$3"; }
V=verify
definitions() {
    sed '/^cpl_dsp()/,$d' key/CPL/install.sh
}
source <(definitions)
for mode in default hud standard; do
    CIC_CPL_MODE=$mode
    if ! cpl_switches > "$work/log"; then
        cat "$work/log"
        exit 1
    fi
    cmp "$USB/CPLSET/mirror.on" "$CDIR/mirror.on"
    for name in arrows.on hudview.on; do
        case $mode in
            default) cmp "$USB/CPLSET/$name" "$CDIR/$name" ;;
            hud) cmp "$USB/HUD/$name" "$CDIR/$name" ;;
            standard) [[ ! -e "$CDIR/$name" ]] ;;
        esac
    done
done
printf 'mirror.on\n' > "$USB/CPLSET/switches.list"
source <(definitions)
touch "$USB/CPLSET/name.txt"
for fail_copy in mirror.on name.txt; do
    if cpl_switches > "$work/log"; then
        echo "A failed settings copy was reported as success" >&2
        exit 1
    fi
    grep -Fx "SWITCH_FAILED $fail_copy" "$work/log"
    if grep -Fx "SWITCH_SET $fail_copy" "$work/log"; then exit 1; fi
done
echo 'PASS: CRLF settings, menu precedence and failed copy'
