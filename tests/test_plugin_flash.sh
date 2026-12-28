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
mount() {
    echo "$1" >> "$work/mounts"
    case "$fault:$1" in
        rw:-uw|ro:-ur|rw:-u|ro:-u) return 1 ;;
    esac
}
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
    if [[ $fault == copy && $2 == "$PLUG/CPL/.CPPlugin.txn.$ext.new" ]]; then return 1; fi
    command cp "$@"
}
chmod() {
    if [[ $fault == mode && $2 == "$PLUG/CPL/.CPPlugin.txn.$ext.new" ]]; then return 1; fi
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

target=$PLUG/CPL
txn=$target/.CPPlugin.txn
command chmod 644 "$target/CPPlugin.so" "$target/CPPlugin.xml" "$target/CPPlugin.manifest"
echo independent > "$target/CPPlugin.extra"
echo personal > "$target/.CPPlugin.txn.personal.old"
mv() {
    count=$((count+1))
    if [[ $fault == rename && $count == "$at" ]]; then return 1; fi
    command mv "$@" || return 1
    if [[ $fault == interrupt && $count == "$at" ]]; then exit 77; fi
}
run_install() {
    fault=$1
    at=${2:-0}
    count=0
    rc=0
    : > "$work/mounts"
    (set +u; cpl_install) > "$work/log" 2>&1 || rc=$?
    case "$fault" in
        interrupt) [[ $rc == 77 ]] ;;
        none) [[ $rc == 0 ]] ;;
        *) [[ $rc == 1 ]] ;;
    esac || { cat "$work/log"; echo "FAIL: $fault $at returned $rc"; exit 1; }
    case "$fault" in
        interrupt|rw|ro) ;;
        conflict) [[ ! -s $work/mounts ]] ;;
        *) [[ $(tail -1 "$work/mounts") == -ur ]] ;;
    esac
}
check_original() {
    for item in so xml manifest; do
        file=$target/CPPlugin.$item
        case "$layout:$item" in
            mixed:xml|empty:*) [[ ! -e $file ]] ;;
            mixed:so) cmp "$file" "$USB/CPL/CPPlugin.so" ;;
            *) [[ $(cat "$file") == "old $item" ]] ;;
        esac
        [[ ! -e $txn.$item.new && ! -e $txn.$item.old && ! -e $txn.$item.absent ]]
    done
    [[ ! -e $txn.active && ! -e $txn.pending ]]
    [[ $(cat "$target/CPPlugin.extra") == independent ]]
    [[ $(cat "$target/.CPPlugin.personal.new") == keep ]]
    [[ $(cat "$txn.personal.old") == personal ]]
}
for layout in full mixed empty; do
    for item in so xml manifest; do echo "old $item" > "$target/CPPlugin.$item"; done
    case $layout in
        full) steps=6 ;;
        mixed)
            steps=3
            rm "$target/CPPlugin.xml"
            command cp "$USB/CPL/CPPlugin.so" "$target/CPPlugin.so" ;;
        empty)
            steps=3
            rm "$target/CPPlugin.so" "$target/CPPlugin.xml" "$target/CPPlugin.manifest" ;;
    esac
    for ((step=1; step<=steps; step++)); do
        run_install rename "$step"
        check_original
        run_install interrupt "$step"
        [[ -f $txn.pending ]]
        run_install recover
        grep -q '^CPL_PLUGIN_ROLLED_BACK' "$work/log"
        check_original
        echo "PASS: $layout failure before and interruption after rename $step"
    done
    if [[ $layout == full ]]; then
        run_install interrupt 1
        rm -f "$work/collected"
        run_install disk
        grep -q '^CPL_PLUGIN_ROLLED_BACK' "$work/log"
        [[ ! -e "$work/collected" ]]
        check_original
        echo "PASS: recovery before disk preflight and log collection"
        echo independent > "$txn.xml.old"
        run_install conflict
        [[ $(cat "$txn.xml.old") == independent ]]
        rm "$txn.xml.old"
        check_original
        for step in 1 2 3; do
            run_install interrupt 6
            run_install interrupt "$step"
            run_install recover
            check_original
        done
        run_install interrupt 6
        run_install rename 2
        grep -q '^CPL_PLUGIN_ROLLBACK_FAILED' "$work/log"
        [[ -f $txn.pending && -f $txn.xml.old ]]
        run_install recover
        check_original
    fi
done
run_install rw
check_original
run_install ro
grep -q '^CPL_REMOUNT_RO_FAILED' "$work/log"
for item in so xml manifest; do cmp "$target/CPPlugin.$item" "$USB/CPL/CPPlugin.$item"; done
echo "PASS: interrupted rollback and remount failures"
