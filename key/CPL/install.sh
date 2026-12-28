# CPPlugin (CarPlay) installer, sourced by the stick's copie_scr.sh. It shares that script's shell: $USB, $PLUG,
# $V (dspload, for byte compares and the DSP image), inst (copy if different, verify, atomic rename), flush and
# CHANGED (1 when anything was installed; copie_scr.sh then reboots once), prog (a line for the progress screen). An error stops the rest of this part
# (CPL_INSTALL_STOPPED).
#
#   HDD   /mnt/hbdebug/cpl         : auxsrc, libcicplay.so, mfi/certificate.p7b + identity.pk8 (from the stick's MFI/)
#   HDD   /mnt/hbdebug/cpl/icons   : OEM exit icon PNGs + optional label.txt (from the stick's ICONS/, if present)
#   HDD   /mnt/hbdebug/cpl         : cicaalive, dspload, h264blob.bin and dvd_dm642_cpl.bin (cpl_dsp below)
#   flash Plugins/CPL              : CPPlugin.so .xml .manifest
#   alt   /mnt/hbuser/*/ro/Plugins/CPL (if present): CPPlugin.xml .manifest
#   logs  /mnt/hbdebug/cpl/logs/*  -> stick CPLOGS/<n>/ (then deleted from the CIC), with sloginfo and a
#         copy of /mnt/hbdebug/core (cpl_logs below)
#   HDD   /mnt/hbdebug/cpl/<switch> : the files of $USB/CPLSET/ named in CPL_SWITCHES (below), as the stick says:
#         one that is not on the stick is removed. Files not in the list (logs.on, vlead_ms.txt, ...) are never touched.
#         One-shot ones (CPL_ONCE: aecrec.on, clusterdraw.on) are renamed <name>.used on the stick once installed.
# The AirPlay/lockdown state in /mnt/hbdebug/cpl/state is never touched.

# Switch files the stick sets. logs.on, name.txt, drive.txt and buttons.txt are only ever set from the stick, never
# removed (drive.txt: 0 LHD, 1 RHD; buttons.txt: button remappings; without one on the stick the car keeps what it has).
CPL_SET_ONLY="logs.on name.txt drive.txt buttons.txt offdelay.txt"
# aecrec.all: every call recorded (both voices) while the stick carries it; put on a stick by hand, never by the build.
# popups.on: the CIC's popups over a full-screen CarPlay (README, "CIC messages over CarPlay").
CPL_SWITCHES="dra300.push dra300_ms.txt dra300_packs.txt dbglvl.txt delack.on ackevery.txt txsync.on txbatch.on dspflags.txt early.on dump.on procs.on nosvs.on aecrec.all popups.on"
[ -f "$USB/CPLSET/switches.list" ] && CPL_SWITCHES="$CPL_SWITCHES $(cat "$USB/CPLSET/switches.list")"
# What the Settings and Cluster pages change is the owner's: a stick sets it only in a car that has none of it yet (no
# maxfps.txt: every stick brings one and the page never removes it, so it goes in last). A stick with
# CPLSET/settings-from-stick.on sets it all anew. (Car test 33: each start with the stick in undid the choices.)
CPL_OWNER="logs.on drive.txt autostart.off mirror.on dra300_ms.txt arrows-street.on arrows-bar.off lanes.on calls-list.on calls-mark.txt media_gain_db.txt bmw-nav.on song-list.on bmw-bt.keep maxfps.txt tel-answer.txt"
# One-shot switches: installed from the stick, then renamed <name>.used on it so re-inserting the stick to collect
# logs neither re-arms it nor removes an unused switch; a stick with neither removes the CIC's copy. aecrec.on records
# the next call (both voices). clusterdraw.on draws one test arrow in the instrument cluster (CLUSTER_NOTES.md).
CPL_ONCE="aecrec.on clusterdraw.on"

# The stick can be pulled out at any moment. From then on none of its files is there, which must not read as "not on the
# stick": nothing is removed from the car unless this still holds after the file was not found.
cpl_here() {
    [ -f "$USB/CPL/install.sh" ]
}

# One of the owner's, with the owner's choices in the car.
cpl_kept() {
    [ "$KEEP" = 1 ] || return 1
    case " $CPL_OWNER " in *" $1 "*) return 0 ;; esac
    return 1
}

