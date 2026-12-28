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
    "$tool" key/dx/support.sh "${@:3}" "$log" > "$work/out" 2> "$work/err" || status=$?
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
header='=== instmenu cpl'
l6='build: HmiMain CIC_L6_1107_Release B1107-501-1121A Build 11 - Rev:58135(+LC)  2011/05/20 08:30:08'
l5='build: HmiMain CIC_L5_1107_Release B1107-501-1121A Build 12 - Rev:58135(+LC)  2011/05/20 08:29:38'
profile="build: CarPlay's HmiMain profile B1107-501-1121A"
printf '%s\r\n' "$header" "$l6" "$profile" PRIVATE > "$log"
run 0 'installer_build=B1107-501-1121A variant=L6-11 coding=unknown' --instmenu
run 1 support=unknown
printf '%s\n' "$header" "$l5" >> "$log"
run 0 'installer_build=B1107-501-1121A variant=L5-12 coding=unknown' --instmenu
printf '%s\n' "$l6" >> "$log"
run 1 support=unknown --instmenu
for sample in "$profile" "$l6 PRIVATE" "${l6/Build 11/Build 12}" ""; do
    printf '%s\n' "$header" "$l6" "$header" "$sample" >> "$log"
    run 1 support=unknown --instmenu
done
printf '%s\n' "$l6" 'build: HmiMain B1107-501-1123S' >> "$log"
run 1 support=unknown --instmenu
short='build: HmiMain B1107-501-1121A'
printf '%s\n' "$header" "$short" > "$log"
run 1 support=unknown --instmenu
printf '%s\n' "$l5" >> "$log"
run 0 'installer_build=B1107-501-1121A variant=L5-12 coding=unknown' --instmenu
printf '%s\n' "$header" "$l6" "$short" >> "$log"
run 0 'installer_build=B1107-501-1121A variant=L6-11 coding=unknown' --instmenu
printf '%s\n' "$l5" "$short" >> "$log"
run 1 support=unknown --instmenu
# Redirect only the fixed executable path in a temporary copy. Check that
# the native tool never receives anything except the six named reads.
sed 's|^    tool=/mnt/EFS_RO/opt/bin/codingtool$|    tool=./codingtool|' key/dx/support.sh > "$work/probe.sh"
(
    cd "$work"
    cat > codingtool <<'EOF'
#!/bin/sh
echo "$*" >> calls
case "$3" in
    fREMOTE_HMI) echo "codingtool set  gHMI $3 vRESTRICTED # 0x2 " ;;
    fA4A) echo "codingtool set  gHMI $3 vAKTIV # 0x1" ;;
    fTERMINAL_UI) echo "codingtool set  gHMI $3 vNICHT_AKTIV # 0x0 " ;;
    fA4A_REMOTE_APPS) echo "codingtool set  gHMI $3 vAKTIV # 0x1"; exit 2 ;;
    fCONNECTED_DRIVE) echo "codingtool set  gHMI fSVS vAKTIV # 0x1" ;;
    fSVS) echo "codingtool set  gHMI $3 vAKTIV # 0x1 PRIVATE" ;;
esac
EOF
    chmod +x codingtool
    "$tool" probe.sh --native-hmi > result
    echo 'native_hmi REMOTE_HMI=restricted A4A=active TERMINAL_UI=inactive A4A_REMOTE_APPS=unknown CONNECTED_DRIVE=unknown SVS=unknown coding=unknown' > expected
    tr -d '\r' < result | diff -u expected -
    printf 'get gHMI f%s\n' REMOTE_HMI A4A TERMINAL_UI A4A_REMOTE_APPS CONNECTED_DRIVE SVS | diff -u - calls
)
echo "support tests passed ($tool)"
