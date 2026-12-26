/* Simulateur natif de dxmenu.c : le VRAI source du menu, horloge virtuelle, gestes et blocages d'ecran tires au hasard.
 * Regle verifiee : le writer ne part que si la page de confirmation de CETTE action est a l'ecran depuis 0,3 s,
 * puis OUI choisi, affiche et appuye. Et le resultat annonce suit le code retour du writer.
 * Usage : sh run_menu_modes.sh [dxmenu.c] [essais [graine]]   exit 0 = aucune violation */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <sys/types.h>
#ifndef SIGHUP
#define SIGHUP 1
#endif
#ifndef SIGCHLD
#define SIGCHLD 17
#endif
static double T, block, t_end; static void pump(double to);
static int s_clock(struct timespec *t) { t->tv_sec = (time_t)T; t->tv_nsec = (long)((T - (double)(time_t)T) * 1e9); return 0; }
static int s_none(void) { return 0; }
#include <pthread.h>
#include <process.h>
#include <unistd.h>
#include <sys/stat.h>
#include <signal.h>
#include <sched.h>
#include <dirent.h>
#include <fcntl.h>
static void s_ext(int x, const char *s, int sc); static void s_inst(double e, int cycle); static int s_wr(int revert); static void s_text(const char *s);
#define clock_gettime(a,b) s_clock(b)
#define usleep(u) pump(T + (u) / 1e6)
#define sleep(u) pump(T + (u))
/* voiture vue par le menu : blocs lisibles, CarPlay demande ou non */
static int car, bad_read, cut; /* cut : une lecture a vraiment ete tronquee */ static const char *s_env(const char *n); static FILE *s_fopen(const char *p); static size_t s_fread(void *b, size_t n, FILE *f); static int s_statm(const char *p, struct stat *st);
#define fopen(a,b) s_fopen(a)
#define fread(b,s,n,f) s_fread(b, (s) * (n), f)
#define fclose(f) 0
#define stat(p,s) s_statm(p, s)
#define atexit(f) ((void)(f))
#define opendir(p) ((DIR *)0)
#define getenv(n) ((char *)s_env(n))
#define pthread_create(a,b,f,d) ((void)(f), g_knob = 1, 0)
#define setenv(a,b,c) 0
#define mkdir(a,b) 0
#define main menu_main
#include "menu_gen.c"
#undef main
#undef fopen
#undef fread
#undef fclose
#undef stat
#undef getenv
static unsigned char B_hmi[120], B_sig[132] = { 0, 0, 0, 0x20 }, B_caf[8] = { 5, 0, 0, 0, 0xF9, 7, 6, 0x3B }, B_mir[120];
static int aa, queued_push, late_recovery, stall_yes, boundary, fail_yes, fail_request;
static int yes_frame, request_frame, nothing_written, unknown_state, install_seen, aa_seen;
static const char *hud_env;
static const char *both_env, *lost_flag;
static int both_row, both_title, no_frame, no_label, default_no;
static int mode_seen, hud_labels, standard_labels, clipped;
enum { LABEL_MODE=1, LABEL_CYCLE=2, LABEL_INSTALL=4 };
static const char *s_env(const char *n) {
    if(lost_flag && T>40 && !strcmp(n,lost_flag)) return NULL;
    if(!strcmp(n,"DXMENU_BOTH")) return both_env;
    if(!strcmp(n,"DXMENU_HUD")) return hud_env;
    if(aa && !strcmp(n,"DXMENU_ANDROID_AUTO")) return "1";
    return car && !strcmp(n, "DXMENU_CARPLAY") ? "1" : 0;
}
static FILE *s_fopen(const char *p) { if (!car) return 0; if (strstr(p, "Cod_Backup/HMI")) return (FILE *)B_mir; if (strstr(p, "Cod_Master/HMI")) return (FILE *)B_hmi; if (strstr(p, "Signature")) return (FILE *)B_sig; if (strstr(p, "CAF_ID")) return (FILE *)B_caf; return 0; }
static size_t s_fread(void *b, size_t n, FILE *f) { if (bad_read && T > 5) { n /= 2; cut = 1; } memcpy(b, f, n); return n; }
static int s_statm(const char *p, struct stat *st) { memset(st, 0, sizeof *st); st->st_mode = S_IFREG; st->st_size = strstr(p, ".p7b") ? 607 : 67; return 0; }
static void car_coded(void) { unsigned char o[120]; unsigned seed = 1; int i; for (i = 0; i < 120; i++) { seed = seed * 1103515245u + 12345u; o[i] = (unsigned char)(seed >> 16); }
    o[19] = 0x44; o[49] &= ~0x08; o[56] &= ~0x04; o[56] |= 0x40; o[3] |= 0x40; edit_set_apply(catalog_find("007_006_059"), o, B_hmi); memcpy(B_mir, B_hmi, 120); }