# Keep interrupted transactions intact on the HDD. Move the entire directory
# so even partial backups and unrelated entries survive. Never reuse a slot.
cpl_prepare_pair() {
    [ -n "$CDIR" ] && [ -d "$CDIR" ] && [ ! -L "$CDIR" ] || return 1
    PAIR="$CDIR/.hud-previous"
    [ ! -L "$PAIR" ] || return 1
    if [ -e "$PAIR" ]; then
        [ -d "$PAIR" ] || return 1
        PAIR_SLOT=1
        while [ "$PAIR_SLOT" -le 30 ]; do
            PAIR_SAVE="$PAIR.preserved.$PAIR_SLOT"
            if [ ! -e "$PAIR_SAVE" ] && [ ! -L "$PAIR_SAVE" ]; then
                mv "$PAIR" "$PAIR_SAVE" || return 1
                [ -d "$PAIR_SAVE" ] && [ ! -L "$PAIR_SAVE" ] &&
                    [ ! -e "$PAIR" ] && [ ! -L "$PAIR" ] || return 1
                echo "HUD_BACKUP_PRESERVED $PAIR_SAVE"
                break
            fi
            PAIR_SLOT=$((PAIR_SLOT + 1))
        done
        [ "$PAIR_SLOT" -le 30 ] || return 1
    fi
    mkdir "$PAIR"
}

cpl_mode_pair() {
    case "${CIC_CPL_MODE:-default}" in
        default) return 0 ;;
        hud) [ -s "$USB/HUD/arrows.on" ] && [ -s "$USB/HUD/hudview.on" ] || return 1 ;;
        standard) ;;
        *) return 1 ;;
    esac
    cpl_here || return 1
    cpl_prepare_pair || { echo "HUD_BACKUP_UNAVAILABLE"; return 1; }
    for N in arrows.on hudview.on; do
        if [ -f "$CDIR/$N" ]; then
            cp "$CDIR/$N" "$PAIR/$N" && "$V" verify "$CDIR/$N" "$PAIR/$N" || return 1
        fi
    done
    PAIR_OK=1
    for N in arrows.on hudview.on; do
        if [ "$CIC_CPL_MODE" = hud ]; then
            inst "$USB/HUD/$N" "$CDIR/$N" 644 || PAIR_OK=0
        elif [ -f "$CDIR/$N" ]; then
            cpl_here && rm -f "$CDIR/$N" || PAIR_OK=0
            CHANGED=1
        fi
        [ "$PAIR_OK" = 1 ] || break
    done
    if [ "$PAIR_OK" != 1 ]; then
        echo "HUD_SWITCH_FAILED"
        for N in arrows.on hudview.on; do
            if [ -f "$PAIR/$N" ]; then
                cp "$PAIR/$N" "$CDIR/$N" && "$V" verify "$PAIR/$N" "$CDIR/$N" || return 1
            else
                rm -f "$CDIR/$N" || return 1
            fi
        done
        echo "HUD_SETTINGS_RESTORED"
    fi
    # CIC has no rmdir. Only remove the directory this call created, after
    # both writes or the verified restoration. Never clear a stale backup.
    [ -n "$CDIR" ] && [ "$PAIR" = "$CDIR/.hud-previous" ] || return 1
    rm -rf "$PAIR" && [ ! -d "$PAIR" ] || return 1
    [ "$PAIR_OK" = 1 ]
}

