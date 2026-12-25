#!/bin/sh
# Builds dxmenu and remotehmi_writer (SH4 / QNX 6.3.0) into ./out
#   QNX_ROOT  QNX 6.3.2 SDK folder            (default C:/QNX632)
#   CIC_LIBS  folder with libgf.so.1 and libproject_qnxapp_collect_srvlayermanager_client.so
#             (BMW files, copied from your own CIC; not provided here)
: "${QNX_ROOT:=C:/QNX632}"
: "${CIC_LIBS:?set CIC_LIBS to the folder with your CIC libraries}"
export QNX_HOST="$QNX_ROOT/host/win32/x86" QNX_TARGET="$QNX_ROOT/target/qnx6"
CC="$QNX_HOST/usr/bin/sh-unknown-nto-qnx6.3.0-gcc.exe"
H=$(cd "$(dirname "$0")/.." && pwd); O="$H/out"; mkdir -p "$O"; cd "$H/src" || exit 1
F="-std=gnu99 -O2 -m4 -ml -D_QNX_SOURCE -Wall"
"$CC" $F -o ../out/remotehmi_writer remotehmi_writer.c || exit 1
"$CC" $F -o ../out/dxmenu dxmenu.c "$CIC_LIBS/libgf.so.1" "$CIC_LIBS/libproject_qnxapp_collect_srvlayermanager_client.so" || exit 1
