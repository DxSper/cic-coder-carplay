#!/bin/sh
# Builds into ./out. Only a complete build refreshes the USB template.
#   QNX_ROOT  QNX 6.3.2 SDK folder (default C:/QNX632)
#   CIC_LIBS  folder with libgf.so.1 and the layer-manager client .so
#             (BMW files, copied from your own CIC; needed ONLY for dxmenu)
set -eu
: "${QNX_ROOT:=C:/QNX632}"
export QNX_HOST="$QNX_ROOT/host/win32/x86" QNX_TARGET="$QNX_ROOT/target/qnx6"
CC="$QNX_HOST/usr/bin/sh-unknown-nto-qnx6.3.0-gcc.exe"
H=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$H/out"
cd "$H/src"
F="-std=gnu99 -O2 -m4 -ml -D_QNX_SOURCE -Wall"

# read-only probe and the writer need no CIC libraries
"$CC" $F -o ../out/dxknob_probe dxknob_probe.c   || exit 1
"$CC" $F -o ../out/remotehmi_writer remotehmi_writer.c || exit 1

# the menu links two libraries from your own CIC
if [ -n "${CIC_LIBS:-}" ]; then
  "$CC" $F -o ../out/dxmenu dxmenu.c "$CIC_LIBS/libgf.so.1" "$CIC_LIBS/libproject_qnxapp_collect_srvlayermanager_client.so" || exit 1
  cp ../out/dxmenu ../key/dx/dxmenu
  cp ../out/remotehmi_writer ../key/CFW/remotehmi_writer
  cmp ../out/dxmenu ../key/dx/dxmenu
  cmp ../out/remotehmi_writer ../key/CFW/remotehmi_writer
  echo "USB template matches the complete SH4 build."
else
  echo "CIC_LIBS not set: skipped dxmenu (probe + writer built)"
fi
