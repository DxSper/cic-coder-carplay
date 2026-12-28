/* Simulateur natif de dxmenu.c : le VRAI source du menu, horloge virtuelle, gestes et blocages d'ecran tires au hasard.
 * Regle verifiee : le writer ne part que si la page de confirmation de CETTE action est a l'ecran depuis 0,3 s,
 * puis OUI choisi et appuye, sans autre appui entre-temps. Et le resultat annonce suit le code retour du writer.
 * Usage : sh run_menu.sh [dxmenu.c] [essais [graine]]   exit 0 = aucune violation */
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
static int status_test, file_opens, attaches, shows, restores, fail_flush;
static double shown_at, restored_at;
static char screen[256];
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
static int selected_yes;
static void s_ext(int x, const char *s, int sc); static void s_inst(double e, int cycle); static int s_wr(int revert); static void s_text(const char *s);
#define clock_gettime(a,b) s_clock(b)
#define usleep(u) pump(T + (u) / 1e6)
#define sleep(u) pump(T + (u))
/* voiture vue par le menu : blocs lisibles, CarPlay demande ou non */
static int car, bad_read, cut; /* cut : une lecture a vraiment ete tronquee */ static const char *s_env(const char *n); static FILE *s_fopen(const char *p); static size_t s_fread(void *b, size_t n, FILE *f); static int s_statm(const char *p, struct stat *st);
#define fopen(a,b) (file_opens++, s_fopen(a))
#define fread(b,s,n,f) s_fread(b, (s) * (n), f)
#define fclose(f) 0
#define stat(p,s) s_statm(p, s)
#define atexit(f) ((void)(f))
#define opendir(p) ((DIR *)0)
#define getenv(n) ((char *)s_env(n))
#define pthread_create(a,b,f,d) ((void)(f), g_knob = 1, 0)
#define pthread_join(t,r) 0 /* pthread_create above starts no real thread */
#define setenv(a,b,c) 0
#define mkdir(a,b) 0
#define main menu_main
#include "menu_gen.c"
#undef main
#ifdef EV_SAMPLED
#define EV_PUT(a, b) ev_put(a, b, T)
#else
#define EV_PUT(a, b) ev_put(a, b)
#endif
#undef fopen
#undef fread
#undef fclose
#undef stat
#undef getenv
static unsigned char B_hmi[120], B_sig[132] = { 0, 0, 0, 0x20 }, B_caf[8] = { 5, 0, 0, 0, 0xF9, 7, 6, 0x3B }, B_mir[120];
static const char *s_env(const char *n) {
    /* Exercise the legacy two-prompt flow here; sim_menu_modes also
     * exercises the default and the explicit direct-install launcher. */
    if(!strcmp(n,"DXMENU_DIRECT_INSTALL")) return "0";
    return car && !strcmp(n, "DXMENU_CARPLAY") ? "1" : 0;
}
enum repeat_case { SAME, KNOWN, OTHER_HEADER, SHORT_CAF, NO_CAF, NO_MIRROR, BAD_MIRROR, SHORT_MIRROR };
static enum repeat_case repeat;
static FILE *refusal_log;
static int caf_opens;
static unsigned char second_caf[8];
static FILE *s_fopen(const char *p) {
    if (!car) return 0;
    if (!strcmp(p, RAMLOG)) return refusal_log;
    if (strstr(p, "Cod_Backup/HMI")) {
        if (refusal_log && repeat==NO_MIRROR) { errno=ENOENT; return NULL; }
        return (FILE *)B_mir;
    }
    if (strstr(p, "Cod_Master/HMI")) return (FILE *)B_hmi;
    if (strstr(p, "Signature")) return (FILE *)B_sig;
    if (strstr(p, "CAF_ID")) {
        if (!refusal_log || ++caf_opens==1) return (FILE *)B_caf;
        if (repeat==NO_CAF) { errno=ENOENT; return NULL; }
        return (FILE *)second_caf;
    }
    return 0;
}
static size_t s_fread(void *b, size_t n, FILE *f) {
    if (bad_read && T > 5) { n /= 2; cut = 1; }
    if (refusal_log && ((repeat==SHORT_CAF && f==(FILE *)second_caf) ||
                        (repeat==SHORT_MIRROR && f==(FILE *)B_mir))) n--;
    memcpy(b, f, n);
    return n;
}
static int s_statm(const char *p, struct stat *st) { memset(st, 0, sizeof *st); st->st_mode = S_IFREG; st->st_size = strstr(p, ".p7b") ? 607 : 67; return 0; }
static void car_coded(void) { unsigned char o[120]; unsigned seed = 1; int i; for (i = 0; i < 120; i++) { seed = seed * 1103515245u + 12345u; o[i] = (unsigned char)(seed >> 16); }
    o[19] = 0x44; o[49] &= ~0x08; o[56] &= ~0x04; o[56] |= 0x40; o[3] |= 0x40; edit_set_apply(catalog_find("007_006_059"), o, B_hmi); memcpy(B_mir, B_hmi, 120); }
