#!/bin/ksh
# Offline by default. Only --native-hmi queries the local CIC (read only).
# stdout only. 0 = observations, 1 = none, 2 = unavailable or over limit.
# Observations are log records, never proof of compatibility or persistence.
LC_ALL=C
export LC_ALL
set -f
exec 2>/dev/null

unavailable() {
    echo 'support=unavailable'
    exit 2
}

if [ "${1-}" = --native-hmi ]; then
    [ "$#" -eq 1 ] || unavailable
    tool=/mnt/EFS_RO/opt/bin/codingtool
    [ -x "$tool" ] || unavailable
    report='native_hmi'
    for field in REMOTE_HMI A4A TERMINAL_UI A4A_REMOTE_APPS CONNECTED_DRIVE SVS; do
        state=unknown
        # A successful "get" prints a set command. Never execute that text.
        if reply=$("$tool" get gHMI "f$field"); then
            reply=${reply% }
            prefix="codingtool set  gHMI f$field "
            case "$reply" in
                "${prefix}vAKTIV # 0x1") state=active ;;
                "${prefix}vNICHT_AKTIV # 0x0") state=inactive ;;
                "${prefix}vRESTRICTED # 0x2")
                    [ "$field" = REMOTE_HMI ] && state=restricted ;;
            esac
        fi
        report="$report $field=$state"
    done
    echo "$report coding=unknown"
    exit 0
fi

installer=0
if [ "${1-}" = --instmenu ]; then
    [ "$#" -eq 2 ] || unavailable
    installer=1
    shift
fi
[ "$#" -le 1 ] || unavailable
log=${1-DXMENU.TXT}
case "$log" in -*) log=./$log ;; esac
[ -f "$log" ] && [ -r "$log" ] && [ ! -L "$log" ] || unavailable
# CIC has ls -ln but no stat or wc. Bound even a single unterminated line.
unset BLOCK_SIZE BLOCKSIZE LS_BLOCK_SIZE
size=$(ls -ln "$log" | { read -r mode links uid gid bytes rest && echo "$bytes"; })
case "$size" in ''|*[!0-9]*|??????*) unavailable ;; esac
[ "$size" -le 65536 ] || unavailable

# Explicit offline input only. Never infer the connected car from an old log.
if [ "$installer" = 1 ]; then
    cr=$(printf '\r' || print '\r') || unavailable
    session=0 variant= lines=0
    while IFS= read -r line || [ -n "$line" ]; do
        lines=$((lines + 1))
        [ "$lines" -le 2048 ] || unavailable
        line=${line%"$cr"}
        case "$line" in
            '=== instmenu cpl') session=1; variant=; continue ;;
            '==='*) session=0; variant=; continue ;;
        esac
        [ "$session" = 1 ] || continue
        case "$line" in
            'build: HmiMain CIC_L6_1107_Release B1107-501-1121A Build 11'|\
            'build: HmiMain CIC_L6_1107_Release B1107-501-1121A Build 11 - Rev:58135(+LC)  2011/05/20 08:30:08')
                found=L6-11 ;;
            'build: HmiMain CIC_L5_1107_Release B1107-501-1121A Build 12'|\
            'build: HmiMain CIC_L5_1107_Release B1107-501-1121A Build 12 - Rev:58135(+LC)  2011/05/20 08:29:38')
                found=L5-12 ;;
            # Both variants share this ID. It neither selects nor cancels one.
            'build: HmiMain B1107-501-1121A') continue ;;
            'build: HmiMain '*) variant=unknown; continue ;;
            *) continue ;;
        esac
        if [ -z "$variant" ]; then variant=$found
        elif [ "$variant" != "$found" ]; then variant=unknown
        fi
    done < "$log"
    case "$variant" in
        L6-11|L5-12) echo "installer_build=B1107-501-1121A variant=$variant coding=unknown"; exit 0 ;;
        *) echo 'support=unknown'; exit 1 ;;
    esac
fi

reset_session() {
    cafd=unknown
    display=unknown
    elapsed=unknown
    check=unknown
    mirror=unknown
    controller=unknown
    writer=unknown
}

summarize() {
    reset_session
    previous=
    lines=0
    cr=$(printf '\r' || print '\r') || unavailable
    while IFS= read -r line; do
        lines=$((lines + 1))
        [ "$lines" -le 2048 ] || unavailable
        line=${line%"$cr"}
        stamp=${line%% *}
        seconds=${stamp%.*}
        case "$seconds" in ''|*[!0-9]*|?????????????*) continue ;; esac
        case "$line" in "$seconds".[0-9][0-9]' '*) ;; *) continue ;; esac
        msg=${line#* }
        # Compare as decimal strings to avoid overflow on 32-bit ksh.
        if [ "${#stamp}" -lt "${#previous}" ] ||
           { [ "${#stamp}" -eq "${#previous}" ] && [[ "$stamp" < "$previous" ]]; }; then
            reset_session
        fi
        previous=$stamp
        case "$msg" in
            '==='*dxmenu*'end '*) continue ;;
            '==='*) reset_session; continue ;;
            'verdict='*)
                cafd=unknown display=unknown elapsed=unknown check=unknown mirror=unknown
                case "$msg" in
                    'verdict=0 CAFD '[0-9][0-9][0-9]_[0-9][0-9][0-9]_[0-9][0-9][0-9]' NOT IN CATALOG - no action')
                        v=${msg#verdict=0 CAFD }
                        v=${v%% *}
                        mid=${v#*_}
                        [ "1${v%%_*}" -le 1255 ] && [ "1${mid%_*}" -le 1255 ] &&
                            [ "1${v##*_}" -le 1255 ] || continue
                        cafd=$v ;;
                    *) continue ;;
                esac ;;
            'refusal display='[01]' elapsed='*s)
                [ "$cafd" != unknown ] && [ "$display" = unknown ] || continue
                t=${msg##*elapsed=}
                t=${t%s}
                case "${t%.*}" in ''|*[!0-9]*|????*) continue ;; esac
                case "$t" in *.[0-9][0-9]) ;; *) continue ;; esac
                case "$msg" in
                    "refusal display=0 elapsed=${t}s") display=shown ;;
                    "refusal display=1 elapsed=${t}s") display=failed ;;
                    *) continue ;;
                esac
                elapsed=$t ;;
            caf_check=*)
                [ "$display" != unknown ] && [ "$check" = unknown ] || continue
                a=${msg%% *}
                b=${msg#* }
                case "$a" in caf_check=stable|caf_check=changed|caf_check=unavailable) ;; *) continue ;; esac
                case "$b" in hmi_mirror=match|hmi_mirror=different|hmi_mirror=absent|hmi_mirror=unavailable) ;; *) continue ;; esac
                check=${a#*=} mirror=${b#*=} ;;
            controller=matched|controller=no-profile|controller=unavailable|controller=searching)
                controller=${msg#*=} ;;
            'writer rc=-1'|'writer rc='[0-5]) writer=${msg#*=} ;;
            *) continue ;;
        esac
    done
    if [ "$cafd" = unknown ] && [ "$controller" = unknown ] && [ "$writer" = unknown ]; then
        echo 'support=unknown'
        return 1
    fi
    echo "unknown_cafd=$cafd display=$display elapsed_s=$elapsed caf_check=$check hmi_mirror=$mirror controller=$controller writer_rc=$writer"
}

summarize < "$log"
