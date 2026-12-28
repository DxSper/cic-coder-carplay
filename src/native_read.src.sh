#!/bin/ksh
# Standalone CIC diagnostic. No menu, installation or coding path.
PATH=/bin:/usr/bin:/mnt/EFS_RO/opt/bin:/proc/boot
export PATH
for root in "${0%/*}" /fs/usb0 /fs/usb1 /mnt/usb0; do
    [ -s "$root/dx/native-read.sh" ] || continue
    out="$root/DXNATIVE.TXT"
    [ ! -L "$out" ] || exit 1
    echo 'reading=incomplete' > "$out" || exit 1
    if report=$(ksh "$root/dx/native-read.sh" --native-hmi); then
        echo "$report" > "$out" || exit 1
    else
        echo 'reading=unavailable' > "$out" || exit 1
    fi
    sync
    exit 0
done
exit 1