int devctl(int a, int b, void *c, int d, int *e) { return 1; }
int waitpid(int a, int *b, int c) { return -1; }
int gf_dev_attach(gf_dev_t *a, const char *b, gf_dev_info_t *c) { attaches++; return 0; }
int gf_display_attach(gf_display_t *a, gf_dev_t b, unsigned c, gf_display_info_t *d) { d->xres = 1280; d->yres = 480; return 0; }
static unsigned sim_sid, bound_sids;
int gf_surface_attach_by_sid(gf_surface_t *a, gf_dev_t b, gf_sid_t c) {
    sim_sid=c;
    return 0;
}
void gf_surface_free(gf_surface_t a) {}
gf_surface_info_t *gf_surface_get_info(gf_surface_t a, gf_surface_info_t *i) {
    i->w = sim_sid==4 ? 1024 : 1280;
    i->h = sim_sid==4 ? 836 : 480;
    return i;
}
int gf_context_create(gf_context_t *a) { return 0; }
int gf_context_set_surface(gf_context_t a, gf_surface_t b) {
    if(sim_sid<32) bound_sids|=1u<<sim_sid;
    return 0;
}
gf_color_t gf_context_set_fgcolor(gf_context_t a, gf_color_t c) { return 0; }
int gf_draw_begin(gf_context_t a) { return 0; }
void gf_draw_end(gf_context_t a) {}
#ifdef HAS_INSTALL
enum { has_install = 1 };
#else
enum { has_install = 0 };
#endif
static int xmin, xmax; static void s_ext(int x, const char *s, int sc) { int X = x + (int)strlen(s) * 6 * sc - sc - 1; if (x < xmin) xmin = x; if (X > xmax) xmax = X; }
int gf_draw_rect(gf_context_t a, int x, int y, int X, int Y) {
    /* Confirmation selection rectangle on the 1280x480 fixture. */
    if (x==1280/3 && X-x+1==1280/3 && Y-y+1==46) selected_yes=(y==480/2+60-10);
    if (x < xmin) xmin = x;
    if (X > xmax) xmax = X;
    return 0;
}
int lmgrComponentConnect(void) { return 0; }
int lmgrComponentDisconnect(void) { return 0; }
int lmgrRegisterDisplayable(int a, int b, int c, int d) { return 0; }
int lmgrUnregisterDisplayable(int a) { return 0; }
int lmgrGetVfb(int a, int o[3]) { o[0] = 1; o[1] = o[2] = -1; return 0; }
int lmgrShowDisplayables(int *a, int b, int c) {
    if (*a == HMI_CID) { restores++; restored_at = T; }
    else { shows++; shown_at = T; }
    return 0;
}
/* ---------- pages vues, gestes, oracle ---------- */
enum { P_NONE, P_MENU, P_CW, P_CR, P_WRITING, P_ALARM, P_DONE, P_CYCLE, P_INST, P_REM }; static const char *PN[] = { "rien", "menu", "confirmer CODER", "confirmer RESTAURER", "ecriture", "alarme", "fin", "confirmer CYCLE", "confirmer INSTALLER", "confirmer RETIRER" };
static int nseen; static double seen_t[64]; static int pg, vis; static double vis_t; static char big[64];
static struct { double t; int turn, push; } S[64]; static int ns, si;
static char hist[6000]; static unsigned long long rx; static unsigned rnd(unsigned n) { rx ^= rx << 13; rx ^= rx >> 7; rx ^= rx << 17; return (unsigned)(rx >> 20) % n; }
static void h_(const char *f, ...) { va_list a; size_t n = strlen(hist); if (n > 5800) return; va_start(a, f); vsnprintf(hist + n, sizeof hist - n, f, a); va_end(a); }
static void *stopj[5];
enum input_kind { GESTURE, LOST, FOUND, OVERFLOW };
struct step { double at; int page, turn; enum input_kind kind; };
static const struct step *timeline;
static double first_stall;
static void viol(const char *k);
static void __attribute__((noinline)) pump(double to) {
    while (si < ns && S[si].t <= to) {
        if (S[si].t > T) T = S[si].t;
        enum input_kind kind = timeline ? timeline[si].kind : GESTURE;
        if (timeline && timeline[si].page != vis) viol("input: unexpected page before event");
        if ((kind==LOST || kind==OVERFLOW) && !selected_yes)
            viol("input: YES was not selected before reset");
        if (kind == LOST) { h_("  %.2f lost\n", T); knob_lost(); }
        else if (kind == FOUND) { h_("  %.2f found\n", T); g_knob=1; }
        else if (kind == OVERFLOW) {
            h_("  %.2f queue overflow\n", T);
            EV_PUT(0,1);
            for (int j=0; j<NEV; ++j) EV_PUT(-1,0);
        } else {
            h_("  %.2f %s%d\n", S[si].t, S[si].push ? "APPUI" : "tourne ", S[si].turn);
            EV_PUT(S[si].turn, S[si].push);
        }
        si++;
    }
    if (to > T) T = to;
    if (T > t_end) __builtin_longjmp(stopj, 1);
}
static int titles, drew; static void s_text(const char *s) { int was = pg; pg = -1;
    if (status_test) {
        size_t n = strlen(screen);
        snprintf(screen + n, sizeof screen - n, "%s\n", s);
        pg = was; titles++; return;
    }
    if (!strcmp(s, "TURN TO NAVIGATE   PUSH TO SELECT") || strstr(s, "SEARCHING KNOB") || strstr(s, "ONLY THE ALL-ON") || strstr(s, "CODED NOW - ") || strstr(s, "ALREADY CODED - ")) pg = P_MENU;
    else if (!strcmp(s, "WRITE CARPLAY CODING") || !strcmp(s, "WRITE CODING") || !strcmp(s, "WRITE CODING AND INSTALL CARPLAY")) pg = P_CW; else if (!strcmp(s, "FULL IGNITION CYCLE")) pg = P_CYCLE; else if (!strcmp(s, "INSTALL CARPLAY")) pg = P_INST; else if (!strcmp(s, "REMOVE CARPLAY")) pg = P_REM; else if (!strcmp(s, "RESTORE ORIGINAL CODING")) pg = P_CR;
    else if (!strcmp(s, "WRITING...") || !strcmp(s, "RESTORING...")) pg = P_WRITING;
    else { static const char *d[] = { "CODING DONE - OK", "ORIGINAL RESTORED", "NOT APPLIED", "ALREADY CODED", "DRY-RUN", "WRITE FAILED", "KEEP IGNITION ON", "ERROR", "CANCELLED", "TIMEOUT", "CODING WRITTEN", "REMOVING CARPLAY", "INSTALL REQUESTED", "INSTALL BLOCKED", "NOT STARTED", "STATE UNKNOWN" }; unsigned i;
        for (i = 0; i < 16; i++) if (!strcmp(s, d[i])) { pg = i == 6 ? P_ALARM : P_DONE; strcpy(big, s); } }
    if (pg < 0) pg = was; else titles++; }
