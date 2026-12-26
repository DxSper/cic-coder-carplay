#!/bin/sh
# Simulateur natif du menu. Usage : sh run_menu.sh [dxmenu.c [essais]]   exit 0 = aucune violation
set -e
D=$(cd "$(dirname "$0")" && pwd); W=${1:-$D/../../../src/dxmenu.c}; S=${SRC:-$(dirname "$W")}; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
sed -E 's/writer_rc=run_writer\(revert\)/writer_rc=s_wr(revert)/; s/^static void ctext\(int w,int y,const char\*s,int sc,gf_color_t c\)\{/&s_text(s);/; s/^static void text\(int x,int y,const char\*s,int sc,gf_color_t c\)\{/&s_ext(x,s,sc);return;/; s/if\(!yes\) st=S_MENU;$/if(yes \&\& (int)st>3) s_inst(e.t,(int)st==4); &/; s/else st=S_WRITING; }/else { s_go(e.t); st=S_WRITING; } }/; s/revert=[01]; st=S_WRITING;/s_go(e.t); &/; s/^#define GF_ERR_OK 0/&\nstatic void s_go(double); static void s_inst(double,int);/' "$W" > "$T/menu_gen.c"
for k in 'writer_rc=s_wr(' '{s_text(s);' 'else { s_go(e.t)' 's_go(e.t); revert='; do grep -qF "$k" "$T/menu_gen.c" || { echo "source non reconnu : $k"; exit 9; }; done
grep -q R_INSTALL "$W" && I=-DHAS_INSTALL || I=
grep -q "ev_put(int turn,int push,double" "$W" && I="$I -DEV_SAMPLED"
"${GCC:-gcc}" $I -std=gnu99 -O2 -w -I"$T" -I"$D/stubm" -I"$S" "$D/sim_menu.c" -o "$T/m.exe"
shift $(($# > 0)); "$T/m.exe" "$@"
