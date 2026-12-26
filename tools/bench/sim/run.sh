#!/bin/sh
# Simulateur natif du writer. Usage : sh run.sh [remotehmi_writer.c [pannes enchainees]]   exit 0 = aucune violation
set -e
D=$(cd "$(dirname "$0")" && pwd); W=${1:-$D/../../../src/remotehmi_writer.c}
S=${SRC:-$(dirname "$W")}; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
# un process neuf remet les variables locales static a zero : automatiques + initialisation a zero
sed -E 's/^( +)static (unsigned char|struct|int|long|char) /\1\2 /' "$W" > "$T/writer_gen.c"
sed 's/^static void ncd_sign_132(const/static void ncd_sign_real(const/' "$S/ncd_sign.h" > "$T/ncd_sign.h"
"${GCC:-gcc}" -std=gnu99 -O2 -w -ftrivial-auto-var-init=zero -I"$T" -I"$D/stub" -I"$S" "$D/sim_writer.c" -o "$T/sim.exe"
shift $(($# > 0)); "$T/sim.exe" "$@"