int gf_draw_flush(gf_context_t a) {
    if (fail_flush) return 1;
    drew = 1;
    if (first_stall) { pump(T + first_stall); first_stall=0; }
    if (block > 0 && !rnd(3)) pump(T + rnd(30) / 10.0 * block);
    return 0;
}
/* seen_t : dates ou la page a l'ecran a ete (re)dessinee apres un appui, l'utilisateur l'a donc revue */
static int seen_ev;
int lmgrUpdateVfb(int c) { int p = 0; if (drew && !titles) { printf("%s\n", hist); printf("SIM INVALIDE : titre de page inconnu, adapter s_text()\n"); exit(9); } titles = drew = 0; for (; seen_ev < g_evr; seen_ev++) p |= g_ev[seen_ev % NEV].push; if (vis != pg) nseen = 0; if ((p || vis != pg) && nseen < 64) seen_t[nseen++] = T; if (vis != pg) { vis = pg; vis_t = T; h_("  %.2f [ecran : %s%s%s]\n", T, PN[pg], pg >= P_ALARM ? " " : "", pg >= P_ALARM ? big : ""); } return 0; }
static struct { char k[160]; char ex[6000]; long n; int len; } V[40]; static int nv;
static void viol(const char *k) { int i; for (i = 0; i < nv && strcmp(V[i].k, k); i++); if (i == nv) { if (nv == 40) return; nv++; strcpy(V[i].k, k); V[i].len = 9999; } V[i].n++; if (ns < V[i].len) { V[i].len = ns; strcpy(V[i].ex, hist); } }
static int wrc[16], nw, last_rc, last_rev, last_alarm;
static int prev_pg; static int go_n; static double prev_t, go_t, go_seen[64];     /* page visible au moment de l'appui qui lance le writer */
static void s_go(double t) { prev_pg = vis; prev_t = vis_t; go_n = nseen; memcpy(go_seen, seen_t, sizeof seen_t); go_t = t; }
static const char *why_not(double v, double e) { int i, yes = 0, pushes = 0;
    for (i = 0; i < si && S[i].t < e - 1e-6; i++) if (S[i].t >= v + 0.3) { if (S[i].push && !yes) pushes++; /* un OUI pas encore affiche peut etre ignore ; un NON non */ if (S[i].turn) yes = S[i].turn > 0; }
    return e < v + 0.3 ? "appui compte avant que la confirmation soit visible" : pushes ? "confirmation jamais affichee : appuis deja faits sur la precedente" : !yes ? "OUI pas choisi sur la page affichee" : 0; }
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
    int i, r, got; char k[160], *av[] = { "dxmenu", "300", "30", 0 }; rx = 1; T = 0; seen_ev = nseen = si = nw = pg = vis = 0; vis_t = 0; big[0] = hist[0] = 0; last_alarm = prev_pg = ninst = cut = 0; last_rc = -9; block = 0; runs++;
    g_evr = g_evw = 0; g_knob = 0; g_n = 0; g_verdict = -1; g_fd_ro = -1; g_log = 0; for (i = 0; i < 16; i++) wrc[i] = i ? 0 : rc;
    ns = n; for (i = 0; i < n; i++) { S[i].t = 2 + 9 * i + 0.0037; S[i].push = !g[i]; S[i].turn = g[i]; } t_end = 9 * n + 130;
    if (__builtin_setjmp(stopj)) r = -1; else r = menu_main(3, av);
    got = nw == 2 ? last_rev ? 3 : 4 : nw ? last_rev ? 2 : 1 : 0; if (got != want || r != result) { snprintf(k, 160, "[parcours simple] %s : action %d au lieu de %d, resultat %d au lieu de %d", name, got, want, r, result); viol(k); } }