cpl_switches() {
    cpl_mode_pair || return 1
    KEEP=0
    [ -f "$CDIR/maxfps.txt" ] && [ ! -f "$USB/CPLSET/settings-from-stick.on" ] && KEEP=1
    [ "$KEEP" = 1 ] && echo "SETTINGS_KEPT (as chosen in the car)"
    for N in $CPL_SET_ONLY; do
        cpl_kept "$N" && continue
        [ -f "$USB/CPLSET/$N" ] || continue
        inst "$USB/CPLSET/$N" "$CDIR/$N" 644 || {
            echo "SWITCH_FAILED $N"
            return 1
        }
        echo "SWITCH_SET $N"
    done
    for N in $CPL_ONCE; do
        U="$USB/CPLSET/${N%.*}.used"
        if [ -f "$USB/CPLSET/$N" ]; then
            if inst "$USB/CPLSET/$N" "$CDIR/$N" 644; then
                mv -f "$USB/CPLSET/$N" "$U" && echo "SWITCH_SET_ONCE $N (now ${U##*/} on the stick)"
            else
                echo "SWITCH_FAILED $N"
            fi
        elif [ -f "$U" ]; then
            # This stick armed it: the run after the reboot, or plugged again for the logs. Neither arms it again
            # nor takes back one not used yet.
            echo "SWITCH_ONCE_USED $N"
        elif [ -f "$CDIR/$N" ] && cpl_here; then
            rm -f "$CDIR/$N" && echo "SWITCH_REMOVED $N (not on stick)"
        fi
    done
    # Windows editors leave a CR after each option. Strip only that byte,
    # before matching the menu-owned pair or the owner's saved settings.
    CPL_CR=$(printf '\r' 2>/dev/null || print -n '\r') || return 1
    for N in $CPL_SWITCHES; do
        N=${N%"$CPL_CR"}
        [ -n "$N" ] || continue
        case "${CIC_CPL_MODE:-default}:$N" in
            hud:arrows.on|hud:hudview.on|standard:arrows.on|standard:hudview.on) continue ;;
        esac
        case "$N" in */* | .* | -*)
            echo "SWITCH_REFUSED $N"
            continue
            ;;
        esac
        case " $CPL_ONCE " in *" $N "*) continue ;; esac
        cpl_kept "$N" && continue
        [ "$N" = maxfps.txt ] && continue
        if [ -f "$USB/CPLSET/$N" ]; then
            inst "$USB/CPLSET/$N" "$CDIR/$N" 644 || {
                echo "SWITCH_FAILED $N"
                return 1
            }
            echo "SWITCH_SET $N"
        elif [ -f "$CDIR/$N" ] && cpl_here; then
            rm -f "$CDIR/$N" && echo "SWITCH_REMOVED $N (not on stick)"
        fi
    done
    if [ "$KEEP" = 0 ] && [ -f "$USB/CPLSET/maxfps.txt" ]; then
        inst "$USB/CPLSET/maxfps.txt" "$CDIR/maxfps.txt" 644 || return 1
        echo "SWITCH_SET maxfps.txt"
    fi
    return 0
}

# CarPlay's DSP pieces, in $CDIR. The blob first: dspload patch puts $CDIR/h264blob.bin into the image, so a
# changed blob gives a new image (and the one reboot). The stick decides: CPL/h264blob*.bin checked, then
# installed; not on the stick (or bad) -> the CIC's copy is removed. One blob per DSP image: 2363004 (C1A)
# is linked elsewhere and is a file of its own (h264blob.bin is for 2356132-20100420, C13), as are 2362340 (CIC
# 1023C's DSP 4.01), 2362232 (CIC 1023B's DSP 3.92) and 2026684 (CIC 0947B's DSP of Sep 4 2009). A blob dspload refuses
# for this image (rc 6) is removed and the image built without it (no CarPlay picture).
# The image is always rebuilt from the car's own copy and installed only if different.
cpl_dsp() {
    inst "$CPAY/cicaalive" "$CDIR/cicaalive" 755 || return 1
    inst "$CPAY/dspload" "$CDIR/dspload" 755 || return 1
    BLOB="$CDIR/h264blob.bin"
    SB="$CPAY/h264blob.bin"
    "$V" image 2363004 && SB="$CPAY/h264blob_2363004.bin"
    "$V" image 2362340 && SB="$CPAY/h264blob_2362340.bin"
    "$V" image 2362232 && SB="$CPAY/h264blob_2362232.bin"
    "$V" image 2026684 && SB="$CPAY/h264blob_2026684.bin"
    echo "DSP_BLOB_FILE $SB"
    if [ -f "$SB" ]; then
        if "$V" blob "$SB"; then
            inst "$SB" "$BLOB" 644 || { cpl_here && rm -f "$BLOB"; }
        elif cpl_here; then
            echo "DSP_BLOB_BAD_ON_STICK (not installed)"
            rm -f "$BLOB"
        fi
    elif [ -f "$BLOB" ] && cpl_here; then
        rm -f "$BLOB" && echo "DSP_BLOB_REMOVED (not on the stick)"
    fi
    "$V" patch /tmp/cpl_dsp.bin
    RC=$?
    if [ "$RC" = 6 ]; then
        echo "DSP_BLOB_REJECTED (see the lines above): removed, image built without it"
        rm -f "$BLOB"
        "$V" patch /tmp/cpl_dsp.bin
        RC=$?
    fi
    [ "$RC" = 0 ] || {
        echo "DSP_PATCH_FAILED_UNKNOWN_DSP_IMAGE rc=$RC"
        rm -f /tmp/cpl_dsp.bin
        return 1
    }
    inst /tmp/cpl_dsp.bin "$CDIR/dvd_dm642_cpl.bin" 644 || {
        rm -f /tmp/cpl_dsp.bin
        return 1
    }
    rm -f /tmp/cpl_dsp.bin
}

# OEM exit icons (optional, from the stick's ICONS/: *.png + optional label.txt).
# Without ICONS/ on the stick the CIC's installed icons are left untouched; when ICONS/ is
# present on the stick its PNGs replace the CIC's copy (stale PNGs removed) and label.txt
# is installed if present (or removed if absent).
cpl_icons() {
    IDIR="$USB/ICONS"
    [ -d "$IDIR" ] || return 0
    for F in "$CDIR/icons"/*.png "$CDIR/icons"/*.PNG; do
        [ -f "$F" ] || continue
        N=${F##*/}
        if [ ! -f "$IDIR/$N" ] && cpl_here; then
            rm -f "$F" && echo "ICON_REMOVED $N"
        fi
    done
    for F in "$IDIR"/*.png "$IDIR"/*.PNG; do
        [ -f "$F" ] || continue
        N=${F##*/}
        case "$N" in .* | */*) continue ;; esac
        inst "$F" "$CDIR/icons/$N" 644 && echo "ICON_SET $N" || echo "ICON_FAILED $N"
    done
    if [ -f "$IDIR/label.txt" ]; then
        inst "$IDIR/label.txt" "$CDIR/icons/label.txt" 644 && echo "ICON_LABEL_SET" || echo "ICON_LABEL_FAILED"
    elif [ -f "$CDIR/icons/label.txt" ] && cpl_here; then
        rm -f "$CDIR/icons/label.txt" && echo "ICON_LABEL_REMOVED"
    fi
}

# Upper bounds in KiB. No credit for deleting the old files: an atomic
# replacement needs both copies until the final rename.
cpl_add_files() {
    for SPACE_FILE in "$@"; do
        [ -f "$SPACE_FILE" ] || continue
        SPACE_ROW=$(ls -ln "$SPACE_FILE" 2>/dev/null) || return 1
        set -- $SPACE_ROW
        case "${5:-}" in ''|*[!0-9]*|??????????*) return 1 ;; esac
        SPACE_NEED=$((SPACE_NEED + ($5 + 1023) / 1024 + SPACE_PAD))
        [ "$SPACE_NEED" -gt 0 ] || return 1
    done
}

cpl_check_volume() {
    SPACE_ROW=$(df -k "$2" 2>/dev/null) || { echo "CPL_SPACE_UNKNOWN $1"; return 1; }
    if [ "$1" = FLASH ] && [ -z "$SPACE_ROW" ]; then
        echo "CPL_SPACE_FLASH_UNMEASURED need_kib=$SPACE_NEED staging_required"
        return 0
    fi
    set -- "$1" $SPACE_ROW
    # QNX df can return success with an empty result or an error string.
    case "${5:-}" in ''|*[!0-9]*|??????????*) echo "CPL_SPACE_UNKNOWN $1"; return 1 ;; esac
    case "${6:-}" in [0-9]%|[0-9][0-9]%|100%) ;; *) echo "CPL_SPACE_UNKNOWN $1"; return 1 ;; esac
    [ "$#" = 7 ] || { echo "CPL_SPACE_UNKNOWN $1"; return 1; }
    echo "CPL_SPACE_CHECK $1 need_kib=$SPACE_NEED free_kib=$5"
    if [ "$5" -lt "$SPACE_NEED" ]; then
        echo "CPL_SPACE_LOW $1"
        return 1
    fi
}

cpl_space() {
    # 3 MiB for the generated DSP image, 1 MiB for directories and margin.
    # Count every shipped DSP variant, even though only one is selected.
    SPACE_NEED=4096
    SPACE_PAD=4
    cpl_add_files "$CPAY"/* "$CPAY"/fw/* "$USB"/ICONS/* "$USB"/MFI/* \
        "$USB"/CPLSET/* "$USB"/HUD/* "$CDIR/arrows.on" "$CDIR/hudview.on" ||
        { echo "CPL_SPACE_UNKNOWN HDD_FILES"; return 1; }
    cpl_check_volume HDD "${CDIR%/*}" || return 1
    # Existing logs and crash reports are copied out before the install.
    # Reserve room for reports and FAT cluster rounding as well.
    SPACE_NEED=1024
    SPACE_PAD=64
    cpl_add_files "$CDIR"/logs/* /mnt/hbdebug/core/* ||
        { echo "CPL_SPACE_UNKNOWN USB_FILES"; return 1; }
    cpl_check_volume USB "$USB" || return 1
    SPACE_NEED=4
    SPACE_PAD=1
    for SPACE_EXT in so xml manifest; do
        "$V" verify "$CTARGET/CPPlugin.$SPACE_EXT" "$CPAY/CPPlugin.$SPACE_EXT" && continue
        cpl_add_files "$CPAY/CPPlugin.$SPACE_EXT" ||
            { echo "CPL_SPACE_UNKNOWN FLASH_FILES"; return 1; }
    done
    # The read-only ImageFS guest exposes no df row. Never call that a
    # measured pass; staging all changed files still gates replacement.
    if [ "$SPACE_NEED" -gt 4 ]; then
        cpl_check_volume FLASH "$PLUG" || return 1
    fi
    return 0
}

cpl_install() {
    CPAY="$USB/CPL"
    CDIR=/mnt/hbdebug/cpl
    CTARGET="$PLUG/CPL"
    CTMP=/tmp/cpl_plugin
    CTXN="$CTARGET/.CPPlugin.txn"
    # A previous installation already has everything it needs on flash.
    # Do not require room for another installation or repeat HDD changes.
    if [ -e "$CTXN.active" ] || [ -L "$CTXN.active" ]; then
        prog "4 RECOVERING MENU PLUGIN"
        cpl_flash
        return 1
    fi
    [ -d "$CPAY" ] || {
        echo "CPL_NO_PAYLOAD"
        return 0
    }

    prog "4 CHECKING FREE SPACE"
    cpl_space || return 1
    prog "5 SAVING LOGS"
    cpl_logs

    # One level at a time: the CIC's mkdir -p walks up to /mnt, which fails there.
    for D in "$CDIR" "$CDIR/mfi" "$CDIR/icons" "$CDIR/fw"; do
        [ -d "$D" ] || mkdir "$D" || {
            echo "CPL_NO_HDD_DIR $D"
            return 1
        }
    done
    prog "25 PREPARING THE VIDEO DECODER"
    cpl_dsp || return 1
    prog "55 INSTALLING CARPLAY"
    inst "$CPAY/libcicplay.so" "$CDIR/libcicplay.so" 644 || return 1
    inst "$CPAY/auxsrc" "$CDIR/auxsrc" 755 || return 1
    # The MFi identity, from the stick's MFI/: certificate.p7b and identity.pk8 (the key, PKCS#8 DER).
    MFI="$USB/MFI"
    if [ -f "$MFI/certificate.p7b" ] && [ -f "$MFI/identity.pk8" ]; then
        inst "$MFI/certificate.p7b" "$CDIR/mfi/certificate.p7b" 600 || return 1
        inst "$MFI/identity.pk8" "$CDIR/mfi/identity.pk8" 600 || return 1
    elif [ ! -f "$CDIR/mfi/identity.pk8" ]; then
        echo "WARNING no MFI/ on the stick and none installed: CarPlay will not connect"
    fi

    if [ -d "$CPAY/fw" ]; then
        for F in "$CPAY"/fw/*.bin; do
            [ -f "$F" ] || continue
            inst "$F" "$CDIR/fw/${F##*/}" 644 || return 1
        done
    fi
    prog "70 ICONS AND SETTINGS"
    cpl_icons
    cpl_switches || return 1
    # Optional own Wi-Fi password (upstream #84): CPLSET/wifi_psk.txt on the stick goes to the state folder, where the
    # plugin reads it (8 characters at least, else it makes one). Without it the plugin's own password is kept.
    if [ -f "$USB/CPLSET/wifi_psk.txt" ]; then
        [ -d "$CDIR/state" ] || mkdir "$CDIR/state" || {
            echo "CPL_NO_HDD_DIR $CDIR/state"
            return 1
        }
        inst "$USB/CPLSET/wifi_psk.txt" "$CDIR/state/wifi_psk.txt" 600 || return 1
        echo "WIFI_PSK_SET (user-provided)"
    fi
    prog "80 INSTALLING THE MENU PLUGIN"
    # The plugin by way of /tmp (RAM): the old one is only touched when the new one is complete in the car. Plain files:
    # the CIC's /tmp has no directories ("mkdir: Function not implemented").
    for S in so xml manifest; do
        cp "$CPAY/CPPlugin.$S" "$CTMP.$S" && "$V" verify "$CTMP.$S" "$CPAY/CPPlugin.$S" || {
            echo "CPL_PLUGIN_NOT_READ CPPlugin.$S (stick pulled out?): the installed plugin stays"
            rm -f "$CTMP.so" "$CTMP.xml" "$CTMP.manifest"
            return 1
        }
    done
    cpl_flash || return 1
    cpl_alt_plugins
}