int devctl(int a, int b, void *c, int d, int *e) { return 1; }
int waitpid(int a, int *b, int c) { return -1; }
int gf_dev_attach(gf_dev_t *a, const char *b, gf_dev_info_t *c) { return 0; }
int gf_display_attach(gf_display_t *a, gf_dev_t b, unsigned c, gf_display_info_t *d) { d->xres = 1280; d->yres = 480; return 0; }
int gf_surface_attach_by_sid(gf_surface_t *a, gf_dev_t b, gf_sid_t c) { return 0; }
void gf_surface_free(gf_surface_t a) {}
gf_surface_info_t *gf_surface_get_info(gf_surface_t a, gf_surface_info_t *i) { i->w = 1280; i->h = 480; return i; }
int gf_context_create(gf_context_t *a) { return 0; }
int gf_context_set_surface(gf_context_t a, gf_surface_t b) { return 0; }
gf_color_t gf_context_set_fgcolor(gf_context_t a, gf_color_t c) { return 0; }
int gf_draw_begin(gf_context_t a) { no_frame=no_label=yes_frame=request_frame=0; return 0; }
void gf_draw_end(gf_context_t a) {}
#ifdef HAS_INSTALL
enum { has_install = 1 };
#else
enum { has_install = 0 };
#endif
static int xmin, xmax;
static void s_ext(int x, const char *s, int sc) {
    int X=x+(int)strlen(s)*6*sc-sc-1;
    if(x<xmin) xmin=x;
    if(X>xmax) xmax=X;
    if(!strcmp(s,"  INSTALL BOTH") || !strcmp(s,"> INSTALL BOTH")) both_row=1;
}
int gf_draw_rect(gf_context_t a, int x, int y, int X, int Y) {
    if(y<0 || Y>=480) clipped=1;
    if(x<xmin) xmin=x;
    if(X>xmax) xmax=X;
    if(x==1280/3 && y==480/2-10) no_frame=1;
    if(x==1280/3 && y==480/2+60-10){
        yes_frame=1;
        if(fail_yes) return -1;
    }
    return 0;
}
int lmgrComponentConnect(void) { return 0; }
int lmgrComponentDisconnect(void) { return 0; }
int lmgrRegisterDisplayable(int a, int b, int c, int d) { return 0; }
int lmgrUnregisterDisplayable(int a) { return 0; }
int lmgrGetVfb(int a, int o[3]) { o[0] = 1; o[1] = o[2] = -1; return 0; }
int lmgrShowDisplayables(int *a, int b, int c) { return 0; }
/* ---------- pages vues, gestes, oracle ---------- */
enum { P_NONE, P_MENU, P_CW, P_CR, P_WRITING, P_ALARM, P_DONE, P_CYCLE, P_INST, P_REM, P_MODE }; static const char *PN[] = { "rien", "menu", "confirmer CODER", "confirmer RESTAURER", "ecriture", "alarme", "fin", "confirmer CYCLE", "confirmer INSTALLER", "confirmer RETIRER", "mode CarPlay" };
static int nseen; static double seen_t[64]; static int pg, vis; static double vis_t; static char big[64];
static struct { double t, painted; int turn, push; } S[64]; static int ns, si;
static char hist[6000]; static unsigned long long rx; static unsigned rnd(unsigned n) { rx ^= rx << 13; rx ^= rx >> 7; rx ^= rx << 17; return (unsigned)(rx >> 20) % n; }
static void h_(const char *f, ...) { va_list a; size_t n = strlen(hist); if (n > 5800) return; va_start(a, f); vsnprintf(hist + n, sizeof hist - n, f, a); va_end(a); }
static void *stopj[5];
static void __attribute__((noinline)) pump(double to) {
    while(si<ns && S[si].t<=to){
        if(S[si].t>T) T=S[si].t;
        h_("  %.4f %s%d\n",S[si].t,S[si].push?"APPUI":"tourne ",S[si].turn);
        ev_put(S[si].turn,S[si].push,now());
        si++;
    }
    if(to>T) T=to;
    if(T>t_end) __builtin_longjmp(stopj,1);
}
static int titles, drew; static void s_text(const char *s) { int was = pg; pg = -1;
    if(!strcmp(s,"NO, GO BACK")) no_label=1;
    if(!strcmp(s,"INSTALL BOTH")){ both_title=1; titles++; pg=P_INST; return; }
    if(!strcmp(s,"BOTH REQUESTED")){
        request_frame=1; titles++; pg=P_DONE; strcpy(big,s); return;
    }
    if(!strcmp(s,"CARPLAY MODE")){ mode_seen=1; titles++; pg=P_MODE; return; }
    int label=was==P_MODE?LABEL_MODE:was==P_CYCLE?LABEL_CYCLE:was==P_INST?LABEL_INSTALL:0;
    if(!strcmp(s,"HUD TEST PARKED ONLY")) hud_labels|=label;
    if(!strcmp(s,"STANDARD")) standard_labels|=label;
    if(!strcmp(s,"HUD TEST REQUESTED")){
        request_frame=1; titles++; pg=P_DONE; strcpy(big,s); return;
    }
    if(!strcmp(s,"REMOVING CARPLAY") || !strcmp(s,"INSTALL REQUESTED") ||
       !strcmp(s,"ANDROID AUTO REQUESTED")) request_frame=1;
    if(strstr(s,"NOTHING WRITTEN")) nothing_written=1;
    if(!strcmp(s,"STATE UNKNOWN")) unknown_state=1;
    if(!strcmp(s,"INSTALL CARPLAY")) install_seen=1;
    if(!strcmp(s,"INSTALL ANDROID AUTO")){ aa_seen=1; titles++; pg=was; return; }
    if (!strcmp(s, "TURN TO NAVIGATE   PUSH TO SELECT") || strstr(s, "SEARCHING KNOB") || strstr(s, "ONLY THE ALL-ON") || strstr(s, "CODED NOW - ") || strstr(s, "ALREADY CODED - ")) pg = P_MENU;
    else if (!strcmp(s, "WRITE CARPLAY CODING") || !strcmp(s, "WRITE CODING") || !strcmp(s, "WRITE CODING AND INSTALL CARPLAY")) pg = P_CW; else if (!strcmp(s, "FULL IGNITION CYCLE")) pg = P_CYCLE; else if (!strcmp(s, "INSTALL CARPLAY")) pg = P_INST; else if (!strcmp(s, "REMOVE CARPLAY")) pg = P_REM; else if (!strcmp(s, "RESTORE ORIGINAL CODING")) pg = P_CR;
    else if (!strcmp(s, "WRITING...") || !strcmp(s, "RESTORING...")) pg = P_WRITING;
    else { static const char *d[] = { "CODING DONE - OK", "ORIGINAL RESTORED", "NOT APPLIED", "ALREADY CODED", "DRY-RUN", "WRITE FAILED", "KEEP IGNITION ON", "ERROR", "CANCELLED", "TIMEOUT", "CODING WRITTEN", "REMOVING CARPLAY", "INSTALL REQUESTED", "INSTALL BLOCKED" }; unsigned i;
        for (i = 0; i < 14; i++) if (!strcmp(s, d[i])) { pg = i == 6 ? P_ALARM : P_DONE; strcpy(big, s); } }
    if(!strcmp(s,"STATE UNKNOWN") || !strcmp(s,"NOT STARTED") || !strcmp(s,"ANDROID AUTO REQUESTED")){
        pg=P_DONE; strcpy(big,s);
    }
    if (pg < 0) pg = was; else titles++; }