static void status_case(char *flag, char *key, char *extra, int expected, const char *message) {
    char *av[] = { "dxmenu", flag, key, extra, 0 };
    int rc;
    status_test = car = 1; fail_flush = expected == 1;
    file_opens = attaches = shows = restores = titles = drew = 0;
    T = block = shown_at = restored_at = 0; t_end = 9;
    si = nw = ninst = pg = vis = seen_ev = g_evr = g_evw = g_knob = g_n = 0;
    g_verdict = -1; g_log = 0; screen[0] = hist[0] = 0; runs++;
    h_("dxmenu %s %s %s\n", flag, key ? key : "", extra ? extra : "");
    /* Queue an APPLY gesture; a standalone page must never consume it. */
    ns = 4;
    for (int i = 0; i < ns; i++) {
        S[i].t = i + 1; S[i].turn = i == 0 ? 6 : i == 2 ? 1 : 0; S[i].push = !S[i].turn;
    }
    if (__builtin_setjmp(stopj)) rc = -1;
    else rc = menu_main(extra ? 4 : key ? 3 : 2, av);
    if (rc != expected || file_opens || g_knob || g_evr || nw || ninst || g_verdict != -1)
        viol("status: unexpected result or interactive access");
    if (!expected) {
        double duration = restored_at - shown_at;
        if (strcmp(screen, message) || attaches != 1 || shows != 1 || restores != 1 ||
            duration < 7 || duration > 7.021 || si != ns)
            viol("status: wrong text, visibility duration or HMI handback");
    } else if (shows || restores || T || attaches != (expected == 1))
        viol("status: invalid input or failed frame opened a display");
    status_test = fail_flush = 0;
}
static void status_scripts(void) {
    status_case("--status", "failed", 0, 0, "INSTALLATION FAILED\nSEE USB LOG\n");
    status_case("--status", "not-started", 0, 0, "INSTALLATION NOT STARTED\nSEE USB LOG\n");
    status_case("--status", "unknown", 0, 0, "INSTALLATION OUTCOME UNKNOWN\nSEE USB LOG\n");
    status_case("--status", "aa-installed", 0, 0,
                "ANDROID AUTO UI FILES COPIED\nRESTART CIC MANUALLY - PHONE NOT VERIFIED\nSEE USB LOG\n");
    status_case("--status", "failed", 0, 1, 0);
    status_case("--status", 0, 0, 2, 0);
    status_case("--status", "", 0, 2, 0);
    status_case("--status", "FAILED", 0, 2, 0);
    status_case("--status", "success", 0, 2, 0);
    status_case("--status", "failed", "30", 2, 0);
    status_case("--status=failed", 0, 0, 2, 0);
    status_case("300", "--status", "unknown", 2, 0);
}
static void unknown_case(enum repeat_case scenario, int e84, const char *expected) {
    char *av[] = { "dxmenu", "300", "180", 0 };
    unsigned char saved[8];
    memcpy(saved,B_caf,8);
    if (e84) memset(B_caf+5,15,3);
    else B_caf[5] = 99;
    repeat=scenario;
    memcpy(second_caf,scenario==KNOWN?saved:B_caf,8);
    if (scenario==OTHER_HEADER) second_caf[4]=0;
    if (scenario==BAD_MIRROR) B_mir[0]^=1;
    caf_opens=0;
    refusal_log=tmpfile();
    if (!refusal_log) { perror("refusal log"); exit(9); }
    status_test = car = 1;
    T = block = shown_at = restored_at = 0;
    t_end = 19.99;
    ns = 3; si = nw = ninst = shows = restores = g_evr = g_evw = g_knob = g_n = 0;
    g_verdict = -1; screen[0] = hist[0] = 0; runs++;
    for (int i=0; i<ns; ++i) {
        S[i].t=1+i; S[i].turn=i?0:6; S[i].push=i!=0;
    }
    if (__builtin_setjmp(stopj)) viol("unknown CAFD: still running after 20 seconds");
    else if (menu_main(3,av)!=0 || nw || ninst || g_knob || g_evr || g_verdict!=-1 ||
             !strstr(screen,e84?"015_015_015":"099_006_059") || memcmp(g_cafid,B_caf,8) ||
             shows!=1 || restores!=1 || restored_at-shown_at<6.9 || si!=ns)
        viol("unknown CAFD: missing readable refusal or unexpected action");
    char log[2048];
    rewind(refusal_log);
    log[fread(log,1,sizeof log-1,refusal_log)]=0;
    if (caf_opens!=2 || !strstr(log,expected)) viol(expected);
    if (!strstr(log,"capabilities build=unknown resolution=1280x480 dsp=unknown "
                    "display=available knob=unknown coding_read=available audio=unknown usb=unknown"))
        viol("unknown CAFD: observations missing or inferred");
    fclose(refusal_log);
    g_log=refusal_log=NULL;
    if (scenario==BAD_MIRROR) B_mir[0]^=1;
    memcpy(B_caf,saved,8);
    status_test=0;
}
static void unknown_version(void) {
    unknown_case(SAME,0,"caf_check=stable hmi_mirror=match");
    unknown_case(SAME,1,"caf_check=stable hmi_mirror=match");
    unknown_case(KNOWN,1,"caf_check=changed hmi_mirror=match");
    unknown_case(OTHER_HEADER,1,"caf_check=changed hmi_mirror=match");
    unknown_case(SHORT_CAF,1,"caf_check=unavailable hmi_mirror=match");
    unknown_case(NO_CAF,1,"caf_check=unavailable hmi_mirror=match");
    unknown_case(NO_MIRROR,1,"caf_check=stable hmi_mirror=absent");
    unknown_case(BAD_MIRROR,1,"caf_check=stable hmi_mirror=different");
    unknown_case(SHORT_MIRROR,1,"caf_check=stable hmi_mirror=unavailable");
}
static void display_buffers(void) {
    /* Two menu buffers alternate. Metadata happens to name valid BMW
     * surfaces, including one the same size as the menu and a glyph cache. */
    const int first[]={1,5,4}, second[]={2,5,3}, wrong_size[]={4,-1,-1};
    g_n=0; bound_sids=0;
    collect(NULL,first,1280,480);
    collect(NULL,second,1280,480);
    if(bound_sids!=((1u<<1)|(1u<<2))) viol("menu bound foreign display buffers");
    g_n=0; bound_sids=0;
    collect(NULL,wrong_size,1280,480);
    if(bound_sids) viol("menu bound a wrong-sized surface");
    g_n=0;
}
/* Feed the real CCS decoder, including identity checks and release filtering.
 * Non-push fields are synthetic, not a mapping of physical BACK/tilt keys. */