cpl_flash() {
    # Until pending is removed, every saved original belongs to rollback.
    # Never adopt unrelated files as backups or write through symlinks.
    for P in "$CTXN.active" "$CTXN.pending" \
        "$CTXN.so.new" "$CTXN.so.old" "$CTXN.so.absent" \
        "$CTXN.xml.new" "$CTXN.xml.old" "$CTXN.xml.absent" \
        "$CTXN.manifest.new" "$CTXN.manifest.old" "$CTXN.manifest.absent"; do
        if [ -L "$P" ] || { [ -e "$P" ] && { [ ! -f "$P" ] || [ ! -f "$CTXN.active" ]; }; }; then
            echo "CPL_PLUGIN_TRANSACTION_CONFLICT $P"
            rm -f "$CTMP.so" "$CTMP.xml" "$CTMP.manifest"
            return 1
        fi
    done
    CCHG=0
    if [ -f "$CTXN.active" ]; then
        CCHG=1
    else
        for S in so xml manifest; do "$V" verify "$CTARGET/CPPlugin.$S" "$CTMP.$S" || CCHG=1; done
    fi
    if [ "$CCHG" = 1 ]; then
        flush
        mount -uw /mnt/EFS_RO || mount -u -w /dev/fs0p3 /mnt/EFS_RO || {
            echo CPL_REMOUNT_RW_FAIL_NO_CHANGE
            rm -f "$CTMP.so" "$CTMP.xml" "$CTMP.manifest"
            return 1
        }
        COK=1
        # One level at a time: the CIC's mkdir -p walks up to /mnt, which fails there (wdijahah's 2026.12.19).
        [ -d "${CTARGET%/*}" ] || mkdir "${CTARGET%/*}" || COK=0
        [ "$COK" = 1 ] && { [ -d "$CTARGET" ] || mkdir "$CTARGET" || COK=0; }
        # A retry finishes recovery first and stops for inspection. Never
        # reuse old backups for another update, even with the same payload.
        if [ -f "$CTXN.active" ]; then
            echo CPL_PLUGIN_RECOVERY
            COK=0
        elif [ "$COK" = 1 ]; then
            echo 1 > "$CTXN.active" && flush || COK=0
        fi
        CSTAGED=
        for S in so xml manifest; do
            [ "$COK" = 1 ] || break
            "$V" verify "$CTARGET/CPPlugin.$S" "$CTMP.$S" && continue
            STAGE="$CTXN.$S.new"
            CSTAGED="$S $CSTAGED"
            [ ! -L "$CTARGET/CPPlugin.$S" ] || { COK=0; break; }
            if [ ! -f "$CTARGET/CPPlugin.$S" ]; then
                [ ! -e "$CTARGET/CPPlugin.$S" ] && echo 1 > "$CTXN.$S.absent" ||
                    { COK=0; break; }
            fi
            cp "$CTMP.$S" "$STAGE" && chmod 555 "$STAGE" &&
                "$V" verify "$STAGE" "$CTMP.$S" || COK=0
        done
        if [ "$COK" = 1 ]; then
            flush && echo 1 > "$CTXN.pending" && flush || COK=0
        fi
        if [ "$COK" = 1 ]; then
            # Reverse staging order puts the executable last.
            for S in $CSTAGED; do
                LIVE="$CTARGET/CPPlugin.$S"
                { [ -f "$CTXN.$S.absent" ] || { mv -f "$LIVE" "$CTXN.$S.old" && flush; }; } &&
                    mv -f "$CTXN.$S.new" "$LIVE" &&
                    "$V" verify "$LIVE" "$CTMP.$S" || {
                        echo "CPL_PLUGIN_COMMIT_FAILED CPPlugin.$S"
                        COK=0
                        break
                    }
            done
            if [ "$COK" = 1 ]; then
                flush && rm -f "$CTXN.pending" || COK=0
            fi
        elif [ -n "$CSTAGED" ]; then
            echo "CPL_PLUGIN_STAGE_FAILED (installed files unchanged)"
        fi
        # Restoring by rename consumes the backup. A second interruption
        # leaves already restored files untouched on the next recovery.
        if [ -f "$CTXN.active" ] && [ -f "$CTXN.pending" ]; then
            CRESTORED=1
            for S in manifest xml so; do
                LIVE="$CTARGET/CPPlugin.$S"
                if [ -f "$CTXN.$S.old" ]; then
                    mv -f "$CTXN.$S.old" "$LIVE" || CRESTORED=0
                elif [ -f "$CTXN.$S.absent" ]; then
                    rm -f "$LIVE" || CRESTORED=0
                fi
            done
            if [ "$CRESTORED" = 1 ] && flush && rm -f "$CTXN.pending"; then
                echo CPL_PLUGIN_ROLLED_BACK
            else
                echo CPL_PLUGIN_ROLLBACK_FAILED
                COK=0
            fi
        fi
        # Persist the decision before discarding any recovery evidence.
        if [ -f "$CTXN.active" ] && [ ! -f "$CTXN.pending" ]; then
            CCLEAN=1
            if flush; then
                for S in so xml manifest; do
                    rm -f "$CTXN.$S.new" "$CTXN.$S.old" "$CTXN.$S.absent" || CCLEAN=0
                done
            else
                CCLEAN=0
            fi
            [ "$CCLEAN" = 1 ] && flush && rm -f "$CTXN.active" || COK=0
        fi
        flush
        mount -ur /mnt/EFS_RO || mount -u -r /dev/fs0p3 /mnt/EFS_RO || {
            echo "CPL_REMOUNT_RO_FAILED"
            COK=0
        }
        flush
        if [ "$COK" != 1 ]; then
            echo "CPL_PLUGIN_WRITE_FAILED"
            rm -f "$CTMP.so" "$CTMP.xml" "$CTMP.manifest"
            ls -l "$CTARGET"
            return 1
        fi
        echo CPL_PLUGIN_INSTALLED
        CHANGED=1
    else
        echo CPL_PLUGIN_SAME
    fi
    rm -f "$CTMP.so" "$CTMP.xml" "$CTMP.manifest"
    return 0
}