int gf_draw_flush(gf_context_t a) {
    drew=1;
    if(fail_request==1 && request_frame) return -1;
    if(boundary && yes_frame){ boundary=0; pump(S[ns-1].t); }
    if(stall_yes && yes_frame && T>21){ stall_yes=0; pump(T+31); }
    if(block>0 && !rnd(3)) pump(T+rnd(30)/10.0*block);
    return 0;
}
/* seen_t : dates ou la page a l'ecran a ete (re)dessinee apres un appui, l'utilisateur l'a donc revue */
static int seen_ev;
int lmgrUpdateVfb(int c) {
    int p=0, turn=-1;
    if(drew && !titles){ printf("%s\nSIM INVALIDE : titre de page inconnu, adapter s_text()\n",hist); exit(9); }
    titles=drew=0;
    if(fail_request==2 && request_frame) return -1;
    /* A turn queued inside flush cannot be responsible for this highlight. */
    for(;seen_ev<g_evr;seen_ev++){
        p|=S[seen_ev].push;
        if(S[seen_ev].turn) turn=seen_ev;
    }
    if(yes_frame && !fail_yes && turn>=0){
        S[turn].painted=T;
        h_("  %.4f [YES]\n",T);
    }
    if(vis!=pg && no_frame && no_label && !yes_frame)
        default_no|=pg==P_CYCLE?LABEL_CYCLE:pg==P_INST?LABEL_INSTALL:0;
    if(vis!=pg) nseen=0;
    if((p || vis!=pg) && nseen<64) seen_t[nseen++]=T;
    if(vis!=pg){
        vis=pg; vis_t=T;
        h_("  %.2f [ecran : %s%s%s]\n",T,PN[pg],pg>=P_ALARM?" ":"",pg>=P_ALARM?big:"");
    }
    return 0;
}
static struct { char k[160]; char ex[6000]; long n; int len; } V[40]; static int nv;
static void viol(const char *k) { int i; for (i = 0; i < nv && strcmp(V[i].k, k); i++); if (i == nv) { if (nv == 40) return; nv++; strcpy(V[i].k, k); V[i].len = 9999; } V[i].n++; if (ns < V[i].len) { V[i].len = ns; strcpy(V[i].ex, hist); } }
static int wrc[16], nw, last_rc, last_rev, last_alarm;
static int prev_pg; static int go_n; static double prev_t, go_t, go_seen[64];     /* page visible au moment de l'appui qui lance le writer */
static void s_go(double t) { prev_pg = vis; prev_t = vis_t; go_n = nseen; memcpy(go_seen, seen_t, sizeof seen_t); go_t = t; }
static const char *why_not(double v, double e) {
    int yes=0;
    double painted=0;
    if(e<v+0.3) return "appui compte avant que la confirmation soit visible";
    for(int i=0;i<si && S[i].t<e-1e-6;i++) if(S[i].t>=v+0.3){
        if(S[i].turn){ yes=S[i].turn>0; painted=S[i].painted; }
        /* NO or an actionable YES consumes the prompt; a pre-paint push does not. */
        if(S[i].push && (!yes || (painted && S[i].t>painted)))
            return "confirmation jamais affichee : appuis deja faits sur la precedente";
    }
    if(!yes) return "OUI pas choisi sur la page affichee";
    return !painted || e<=painted ? "confirmation before painted YES" : NULL;
}
static int ninst; static void s_inst(double e, int cycle) { const char *w = why_not(vis_t, e); int i; for (i = 0; w && i < nseen; i++) if (!why_not(seen_t[i], e)) w = 0;
    if (cycle) ninst = 1; else if (ninst++ != 1) viol("installation demandee sans la page CYCLE juste avant"); if (vis != (cycle ? P_CYCLE : P_INST)) viol("installation : OUI compte alors que l'ecran montrait une autre page"); else if (w) { char k[160]; snprintf(k, 160, "installation : %s", w); viol(k); } }