static void knob_samples(void) {
    FILE *f=tmpfile();
    if(!f){ perror("knob samples"); exit(9); }
    g_fd_ro=fileno(f); g_prof=&HMI_PROFILES[0];
    g_nrot=g_npsh=1; g_rot[0]=0; g_psh[0]=512;
    struct sample { unsigned pos,count,down,field_delta,flags; int turn,push; };
    static const struct sample samples[]={
        {65535,1,1,0,1,0,0}, /* held at discovery */
        {65535,1,1,0,1,0,0},
        {0,2,0,0,1,1,0}, {65535,2,0,0,1,-1,0}, /* wrap both ways */
        {65535,3,1,0,1,0,0}, /* bounce after only two quiet polls */
        {65535,4,0,0,1,0,0}, {65535,4,0,0,1,0,0}, {65535,4,0,0,1,0,0},
        {65535,5,1,0,1,0,1}, {65535,5,1,0,1,0,0},
        {65535,6,0,0,1,0,0}, {65535,6,0,0,1,0,0}, {65535,6,0,0,1,0,0},
        {20,7,1,1,1,0,0}, {65535,8,1,2,1,0,0}, /* reject +/-21 */
        {19,9,1,3,1,20,0}, {65535,10,1,4,1,-20,0},
        {65535,11,1,0,0,0,0}, /* missing push flag */
        {65535,13,0,0,1,0,1}, /* complete tap between polls */
        {65535,13,0,0,1,0,0}, {65535,15,0,0,1,0,0}
    };
    ns=0; hist[0]=0; runs++;
    for(unsigned i=0;i<sizeof samples/sizeof *samples;i++){
        const struct sample *s=samples+i;
        unsigned data[256]={0};
        unsigned *button=data+(512+g_prof->psh_state)/4;
        data[0]=g_prof->vt_rotary+8; data[128]=g_prof->vt_push+8;
        data[g_prof->rot_state/4]=s->pos<<16;
        button[0]=s->count; button[1]=s->down;
        button[3]=g_prof->field_press+s->field_delta; button[4]=s->flags;
        if(fseek(f,0,SEEK_SET) || fwrite(data,sizeof data,1,f)!=1 || fflush(f)){
            perror("knob sample data"); exit(9);
        }
        int turn,push,rc=sample_knob(i==0,&turn,&push);
        h_("poll %u: rc=%d turn=%d push=%d expected %d/%d\n",i,rc,turn,push,s->turn,s->push);
        if(rc || turn!=s->turn || push!=s->push) viol("input: decoded knob sample");
    }
    fclose(f); g_fd_ro=-1; g_prof=NULL; g_nrot=g_npsh=g_release_polls=0;
}

