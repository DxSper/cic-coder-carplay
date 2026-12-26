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
static void s_ext(int x, const char *s, int sc); static int s_wr(int revert); static void s_text(const char *s);
#define clock_gettime(a,b) s_clock(b)
#define usleep(u) pump(T + (u) / 1e6)
#define sleep(u) pump(T + (u))
#define fopen(a,b) ((FILE *)0)
#define atexit(f) ((void)(f))
#define opendir(p) ((DIR *)0)
#define getenv(n) ((char *)0)
#define pthread_create(a,b,f,d) ((void)(f), g_knob = 1, 0)
#define setenv(a,b,c) 0
#define mkdir(a,b) 0
#define main menu_main
#include "menu_gen.c"
#undef main
#undef fopen
#undef getenv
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
int gf_draw_begin(gf_context_t a) { return 0; }
void gf_draw_end(gf_context_t a) {}
static int xmin, xmax; static void s_ext(int x, const char *s, int sc) { int X = x + (int)strlen(s) * 6 * sc - sc - 1; if (x < xmin) xmin = x; if (X > xmax) xmax = X; } int gf_draw_rect(gf_context_t a, int x, int y, int X, int Y) { if (x < xmin) xmin = x; if (X > xmax) xmax = X; return 0; }
int lmgrComponentConnect(void) { return 0; }
int lmgrComponentDisconnect(void) { return 0; }
int lmgrRegisterDisplayable(int a, int b, int c, int d) { return 0; }
int lmgrUnregisterDisplayable(int a) { return 0; }
int lmgrGetVfb(int a, int o[3]) { o[0] = 1; o[1] = o[2] = -1; return 0; }
int lmgrShowDisplayables(int *a, int b, int c) { return 0; }
/* ---------- pages vues, gestes, oracle ---------- */
enum { P_NONE, P_MENU, P_CW, P_CR, P_WRITING, P_ALARM, P_DONE }; static const char *PN[] = { "rien", "menu", "confirmer CODER", "confirmer RESTAURER", "ecriture", "alarme", "fin" };
static int nseen; static double seen_t[64]; static int pg, vis; static double vis_t; static char big[64];
static struct { double t; int turn, push; } S[64]; static int ns, si;
static char hist[6000]; static unsigned long long rx; static unsigned rnd(unsigned n) { rx ^= rx << 13; rx ^= rx >> 7; rx ^= rx << 17; return (unsigned)(rx >> 20) % n; }
static void h_(const char *f, ...) { va_list a; size_t n = strlen(hist); if (n > 5800) return; va_start(a, f); vsnprintf(hist + n, sizeof hist - n, f, a); va_end(a); }
static void *stopj[5];
static void __attribute__((noinline)) pump(double to) { while (si < ns && S[si].t <= to) { if (S[si].t > T) T = S[si].t; h_("  %.2f %s%d\n", S[si].t, S[si].push ? "APPUI" : "tourne ", S[si].turn); ev_put(S[si].turn, S[si].push); si++; } if (to > T) T = to; if (T > t_end) __builtin_longjmp(stopj, 1); }
static void s_text(const char *s) {
    if (!strcmp(s, "TURN TO NAVIGATE   PUSH TO SELECT") || strstr(s, "SEARCHING KNOB") || strstr(s, "ONLY THE ALL-ON")) pg = P_MENU;
    else if (!strcmp(s, "WRITE CARPLAY CODING")) pg = P_CW; else if (!strcmp(s, "RESTORE ORIGINAL CODING")) pg = P_CR;
    else if (!strcmp(s, "WRITING...") || !strcmp(s, "RESTORING...")) pg = P_WRITING;
    else { static const char *d[] = { "CODING DONE - OK", "ORIGINAL RESTORED", "NOT APPLIED", "ALREADY CODED", "DRY-RUN", "WRITE FAILED", "KEEP IGNITION ON", "ERROR", "CANCELLED", "TIMEOUT" }; unsigned i;
        for (i = 0; i < 10; i++) if (!strcmp(s, d[i])) { pg = i == 6 ? P_ALARM : P_DONE; strcpy(big, s); } } }