static int s_wr(int revert) {
    double e = go_t; int rc = wrc[nw++ & 15], want = revert ? P_CR : P_CW; char k[160];
    h_("  >>> writer %s (appui de %.2f) -> rc=%d\n", revert ? "RESTAURER" : "CODER", e, rc);
    if (last_alarm) { if (!revert) viol("alarme : la reprise code au lieu de restaurer"); if (prev_pg != P_ALARM || e < prev_t + 0.3) viol("reprise lancee par un appui fait avant l'alarme"); }
    else if (prev_pg != want) { snprintf(k, 160, "writer %s lance alors que l'ecran montrait : %s", revert ? "RESTAURER" : "CODER", PN[prev_pg]); viol(k); }
    else { int i; const char *w = why_not(prev_t, e); for (i = 0; w && i < go_n; i++) if (!why_not(go_seen[i], e)) w = 0; if (w) viol(w); }
    pump(T + 1 + rnd(6)); last_rc = rc; last_rev = revert; last_alarm = rc == 5 || (last_alarm && rc != 0); return rc; }
static long runs;
static void one(unsigned long long seed) {
    memset(S,0,sizeof S);
    int i, r, exp; double t = 0.6; char *av[] = { "dxmenu", "300", "30", 0 }; static const int rcs[] = { 0, 0, 1, 2, 3, 4, 5, 5, -1, 127 };
    rx = seed * 0x9E3779B97F4A7C15ull | 1; for (i = 0; i < 5; i++) rnd(2); T = 0; seen_ev = 0; nseen = 0; si = nw = pg = vis = 0; vis_t = 0; big[0] = hist[0] = 0; last_rc = -9; last_alarm = prev_pg = 0; ninst = cut = 0; car = rnd(2); bad_read = !rnd(4); titles = drew = 0; runs++;
    g_evr = g_evw = 0; g_knob = 0; g_n = 0; g_verdict = -1; g_fd_ro = -1; g_log = 0; block = rnd(3); xmin = 0; xmax = 0;
    for (i = 0; i < 16; i++) wrc[i] = rcs[rnd(10)];
    ns = 3 + rnd(14); for (i = 0; i < ns; i++) { t += rnd(4) ? 0.05 + rnd(8) / 10.0 : 0.05 + rnd(50) / 10.0; S[i].t = t + 0.0037; S[i].push = i && rnd(2); S[i].turn = S[i].push ? 0 : i == 0 ? 6 + (car ? rnd(4) : 0) : rnd(4) ? 1 : -1; }
    t_end = t + 130;   /* 30 s d inactivite + 12 s de page finale + ecriture et blocages */
    if (__builtin_setjmp(stopj)) { if (!last_alarm) viol("le menu ne se ferme jamais"); return; }
    r = menu_main(3, av); h_("  %.2f fin, resultat %d\n", T, r);
    exp = r == 14 && !strcmp(big, "REMOVING CARPLAY") && !nw ? 14 : r == 16 && !strcmp(big, "INSTALL REQUESTED") && ninst == 2 && !nw && !cut ? 16 : !nw ? 0 : last_rc == 3 && !last_rev && car ? 12 : last_rc == 0 ? (last_rev ? 11 : 10) : 13; if (r != exp) viol("resultat final faux");
    if (last_alarm) viol("alarme fermee alors que l'etat reste incoherent");
    if (nw && last_rc != 0 && (!strcmp(big, "CODING DONE - OK") || !strcmp(big, "ORIGINAL RESTORED"))) viol("succes affiche sur un echec");
    if (xmin < 0 || xmax >= 1280) viol("texte hors ecran"); }