static void timed_input(const char *name,const struct step *steps,int count,
                        double stall,const char *expected,double done_at){
    char *av[]={"dxmenu","300","5",NULL};
    T=block=vis_t=shown_at=restored_at=0; t_end=25; first_stall=stall;
    si=nw=pg=vis=nseen=seen_ev=titles=drew=shows=restores=0;
    last_alarm=prev_pg=ninst=input_reset=g_evr=g_evw=g_knob=g_n=0;
    g_verdict=-1; g_log=NULL; big[0]=hist[0]=0; runs++;
    selected_yes=0; timeline=steps; ns=count; h_("%s\n",name);
    for(int i=0;i<count;i++){
        S[i].t=steps[i].at; S[i].turn=steps[i].turn;
        S[i].push=steps[i].kind==GESTURE && !steps[i].turn;
    }
    int rc;
    if(__builtin_setjmp(stopj)) rc=-1; else rc=menu_main(3,av);
    timeline=NULL; first_stall=0;
    h_("done=%s at %.3f restored %.3f rc=%d\n",big,vis_t,restored_at,rc);
    if(rc || si!=ns || nw || ninst || shows!=1 || restores!=1 ||
       vis!=P_DONE || strcmp(big,expected) || vis_t<done_at-0.001 ||
       vis_t>done_at+0.05 || restored_at-vis_t<11.999 || restored_at-vis_t>12.05)
        viol(name);
}
static void input_scripts(void){
    knob_samples();
#define TIMED(name,stall,title,end,...) do { static const struct step seq[]={__VA_ARGS__}; \
    timed_input(name,seq,sizeof seq/sizeof *seq,stall,title,end); } while(0)
