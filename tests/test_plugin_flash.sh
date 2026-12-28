#!/usr/bin/env bash
# Exercise the actual install function against ephemeral files, never a mount.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
USB=$work/usb
PLUG=$work/plugins
V=verify
mkdir -p "$USB/CPL" "$PLUG/CPL" "$work/hdd" "$work/ram"
for ext in so xml manifest; do
    echo "new $ext" > "$USB/CPL/CPPlugin.$ext"
done
source <(sed -e '/^cpl_install ||/,$d' \
    -e 's|/mnt/hbdebug|$work/hdd|g' -e 's|/tmp/cpl_plugin|$work/ram/cpl_plugin|g' \
    -e 's|/mnt/hbuser|$work/alt|g' key/CPL/install.sh)
verify() { [[ $1 == verify ]] && cmp -s "$2" "$3"; }
prog() { :; }
flush() { :; }
mount() { :; }
cpl_logs() { touch "$work/collected"; }
cpl_dsp() { :; }
cpl_icons() { :; }
cpl_switches() { :; }
inst() { :; }
df() {
    local free=64000
    case "$fault:$2" in
        empty:*) return 0 ;;
        invalid:*) echo "No such file or directory"; return 0 ;;
        disk:"$work/hdd") free=12 ;;
        backup:"$USB") free=2048 ;;
        flash:"$PLUG") free=1 ;;
    esac
    echo "/dev/test 64000 $((64000-free)) $free 1% /mnt/test"
}
mkdir -p "$work/hdd/cpl/logs"
truncate -s 3145728 "$work/hdd/cpl/logs/old.log"
for fault in empty invalid disk backup flash; do
    if (set +u; cpl_install) > "$work/log" 2>&1 || [[ -e "$work/collected" ]]; then
        echo "FAIL: $fault reached installation"
        exit 1
    fi
    grep '^CPL_SPACE_' "$work/log"
done
cp() {
    if [[ $fault == copy && $2 == "$PLUG/CPL/"*"CPPlugin.$ext"* ]]; then return 1; fi
    command cp "$@"
}
chmod() {
    if [[ $fault == mode && $2 == "$PLUG/CPL/"*"CPPlugin.$ext"* ]]; then return 1; fi
    command chmod "$@"
}
for fault in copy mode none; do
    for ext in so xml manifest; do
        for item in so xml manifest; do
            echo "old $item" > "$PLUG/CPL/CPPlugin.$item"
        done
        echo keep > "$PLUG/CPL/.CPPlugin.personal.new"
        rc=0
        (set +u; cpl_install) > "$work/log" 2>&1 || rc=$?
        if [[ $fault == none ]]; then
            [[ $rc == 0 ]]
            expected=new
        else
            [[ $rc != 0 ]] || { cat "$work/log"; exit 1; }
            expected=old
        fi
        for item in so xml manifest; do
            file=$PLUG/CPL/CPPlugin.$item
            if [[ ! -f $file || $(cat "$file") != "$expected $item" ]]; then
                cat "$work/log"
                echo "FAIL: $fault $ext left $item missing or inconsistent"
                exit 1
            fi
            [[ ! -e "$PLUG/CPL/.CPPlugin.$item.new" ]]
        done
        [[ -f "$PLUG/CPL/.CPPlugin.personal.new" ]]
        echo "PASS: $fault $ext"
        if [[ $fault == none ]]; then break; fi
    done
done