int gf_draw_flush(gf_context_t a) { if (block > 0 && !rnd(3)) pump(T + rnd(30) / 10.0 * block); return 0; }
/* seen_t : dates ou la page a l'ecran a ete (re)dessinee apres un appui, l'utilisateur l'a donc revue */
static int seen_ev;
int lmgrUpdateVfb(int c) { int p = 0; for (; seen_ev < g_evr; seen_ev++) p |= g_ev[seen_ev % NEV].push; if (vis != pg) nseen = 0; if ((p || vis != pg) && nseen < 64) seen_t[nseen++] = T; if (vis != pg) { vis = pg; vis_t = T; h_("  %.2f [ecran : %s%s%s]\n", T, PN[pg], pg >= P_ALARM ? " " : "", pg >= P_ALARM ? big : ""); } return 0; }
static struct { char k[160]; char ex[6000]; long n; int len; } V[40]; static int nv;
static void viol(const char *k) { int i; for (i = 0; i < nv && strcmp(V[i].k, k); i++); if (i == nv) { if (nv == 40) return; nv++; strcpy(V[i].k, k); V[i].len = 9999; } V[i].n++; if (ns < V[i].len) { V[i].len = ns; strcpy(V[i].ex, hist); } }
static int wrc[16], nw, last_rc, last_rev, last_alarm;
static int prev_pg; static int go_n; static double prev_t, go_t, go_seen[64];     /* page visible au moment de l'appui qui lance le writer */
static void s_go(double t) { prev_pg = vis; prev_t = vis_t; go_n = nseen; memcpy(go_seen, seen_t, sizeof seen_t); go_t = t; }
static const char *why_not(double v, double e) { int i, yes = 0, pushes = 0;
    for (i = 0; i < si && S[i].t < e - 1e-6; i++) if (S[i].t >= v + 0.3) { if (S[i].push) pushes++; if (S[i].turn) yes = S[i].turn > 0; }
    return e < v + 0.3 ? "appui compte avant que la confirmation soit visible" : pushes ? "confirmation jamais affichee : appuis deja faits sur la precedente" : !yes ? "OUI pas choisi sur la page affichee" : 0; }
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
    rx = seed * 0x9E3779B97F4A7C15ull | 1; for (i = 0; i < 5; i++) rnd(2); T = 0; seen_ev = 0; nseen = 0; si = nw = pg = vis = 0; vis_t = 0; big[0] = hist[0] = 0; last_rc = -9; last_alarm = prev_pg = 0; runs++;
    g_evr = g_evw = 0; g_knob = 0; g_n = 0; g_verdict = -1; g_fd_ro = -1; g_log = 0; block = rnd(3); xmin = 0; xmax = 0;
    for (i = 0; i < 16; i++) wrc[i] = rcs[rnd(10)];
    ns = 3 + rnd(14); for (i = 0; i < ns; i++) { t += rnd(4) ? 0.05 + rnd(8) / 10.0 : 0.05 + rnd(50) / 10.0; S[i].t = t + 0.0037; S[i].push = i && rnd(2); S[i].turn = S[i].push ? 0 : i == 0 ? 6 : rnd(4) ? 1 : -1; }
    t_end = t + 130;   /* 30 s d inactivite + 12 s de page finale + ecriture et blocages */
    if (__builtin_setjmp(stopj)) { if (!last_alarm) viol("le menu ne se ferme jamais"); return; }
    r = menu_main(3, av); h_("  %.2f fin, resultat %d\n", T, r);
    exp = !nw ? 0 : last_rc == 0 ? (last_rev ? 11 : 10) : 13; if (r != exp) viol("resultat final faux");
    if (last_alarm) viol("alarme fermee alors que l'etat reste incoherent");
    if (nw && last_rc != 0 && (!strcmp(big, "CODING DONE - OK") || !strcmp(big, "ORIGINAL RESTORED"))) viol("succes affiche sur un echec");
    if (xmin < 0 || xmax >= 1280) viol("texte hors ecran"); }
int main(int ac, char **av) { long n = ac > 1 ? atol(av[1]) : 20000, i, o = ac > 2 ? atol(av[2]) : 0; clock_t c = clock(); double s; for (i = 1; i <= n; i++) one(o + i); s = (double)(clock() - c) / CLOCKS_PER_SEC;
    for (i = 0; i < nv; i++) printf("%7ld x %s\n%s", V[i].n, V[i].k, V[i].ex);
    printf("%ld parcours du menu en %.1f s (%.0f/s) ; %d famille(s) de violation\n", runs, s, runs / (s > 0 ? s : 1), nv); return nv ? 1 : 0; }