/* parcours simples : chaque ligne du menu fait ce qu'elle dit. want : 0 rien, 1 coder, 2 restaurer, 3 coder puis reprise */
static void script(const char *name, const int *g, int n, int rc, int want, int result) {
    memset(S,0,sizeof S);
    xmin=xmax=clipped=mode_seen=hud_labels=standard_labels=0;
    nothing_written=unknown_state=install_seen=aa_seen=0;
    both_row=both_title=default_no=0;
    int i, r, got; char k[160], *av[] = { "dxmenu", "300", "30", 0 }; rx = 1; T = 0; seen_ev = nseen = si = nw = pg = vis = 0; vis_t = 0; big[0] = hist[0] = 0; last_alarm = prev_pg = ninst = cut = 0; last_rc = -9; block = 0; runs++;
    g_evr = g_evw = 0; g_knob = 0; g_n = 0; g_verdict = -1; g_fd_ro = -1; g_log = 0; for (i = 0; i < 16; i++) wrc[i] = i ? 0 : rc;
    ns = n; for (i = 0; i < n; i++) { S[i].t = 2 + 9 * i + 0.0037; S[i].push = !g[i]; S[i].turn = g[i]; } t_end = 9 * n + 130;
    if(queued_push) S[n-queued_push].t=S[n-queued_push-1].t+0.001;
    if(late_recovery) S[n-1].t+=40;
    if (__builtin_setjmp(stopj)) r = -1; else r = menu_main(3, av);
    if(xmin<0 || xmax>=1280 || clipped) viol("script outside 1280x480");
    if((!hud_env || strcmp(hud_env,"1")) && (mode_seen || hud_labels || r==18))
        viol("HUD offered without explicit flag");
    if((r==16 || r==18 || r==19) && (ninst!=2 || cut)) viol("missing CarPlay gates or incomplete read");
    if(both_row && (!both_env || strcmp(both_env,"1") || !aa || !car))
        viol("BOTH offered without both packages and exact flag");
    if(r==19 && (!both_row || !both_title || install_seen || mode_seen || hud_labels ||
                 default_no!=(LABEL_CYCLE|LABEL_INSTALL) || strcmp(big,"BOTH REQUESTED")))
        viol("BOTH missing explicit gates, default NO or request, or offered HUD");
    if(r==18 && (!mode_seen || hud_labels!=(LABEL_MODE|LABEL_CYCLE|LABEL_INSTALL) ||
                 strcmp(big,"HUD TEST REQUESTED"))) viol("HUD request not clearly identified");
    if(r==17 && (!aa_seen || strcmp(big,"ANDROID AUTO REQUESTED"))) viol("Android Auto prompt or request missing");
    got = nw == 2 ? last_rev ? 3 : 4 : nw ? last_rev ? 2 : 1 : 0; if (got != want || r != result) { snprintf(k, 160, "[parcours simple] %s : action %d au lieu de %d, resultat %d au lieu de %d", name, got, want, r, result); viol(k); } }