cpl_alt_plugins() {
    for ALT in /mnt/hbuser/*/ro/Plugins; do
        [ -d "$ALT" ] || continue
        [ -d "$ALT/CPL" ] || mkdir "$ALT/CPL" || {
            echo "CPL_ALT_DIR_FAIL $ALT"
            continue
        }
        for S in xml manifest; do inst "$CPAY/CPPlugin.$S" "$ALT/CPL/CPPlugin.$S" 644; done
    done
    ls -l "$CTARGET" "$CDIR"
    return 0
}

# Logs of the CarPlay that ran since the last install, each collection in its own folder CPLOGS/<n>/, the first
# free of 1..30. In it: the system log first (it keeps only the last minutes), a copy of BMW's crash dumps
# and reset logs (/mnt/hbdebug/core, left on the car), then the CarPlay logs, moved (deleted from the car).
# No arithmetic (the CIC has no expr): n from a fixed list.
cpl_logs() {
    [ -d "$USB/CPLOGS" ] || mkdir "$USB/CPLOGS" || {
        echo "CPL_LOGS_NO_DIR CPLOGS (logs left on the car)"
        return 0
    }
    L=
    for N in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30; do
        [ -d "$USB/CPLOGS/$N" ] && continue
        L="$USB/CPLOGS/$N"
        break
    done
    if [ -z "$L" ] || ! mkdir "$L"; then
        echo "CPL_LOGS_NO_DIR (CPLOGS holds 30 folders: copy it off the stick and delete it; logs left on the car)"
        return 0
    fi
    echo "LOGS -> CPLOGS/${L##*/}"
    sloginfo >"$L/slog.txt" 2>&1 && echo "LOG_SLOG" || echo "LOG_SLOG_FAILED"
    if [ -d /mnt/hbdebug/core ] && mkdir "$L/core"; then
        ls -l /mnt/hbdebug/core >"$L/core/ls.txt" 2>&1
        for F in /mnt/hbdebug/core/*; do
            [ -f "$F" ] || continue
            cp "$F" "$L/core/" && echo "LOG_CORE_COPIED ${F##*/}" || echo "LOG_CORE_COPY_FAILED ${F##*/}"
        done
    fi
    for F in "$CDIR"/logs/*; do
        [ -f "$F" ] || continue
        B=${F##*/}
        cp "$F" "$L/$B" && rm -f "$F" && echo "LOG_COPIED cpl/$B" || echo "LOG_COPY_FAILED cpl/$B"
    done
    flush
}