#define OPEN_APPLY {1,P_MENU,6},{2,P_MENU,0}
#define SELECT_YES OPEN_APPLY,{3,P_CW,1}
#define CANCEL_FROM_APPLY {4.5,P_MENU,2},{5,P_MENU,0}
    TIMED("input: startup noise",0.5,"TIMEOUT",5,
          {0.1,P_NONE,6},{0.2,P_NONE,0},{0.3,P_NONE,1},{0.4,P_NONE,0});
    TIMED("input: early confirmation noise",0,"TIMEOUT",7,
          OPEN_APPLY,{2.1,P_CW,1},{2.2,P_CW,0});
    TIMED("input: back via NO",0,"CANCELLED",5,
          SELECT_YES,{3.5,P_CW,-1},{4,P_CW,0},CANCEL_FROM_APPLY);
    TIMED("input: reconnect drops queued push and clears YES",0,"CANCELLED",5,
          SELECT_YES,{3.5,P_CW,0},{3.5,P_CW,0,LOST},{3.8,P_CW,0,FOUND},
          {4,P_CW,0},CANCEL_FROM_APPLY);
    TIMED("input: overflow clears YES",0,"CANCELLED",5,
          SELECT_YES,{3.5,P_CW,0,OVERFLOW},{4,P_CW,0},CANCEL_FROM_APPLY);
    TIMED("input: lost controller expires",0,"TIMEOUT",8,
          SELECT_YES,{3.5,P_CW,0,LOST});
    TIMED("input: late push cannot revive YES",0,"TIMEOUT",8,
          SELECT_YES,{8.1,P_DONE,0});