static void scripts(void) { car = bad_read = 0;
#define SC(name, rc, want, res, ...) { static const int g[] = { __VA_ARGS__ }; script(name, g, sizeof g / sizeof *g, rc, want, res); }
    SC("APPLY, OUI", 0, 1, 10, 6, 0, 1, 0) SC("RESTORE, OUI", 0, 2, 11, 7, 0, 1, 0) SC("APPLY, NON par defaut, CANCEL", 0, 0, 0, 6, 0, 0, 2, 0)
    SC("RESTORE, NON par defaut, CANCEL", 0, 0, 0, 7, 0, 0, 1, 0) SC("CANCEL", 0, 0, 0, 8, 0) SC("rien", 0, 0, 0, 1)
    SC("APPLY, OUI puis retour a NON", 0, 0, 0, 6, 0, 1, -1, 0, 2, 0) SC("option decochee, APPLY refuse", 0, 0, 0, 0, 6, 0, 1, 0)
    SC("APPLY refuse par le writer", 2, 1, 13, 6, 0, 1, 0) SC("APPLY incoherent puis reprise", 5, 3, 11, 6, 0, 1, 0, 0)
    late_recovery=1;
    SC("late alarm recovery",5,3,11,6,0,1,0,0)
    late_recovery=0;
    SC("spawn failed",-1,1,13,6,0,1,0)
    if(!nothing_written || unknown_state) viol("pre-launch failure misreported");
    SC("writer error",1,1,13,6,0,1,0)
    if(!nothing_written || unknown_state) viol("documented writer error misreported");
    SC("unknown exit",127,1,13,6,0,1,0)
    if(nothing_written || !unknown_state) viol("unknown writer exit: state not reported unknown");
    queued_push=1;
    SC("queued APPLY",0,0,0,6,0,1,0)
    SC("queued RESTORE",0,0,0,7,0,1,0)
    SC("queued YES again after NO",0,0,0,6,0,1,-1,1,0)
    queued_push=2;
    SC("fresh APPLY push after discarded push",0,1,10,6,0,1,0,0)
    queued_push=0;
    stall_yes=1;
    SC("expired APPLY",0,0,0,6,0,1,0)
    if(stall_yes || strcmp(big,"TIMEOUT")) viol("stalled confirmation failed to time out");
    stall_yes=0;
    fail_yes=1;
    SC("failed YES highlight",0,0,0,6,0,1,0)
    fail_yes=0;
    aa=1;
    SC("Android Auto",0,0,17,8,0,1,0)
    queued_push=1;
    SC("queued Android Auto",0,0,0,8,0,1,0)
    queued_push=0;
    boundary=1;
    SC("push at Android Auto YES paint boundary",0,0,0,8,0,1,0)
    if(boundary || request_frame) viol("Android Auto paint boundary not enforced");
    stall_yes=1;
    SC("expired Android Auto",0,0,0,8,0,1,0)
    if(stall_yes || strcmp(big,"TIMEOUT")) viol("expired Android Auto push accepted");
    stall_yes=0;
    fail_yes=1;
    SC("failed Android Auto YES highlight",0,0,0,8,0,1,0)
    fail_yes=0;
    for(fail_request=1;fail_request<=2;fail_request++){
        SC("unpainted Android Auto",0,0,0,8,0,1,0)
        car=1;
        SC("unpainted REMOVE",0,0,0,8,0,1,0)
        SC("unpainted install",0,0,0,9,0,1,0,1,0)
        car=0;
    }
    fail_request=aa=0;
    car=1;
    queued_push=1;
    SC("queued REMOVE",0,0,0,8,0,1,0)
    SC("queued cycle",0,0,0,9,0,1,0)
    if(install_seen) viol("queued cycle reached install without painted YES");
    SC("queued install",0,0,0,9,0,1,0,1,0)
    queued_push=0;
    car = 1; SC("CarPlay : APPLY, OUI", 0, 1, 10, 6, 0, 1, 0) SC("CarPlay : RETIRER, OUI", 0, 0, 14, 8, 0, 1, 0)
    if (has_install) { SC("CarPlay : INSTALLER, OUI, OUI", 0, 0, 16, 9, 0, 1, 0, 1, 0) SC("CarPlay : INSTALLER, OUI, NON, CANCEL", 0, 0, 0, 9, 0, 1, 0, 0, 1, 0) SC("CarPlay : INSTALLER, NON, CANCEL", 0, 0, 0, 9, 0, 0, 1, 0)
        bad_read = 1; SC("CarPlay : relecture tronquee, pas d'installation", 0, 0, 0, 9, 0, 1, 0, 1, 0) bad_read = 0; B_mir[7] ^= 1; SC("CarPlay : miroir different, ligne absente", 0, 0, 0, 9, 0) B_mir[7] ^= 1;
        hud_env="01";
        SC("non-exact HUD flag",0,0,16,9,0,1,0,1,0)
        hud_env="1";
        car=0;
        SC("HUD without CarPlay",0,0,0,8,0)
        if(mode_seen || strcmp(big,"CANCELLED")) viol("HUD without CarPlay");
        car=1; B_mir[7]^=1;
        SC("HUD ineligible",0,0,0,9,0)
        if(mode_seen || strcmp(big,"CANCELLED")) viol("HUD bypassed eligibility");
        B_mir[7]^=1;
        aa=1;
        SC("Standard default",0,0,16,9,0,0,1,0,1,0)
        if(standard_labels!=(LABEL_MODE|LABEL_CYCLE|LABEL_INSTALL) || hud_labels!=LABEL_MODE)
            viol("Standard not identified on both gates");
        SC("HUD enabled, AA row unchanged",0,0,17,10,0,1,0)
        aa=0;
        SC("HUD explicit",0,0,18,9,0,1,0,1,0,1,0)
        SC("HUD cycle NO",0,0,0,9,0,1,0,0,1,0)
        if(ninst || install_seen || strcmp(big,"CANCELLED")) viol("HUD cycle NO ignored");
        SC("HUD install NO then reopen Standard",0,0,16,9,0,1,0,1,0,0,0,0,1,0,1,0)
        SC("HUD timeout",0,0,0,9,0,1,0,1,0,1)
        if(!install_seen || strcmp(big,"TIMEOUT")) viol("HUD install failed to expire");
        bad_read=1;
        SC("HUD lost prerequisites",0,0,0,9,0,1,0,1,0,1,0)
        if(!cut || strcmp(big,"INSTALL BLOCKED")) viol("HUD did not recheck coding");
        bad_read=0;
        queued_push=1;
        SC("queued HUD choice",0,0,0,9,0,1,0)
        if(hud_labels!=LABEL_MODE) viol("unpainted HUD selection accepted");
        SC("queued HUD cycle",0,0,0,9,0,1,0,1,0)
        if(install_seen) viol("unpainted HUD cycle accepted");
        SC("queued HUD install",0,0,0,9,0,1,0,1,0,1,0)
        queued_push=0;
        for(fail_request=1;fail_request<=2;fail_request++){
            SC("unpainted HUD request",0,0,0,9,0,1,0,1,0,1,0)
            if(!request_frame) viol("HUD request display failure not exercised");
        }
        fail_request=0;
        both_env="1";
        SC("BOTH without Android Auto",0,0,0,10,0)
        aa=1; car=0;
        SC("BOTH without CarPlay",0,0,0,9,0)
        car=1; B_mir[7]^=1;
        SC("BOTH without eligible coding",0,0,0,10,0)
        if(both_row || strcmp(big,"CANCELLED")) viol("BOTH bypassed mirror check");
        B_mir[7]^=1;
        both_env="01";
        SC("non-exact BOTH flag",0,0,0,11,0)
        both_env="1";
        SC("BOTH skips HUD",0,0,19,11,0,1,0,1,0)
        SC("BOTH cycle NO",0,0,0,11,0,0,1,0)
        if(ninst || both_title || default_no!=LABEL_CYCLE || strcmp(big,"CANCELLED"))
            viol("BOTH cycle NO ignored");
        SC("BOTH final NO",0,0,0,11,0,1,0,0,1,0)
        if(ninst!=1 || !both_title || default_no!=(LABEL_CYCLE|LABEL_INSTALL) || strcmp(big,"CANCELLED"))
            viol("BOTH final NO ignored");
        SC("BOTH NO then HUD",0,0,18,11,0,0,-2,0,1,0,1,0,1,0)
        SC("AA with BOTH available",0,0,17,10,0,1,0)
        hud_env=NULL;
        SC("standard with BOTH available",0,0,16,9,0,1,0,1,0)
        SC("BOTH without HUD flag",0,0,19,11,0,1,0,1,0)
        queued_push=1;
        SC("queued BOTH cycle",0,0,0,11,0,1,0)
        if(both_title) viol("queued cycle advanced to BOTH");
        SC("queued BOTH final",0,0,0,11,0,1,0,1,0)
        queued_push=0;
        bad_read=1;
        SC("BOTH lost coding",0,0,0,11,0,1,0,1,0)
        if(!cut || strcmp(big,"INSTALL BLOCKED")) viol("BOTH did not recheck coding");
        bad_read=0;
        const char *flags[]={"DXMENU_CARPLAY","DXMENU_ANDROID_AUTO","DXMENU_BOTH"};
        for(int i=0;i<3;i++){
            lost_flag=flags[i]; /* after final YES highlight, before push */
            SC("BOTH lost flag",0,0,0,11,0,1,0,1,0)
            if(!both_title || strcmp(big,"INSTALL BLOCKED")) viol("BOTH ignored lost flag");
        }
        lost_flag=NULL;
        for(fail_request=1;fail_request<=2;fail_request++){
            SC("unpainted BOTH request",0,0,0,11,0,1,0,1,0)
            if(!request_frame) viol("BOTH request display failure not exercised");
        }
        fail_request=aa=0; both_env=NULL;
    }
}
int main(int ac, char **av) { long n = ac > 1 ? atol(av[1]) : 20000, i, o = ac > 2 ? atol(av[2]) : 0; clock_t c = clock(); double s; car_coded(); scripts(); for (i = 1; i <= n; i++) one(o + i); s = (double)(clock() - c) / CLOCKS_PER_SEC;
    for (i = 0; i < nv; i++) printf("%7ld x %s\n%s", V[i].n, V[i].k, V[i].ex);
    printf("%ld parcours du menu en %.1f s (%.0f/s) ; %d famille(s) de violation\n", runs, s, runs / (s > 0 ? s : 1), nv); return nv ? 1 : 0; }