# What the head unit has room for (free flash and HDD, RAM, CPU, running
# processes, network and USB drivers): read-only commands, output to the
# stick's CICINFO.TXT only. A command missing on this CIC just logs an error.
cpl_info() {
    I="$USB/CICINFO.TXT"
    {
        echo "== uname"
        uname -a
        echo "== df"
        df -k
        echo "== pidin info"
        pidin info
        echo "== pidin mem (HmiMain)"
        pidin -p HmiMain mem
        echo "== pidin"
        pidin -f nab
        echo "== ifconfig"
        ifconfig -a
        echo "== /proc/boot"
        ls -l /proc/boot
        for D in /lib/dll /usr/lib/dll /mnt/EFS_RO/lib/dll /mnt/EFS_RO/usr/lib/dll; do
            [ -d "$D" ] && {
                echo "== $D"
                ls -l "$D"
            }
        done
        echo "== plugins"
        ls -lR "$PLUG"
        echo "== hbdebug"
        ls -l /mnt/hbdebug /mnt/hbdebug/aap /mnt/hbdebug/cpl
    } >"$I" 2>&1
    echo "CICINFO_WRITTEN"
}

# Only with CPLSET/mapinfo.on, once per stick, and not before a restart: a list of the map's files (names and sizes), one
# of them copied for the time it takes, and BMW's folder of cluster arrow shapes. It only reads from the car.
cpl_mapinfo() {
    [ -f "$USB/CPLSET/mapinfo.on" ] || return 0
    [ "$CHANGED" = 1 ] && { echo "MAPINFO_LATER (after the restart)"; return 0; }
    O="$USB/CPLMAP"
    [ -f "$O/done.txt" ] && { echo "MAPINFO_SAME (done before)"; return 0; }
    [ -d "$O" ] || mkdir "$O" || return 0
    prog "93 READING THE MAP LIST - LEAVE THE STICK IN"
    for D in /mnt/EFS_RO/mapstyles /mnt/hbdata/ext/mapstyles; do
        [ -d "$D" ] || { echo "MAPSTYLES_NONE $D"; continue; }
        case "$D" in /mnt/EFS*) T="$O/styles-flash" ;; *) T="$O/styles-disk" ;; esac
        ls -lR "$D" >"$T.txt" 2>&1
        cp -R "$D" "$T" && echo "MAPSTYLES_COPIED $D" || echo "MAPSTYLES_COPY_FAILED $D"
    done
    ls -lR /mnt/hbnavi >"$O/map-list.txt" 2>&1
    echo "MAP_LIST_WRITTEN"
    prog "96 SPEED TEST - LEAVE THE STICK IN"
    # a file of 20 to 49 MB (8 digits, the first 2 to 4): long enough to time, small enough for a slow stick
    D= F=
    while read -r A B C C2 SZ REST; do
        case "$A" in
        /*:) D=${A%:} ;;
        -*) case "$SZ" in [2-4][0-9][0-9][0-9][0-9][0-9][0-9][0-9]) F="$D/${REST##* }"; [ -f "$F" ] && break; F= ;; esac ;;
        esac
    done <"$O/map-list.txt"
    if [ -n "$F" ]; then
        flush
        { echo "file $F"; echo "bytes $SZ"; echo "start $SECONDS"; } >"$O/speed.txt"   # no date: the CIC has none
        if cp "$F" "$O/speed.bin" && flush; then echo "end $SECONDS" >>"$O/speed.txt"; else echo "copy failed" >>"$O/speed.txt"; fi
        rm -f "$O/speed.bin"
        echo "MAP_SPEED_TESTED"
    else
        echo "MAP_SPEED_NO_FILE"
    fi
    cpl_here && echo done >"$O/done.txt"
    flush
}

cpl_install || {
    echo "CPL_INSTALL_STOPPED (what was installed before the error stays; CarPlay may not work)"
    CPL_FAILED=1
}
prog "92 WRITING THE REPORT"
cpl_info
cpl_mapinfo
flush