#undef CANCEL_FROM_APPLY
#undef SELECT_YES
#undef OPEN_APPLY
#undef TIMED
}
static void scripts(void) { display_buffers(); status_scripts(); unknown_version(); car = bad_read = 0;
    input_scripts();
#define SC(name, rc, want, res, ...) { static const int g[] = { __VA_ARGS__ }; script(name, g, sizeof g / sizeof *g, rc, want, res); }
    SC("APPLY, OUI", 0, 1, 10, 6, 0, 1, 0) SC("RESTORE, OUI", 0, 2, 11, 7, 0, 1, 0) SC("APPLY, NON par defaut, CANCEL", 0, 0, 0, 6, 0, 0, 2, 0)
    SC("RESTORE, NON par defaut, CANCEL", 0, 0, 0, 7, 0, 0, 1, 0) SC("CANCEL", 0, 0, 0, 8, 0) SC("rien", 0, 0, 0, 1)
    SC("APPLY, OUI puis retour a NON", 0, 0, 0, 6, 0, 1, -1, 0, 2, 0) SC("option decochee, APPLY refuse", 0, 0, 0, 0, 6, 0, 1, 0)
    SC("APPLY refuse par le writer", 2, 1, 13, 6, 0, 1, 0) SC("APPLY incoherent puis reprise", 5, 3, 11, 6, 0, 1, 0, 0)
    car = 1; SC("CarPlay : APPLY, OUI", 0, 1, 10, 6, 0, 1, 0) SC("CarPlay : RETIRER, OUI", 0, 0, 14, 8, 0, 1, 0)
    if (has_install) { SC("CarPlay : INSTALLER, OUI, OUI", 0, 0, 16, 9, 0, 1, 0, 1, 0) SC("CarPlay : INSTALLER, OUI, NON, CANCEL", 0, 0, 0, 9, 0, 1, 0, 0, 1, 0) SC("CarPlay : INSTALLER, NON, CANCEL", 0, 0, 0, 9, 0, 0, 1, 0)
        bad_read = 1; SC("CarPlay : relecture tronquee, pas d'installation", 0, 0, 0, 9, 0, 1, 0, 1, 0) bad_read = 0; B_mir[7] ^= 1; SC("CarPlay : miroir different, ligne absente", 0, 0, 0, 9, 0, 1, 0, 1, 0) B_mir[7] ^= 1; } }
int main(int ac, char **av) { long n = ac > 1 ? atol(av[1]) : 20000, i, o = ac > 2 ? atol(av[2]) : 0; clock_t c = clock(); double s; car_coded(); scripts(); for (i = 1; i <= n; i++) one(o + i); s = (double)(clock() - c) / CLOCKS_PER_SEC;
    for (i = 0; i < nv; i++) printf("%7ld x %s\n%s", V[i].n, V[i].k, V[i].ex);
    printf("%ld parcours du menu en %.1f s (%.0f/s) ; %d famille(s) de violation\n", runs, s, runs / (s > 0 ? s : 1), nv); return nv ? 1 : 0; }
