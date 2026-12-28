#!/usr/bin/env bash
# Run from Git Bash. SUPPORT_SHELL=ksh.exe also exercises the QNX host shell.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
log="$work/PRIVATE log"
tool=${SUPPORT_SHELL:-bash}
run() {
    local status=0
    "$tool" key/dx/support.sh "$log" > "$work/out" 2> "$work/err" || status=$?
    [[ $status == "$1" && ! -s "$work/err" ]] || {
        echo "Unexpected status or diagnostics at line ${BASH_LINENO[0]}" >&2
        exit 1
    }
    printf '%s\n' "$2" > "$work/expected"
    tr -d '\r' < "$work/out" | diff -u "$work/expected" -
}

refusal='56.48 verdict=0 CAFD 008_015_255 NOT IN CATALOG - no action'
screen='63.50 refusal display=0 elapsed=7.09s'
check='63.65 caf_check=stable hmi_mirror=match'
none='unknown_cafd=unknown display=unknown elapsed_s=unknown caf_check=unknown hmi_mirror=unknown'
run 2 support=unavailable
: > "$log"
run 1 support=unknown
printf '%s\r\n' "$refusal" '60.00 PRIVATE /fs/usb0 WBA12345678901234' "$screen" "$check" > "$log"
run 0 'unknown_cafd=008_015_255 display=shown elapsed_s=7.09 caf_check=stable hmi_mirror=match controller=unknown writer_rc=unknown'
printf '%s\n' '64.00 === 0xSper dxmenu v2 cid=300 timeout=180s ===' '65.00 controller=matched' '65.00 writer rc=5' >> "$log"
run 0 "$none controller=matched writer_rc=5"
printf '%s\n' "$refusal" "${screen/63.50/55.90}" "$check" > "$log"
run 1 support=unknown
printf '%s\n' "$refusal" "${screen/display=0/display=1}" "$check PRIVATE" > "$log"
run 0 'unknown_cafd=008_015_255 display=failed elapsed_s=7.09 caf_check=unknown hmi_mirror=unknown controller=unknown writer_rc=unknown'
printf '%s\n' "${refusal/255/256}" "$refusal /PRIVATE" "$screen" "$check" \
    '64.00 controller=matched PRIVATE' '65.00 writer rc=50' '66.00 writer rc=$(id)' \
    'PRIVATE.00 controller=matched' '67.00 writer rc=5 /fs/usb0' > "$log"
printf '68.00 controller=matched\033[31m\n69.00 PRIVATE\377\000\n70.00 writer rc=0' >> "$log"
run 1 support=unknown
printf '%s\n' "$refusal" '63.50 refusal display=0 elapsed=1.PRIVATE.00s' "$check" > "$log"
run 0 'unknown_cafd=008_015_255 display=unknown elapsed_s=unknown caf_check=unknown hmi_mirror=unknown controller=unknown writer_rc=unknown'
printf '1.00 writer rc=0\n%65536s' '' > "$log"
run 2 support=unavailable
printf '1.00 writer rc=0\n' > "$log"
printf 'x\n%.0s' {1..2048} >> "$log"
run 2 support=unavailable
echo "support tests passed ($tool)"
