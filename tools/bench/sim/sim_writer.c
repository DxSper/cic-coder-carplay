/* Simulateur natif de remotehmi_writer.c : le VRAI source du writer, sur une EEPROM et une cle
 * USB en memoire. Une panne est injectee a CHAQUE appel systeme, puis on tente les reprises.
 * Donnees synthetiques. Limites : le modele EEPROM (un write = debut du bloc, flush = durable)
 * vient des mesures VM ; toute violation trouvee ici se confirme sur le banc VM.
 * Build : tools/bench/sim/run.sh   exit 0 = aucune violation
 * Argument N [part total] : N pannes enchainees, sur les etats distincts. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <dirent.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifndef SIGHUP
#define SIGHUP 1
#endif
#ifndef SIGPIPE
#define SIGPIPE 13
#endif
#ifndef SIGQUIT
#define SIGQUIT 3
#endif
/* ---------- systeme de fichiers en memoire ---------- */
#ifndef NF
#define NF 72
#endif
struct ent { char path[112]; unsigned char d[616], dd[616]; int len, dlen, dir, used, dur; }; /* dd/dur = contenu durable */
static struct fs { struct ent e[NF]; } F;
static struct { int used, e; long pos; } FD[32];
enum { NONE, KILL, POWER, KILLMID, POWERMID, ERR1, ERR3, NOSTICK, NOEEP, FULL, SHORT1, SHORT3, BAD1, BADALL, NOFLUSH, LASTK = NOFLUSH };
static const char *FN[] = { "-", "tue", "courant coupe", "tue en plein write", "courant coupe en plein write", "1 erreur EIO", "3 erreurs EIO", "cle retiree", "EEPROM en panne", "cle pleine", "1 transfert partiel", "3 transferts partiels", "1 ecriture EEPROM fausse sans erreur", "ecritures EEPROM fausses sans erreur", "flush mort" };
static int wrong; /* l'ecriture EEPROM en cours reussit mais un octet est faux */
static int sh; /* le transfert en cours est coupe au tiers */
static int f_kind, f_at, nop, last_write_op, hit; static char hit_op[180]; static long now_t;
static void *dead[5]; static char out[16384]; static int outn;
static int is_eep(const char *p) { return !strncmp(p, "/dev/eeprom/", 12); }
static int find(const char *p) { int i; for (i = 0; i < NF; i++) if (F.e[i].used && !strcmp(F.e[i].path, p)) return i; return -1; }
static int mk(const char *p, int dir) {
    int i; for (i = 0; i < NF; i++) if (!F.e[i].used) { memset(&F.e[i], 0, sizeof F.e[i]); snprintf(F.e[i].path, sizeof F.e[i].path, "%s", p); F.e[i].used = 1; F.e[i].dir = dir; F.e[i].dur = dir; return i; }
    fprintf(stderr, "sim: table pleine\n"); exit(9); }
static void put(const char *p, const void *d, int n) { int i = find(p); if (i < 0) i = mk(p, 0); memcpy(F.e[i].d, d, n); memcpy(F.e[i].dd, d, n); F.e[i].len = F.e[i].dlen = n; F.e[i].dur = 1; }
static void die(int power) {
    int i; if (power) for (i = 0; i < NF; i++) if (F.e[i].used && !F.e[i].dir) {
        if (!F.e[i].dur) F.e[i].used = 0; else { memcpy(F.e[i].d, F.e[i].dd, 616); F.e[i].len = F.e[i].dlen; } }
    __builtin_longjmp(dead, 1); }
/* 1 = cet appel doit echouer */
static int op(const char *name, const char *p, int e, const void *b, long n) {
    int k = nop++, bad = 0; sh = wrong = 0;
    if (f_kind == NONE || k < f_at) return 0;
    if (f_kind <= POWERMID) {
        if (k != f_at) return 0;
        snprintf(hit_op, sizeof hit_op, "%s %s", name, p); hit = 1;
        if (f_kind >= KILLMID) { if (!b || n < 2) { hit = 0; f_kind = NONE; return 0; }
            { int m = (int)(n / 3); memcpy(F.e[e].d, b, m); if (F.e[e].len < m) F.e[e].len = m;
              if (f_kind == POWERMID) { memcpy(F.e[e].dd, b, m); if (F.e[e].dlen < m) F.e[e].dlen = m; F.e[e].dur = 1; } } }
        die(f_kind == POWER || f_kind == POWERMID); }
    if (f_kind == SHORT1 || f_kind == SHORT3) { if (k < f_at + (f_kind == SHORT1 ? 1 : 3) && (b || !strcmp(name, "read"))) { if (!hit) snprintf(hit_op, sizeof hit_op, "%s %s", name, p); hit = sh = 1; } return 0; }
    if (f_kind == BAD1 || f_kind == BADALL) { if ((k == f_at || f_kind == BADALL) && b && is_eep(p)) { if (!hit) snprintf(hit_op, sizeof hit_op, "%s %s", name, p); hit = wrong = 1; } return 0; }
    if (f_kind == NOFLUSH) { if (!strcmp(name, "flush")) { if (!hit) snprintf(hit_op, sizeof hit_op, "%s %s", name, p); hit = 1; return 1; } return 0; }
    if (f_kind == FULL) { if (b && !is_eep(p)) { if (!hit) snprintf(hit_op, sizeof hit_op, "%s %s", name, p); hit = 1; errno = ENOSPC; return 1; } return 0; }
    if (f_kind == ERR1) bad = k == f_at; else if (f_kind == ERR3) bad = k < f_at + 3;
    else if (f_kind == NOSTICK) bad = !is_eep(p); else if (f_kind == NOEEP) bad = is_eep(p);
    if (bad) { if (!hit) snprintf(hit_op, sizeof hit_op, "%s %s", name, p); hit = 1; errno = EIO; }
    return bad; }
static int s_open(const char *p, int fl, ...) {
    int e, i; if (op("open", p, 0, 0, 0)) return -1; e = find(p);
    if (e < 0) { char q[400]; char *s; if (!(fl & O_CREAT)) { errno = ENOENT; return -1; }
        snprintf(q, sizeof q, "%s", p); s = strrchr(q, '/'); *s = 0; if (find(q) < 0) { errno = ENOENT; return -1; } e = mk(p, 0); }
    if (fl & O_TRUNC) F.e[e].len = 0;
    for (i = 3; i < 32; i++) if (!FD[i].used) { FD[i].used = 1; FD[i].e = e; FD[i].pos = 0; return i; }
    fprintf(stderr, "sim: fuite de descripteurs\n"); exit(9); }
#define P(fd) F.e[FD[fd].e].path
static int s_close(int fd) { int b = op("close", P(fd), 0, 0, 0); FD[fd].used = 0; return b ? -1 : 0; }
static long s_read(int fd, void *b, size_t n) { struct ent *x = &F.e[FD[fd].e]; long k = x->len - FD[fd].pos; if (op("read", x->path, 0, 0, 0)) return -1; if (k > (long)n) k = (long)n; if (k < 0) k = 0; if (sh) k = (k + 2) / 3; memcpy(b, x->d + FD[fd].pos, k); FD[fd].pos += k; return k; }
static long s_write(int fd, const void *b, size_t n) { struct ent *x = &F.e[FD[fd].e]; long o = is_eep(x->path) ? 0 : FD[fd].pos;
    if (op("write", x->path, FD[fd].e, b, (long)n)) return -1; if (sh) n = (n + 2) / 3; memcpy(x->d + o, b, n); if (wrong) x->d[o + n / 2] ^= 0x5A; if (x->len < o + (long)n) x->len = (int)(o + n); FD[fd].pos = o + (long)n; return (long)n; }
static void sync_e(struct ent *x) { memcpy(x->dd, x->d, 616); x->dlen = x->len; x->dur = 1; }
static int s_fsync(int fd) { if (op("fsync", P(fd), 0, 0, 0)) return -1; sync_e(&F.e[FD[fd].e]); return 0; }
static int s_devctl(int fd) { if (op("flush", P(fd), 0, 0, 0)) return EIO; sync_e(&F.e[FD[fd].e]); return 0; }
static int s_mkdir(const char *p) { if (op("mkdir", p, 0, 0, 0)) return -1; { char q[400]; char *z; if (find(p) >= 0) { errno = EEXIST; return -1; } snprintf(q, sizeof q, "%s", p); z = strrchr(q, '/'); *z = 0; if (find(q) < 0) { errno = ENOENT; return -1; } } mk(p, 1); return 0; }
static int s_unlink(const char *p) { int e; if (op("unlink", p, 0, 0, 0)) return -1; if ((e = find(p)) < 0) { errno = ENOENT; return -1; } F.e[e].used = 0; return 0; }
static int s_rename(const char *a, const char *b) { int e, g; if (op("rename", a, 0, 0, 0)) return -1; if ((e = find(a)) < 0) { errno = ENOENT; return -1; } if ((g = find(b)) >= 0) F.e[g].used = 0; snprintf(F.e[e].path, sizeof F.e[e].path, "%s", b); return 0; }
static int s_stat(const char *p, struct stat *st) { int e; if (op("stat", p, 0, 0, 0)) return -1; if ((e = find(p)) < 0) { errno = ENOENT; return -1; } memset(st, 0, sizeof *st); st->st_size = F.e[e].len; st->st_mode = F.e[e].dir ? S_IFDIR : S_IFREG; return 0; }
static char od[400]; static int oi; static struct dirent ode;
static DIR *s_opendir(const char *p) { if (op("opendir", p, 0, 0, 0)) return 0; if (find(p) < 0) { errno = ENOENT; return 0; } snprintf(od, sizeof od, "%s/", p); oi = 0; return (DIR *)od; }
static struct dirent *s_readdir(void) { size_t n = strlen(od); for (; oi < NF; oi++) if (F.e[oi].used && !strncmp(F.e[oi].path, od, n) && !strchr(F.e[oi].path + n, '/')) { snprintf(ode.d_name, sizeof ode.d_name, "%s", F.e[oi++].path + n); return &ode; } return 0; }
static int s_vprintf(const char *f, va_list a) { int k = vsnprintf(out + outn, sizeof out - outn, f, a); if (k > 0) outn += k; if (outn > (int)sizeof out - 600) outn = (int)sizeof out - 600; return k; }
static char *s_getenv(const char *n) { return !strcmp(n, "CIC_USB_DIR") ? (char *)"/u" : 0; }
#define open s_open
#define close(f) s_close(f)
#define read(f,b,n) s_read(f,b,n)
#define write(f,b,n) s_write(f,b,n)
#define fsync(f) s_fsync(f)
#define devctl(f,c,d,n,i) s_devctl(f)
#define mkdir(p,m) s_mkdir(p)
#define unlink(p) s_unlink(p)
#define rename(a,b) s_rename(a,b)
#define stat(p,s) s_stat(p,s)
#define opendir(p) s_opendir(p)
#define readdir(d) s_readdir()
#define closedir(d) ((void)(d))
#define fopen(p,m) ((void)(p), (FILE *)0)
#define fileno(f) 0
#define vprintf(f,a) s_vprintf(f,a)
#define putchar(c) (out[outn++] = (c), out[outn] = 0)
#define getenv(n) s_getenv(n)
#define usleep(u) ((void)0)
#define time(t) ((time_t)now_t)
#define signal(a,b) ((void)0)
/* la vraie signature, memorisee par contenu : la reduction bit a bit coute ~50 ms par appel */
static void ncd_sign_real(const unsigned char *c, unsigned char *sig);
static void ncd_sign_132(const unsigned char *c, unsigned char *sig) {
    static struct { unsigned char in[648], out[132]; int used; } T[4096]; unsigned h = 2166136261u; int i, k;
    for (i = 0; i < 648; i++) h = (h ^ c[i]) * 16777619u;
    for (k = 0; k < 4096; k++) { i = (h + k) & 4095; if (T[i].used && !memcmp(T[i].in, c, 648)) { memcpy(sig, T[i].out, 132); return; } if (!T[i].used) break; }
    ncd_sign_real(c, sig); if (k < 4096) { memcpy(T[i].in, c, 648); memcpy(T[i].out, sig, 132); T[i].used = 1; } }
#define main writer_main
#include "writer_gen.c"          /* remotehmi_writer.c, variables locales static rendues automatiques */
#undef main
#undef putchar
/* ---------- voitures et controle ---------- */
#define M "/dev/eeprom/Coding/Cod_Master/"
struct car { unsigned char o[648], c[648], os[132], cs[132]; } A, B2;
static void car_make(struct car *c, unsigned seed, int customized) {
    static const unsigned char hdr[8] = { 5, 0, 0, 0, 0xF9, 7, 6, 0x3B }; int i;
    for (i = 0; i < 648; i++) { seed = seed * 1103515245u + 12345u; c->o[i] = (unsigned char)(seed >> 16); }
    memcpy(c->o + 640, hdr, 8); c->o[19] = 0x44; c->o[49] &= ~0x08; c->o[56] &= ~0x04; c->o[56] |= 0x40; c->o[3] |= 0x40;
    if (customized) {
        /* 007_006_059, group 3000: CDMM_USB_COVER_ART and COMFORT_OPENING.
         * The latter shares byte 19 with REMOTE_HMI and A4A. */
        c->o[18] ^= 0x02;
        c->o[19] ^= 0x02;
    }
    ncd_sign_132(c->o, c->os); ncd_apply_and_sign(c->o, catalog_find("007_006_059"), c->c, c->cs); }
static void car_load(const struct car *c) {
    put(EEP_MASTER, c->o, 120); put(M "ExBox", c->o + 120, 120); put(M "Audio_System", c->o + 240, 120); put(M "Telefon_Telematik_Online", c->o + 360, 80);
    put(M "System_Adjustment", c->o + 440, 100); put(M "APIX", c->o + 540, 100); put(M "CAF_ID", c->o + 640, 8); put(EEP_SIG, c->os, 132); put(EEP_BACKUP, c->o, 120); }
static void stick_new(void) { static unsigned char z[616]; memset(&F, 0, sizeof F); mk("/u", 1); mk("/u/CFW", 1); mk("/u/MFI", 1); put("/u/MFI/identity.pk8", z, 67); put("/u/MFI/certificate.p7b", z, 607); }
static const struct car *CAR = &A;
static int blk(const char *p, const unsigned char *o, const unsigned char *c, int n, int dur) { int e = find(p); const unsigned char *d = dur ? F.e[e].dd : F.e[e].d; return !memcmp(d, o, n) ? 0 : !memcmp(d, c, n) ? 1 : 2; }
static int state_(int dur) { return blk(EEP_MASTER, CAR->o, CAR->c, 120, dur) * 9 + blk(EEP_SIG, CAR->os, CAR->cs, 132, dur) * 3 + blk(EEP_BACKUP, CAR->o, CAR->c, 120, dur); }
#define ORIG 0
#define CODE 13
static const char *lab(int s) { static char r[4][32]; static int i; static const char *n[] = { "orig", "code", "AUTRE" }; i = (i + 1) & 3; snprintf(r[i], 32, "%s/%s/%s", n[s / 9], n[s / 3 % 3], n[s % 3]); return r[i]; }
static long runs;
/* -1 = mort en route, sinon rc */
static int run(char m, int kind, int at) {
    char *a[] = { "w", m == 'W' ? "write-signed" : "revert", "--arm", 0 }; int rc;
    memset(FD, 0, sizeof FD); memset(g_usb, 0, sizeof g_usb); g_log = 0; outn = 0; out[0] = 0; nop = 0; hit = 0; f_kind = kind; f_at = at; runs++;
    if (__builtin_setjmp(dead)) return -1;
    rc = writer_main(3, a); return rc; }
/* un octet ni d'origine ni code : le writer refuse alors toute restauration (limite connue, comptee a part) */
static long limits;
static int garbage(void) { const unsigned char *h = F.e[find(EEP_MASTER)].d, *g = F.e[find(EEP_SIG)].d; int i;
    for (i = 0; i < 120; i++) if (h[i] != CAR->o[i] && h[i] != CAR->c[i]) return 1; for (i = 0; i < 132; i++) if (g[i] != CAR->os[i] && g[i] != CAR->cs[i]) return 1; return 0; }
/* ---------- violations, une ligne par famille ---------- */
#define NV 400
static struct { char key[200], ex[400]; long n; } V[NV]; static int nv;
static void viol(const char *key, const char *fmt, ...) {
    int i; va_list ap; for (i = 0; i < nv; i++) if (!strcmp(V[i].key, key)) { V[i].n++; return; }
    if (nv == NV) return; snprintf(V[nv].key, 200, "%s", key); va_start(ap, fmt); vsnprintf(V[nv].ex, 400, fmt, ap); va_end(ap); V[nv++].n = 1; }
/* le rc dit-il la verite ? */
static int truth(char m, int rc, int before, char *why) {
    int s = state_(0), d = state_(1), want = m == 'W' ? CODE : ORIG; why[0] = 0;
    if (rc < 0) return 1;
    if (rc == 0 && s != want) sprintf(why, "%c rc=0 mais etat %s", m, lab(s));
    else if (rc == 0 && d != want) sprintf(why, "%c rc=0 mais non durable %s", m, lab(d));
    else if (rc >= 1 && rc <= 4 && s != before) sprintf(why, "%c rc=%d mais etat change %s -> %s", m, rc, lab(before), lab(s));
    else if (rc == 3 && m == 'W' && s != CODE) sprintf(why, "W rc=3 deja code mais etat %s", lab(s));
    else if (rc == 5 && !hit) sprintf(why, "%c rc=5 sans panne", m);
    return !why[0]; }
static void explore(const char *pre, char m, int clock_reset) {
    static struct fs s0, s1; static const char *tails[] = { "R", "WR", "RR", "WWR", "RWR" }; const char *q; char why[200], key[200]; int total, kind, at, t, before;
    stick_new(); car_load(CAR); now_t = 1000; for (q = pre; *q; q++) { run(*q, NONE, 0); now_t += 60; }
    s0 = F; before = state_(0); run(m, NONE, 0); total = nop;
    for (kind = KILL; kind <= LASTK; kind++) for (at = 0; at < total; at++) {
        int rc, st; long t1; char hop[180];
        F = s0; now_t = 5000; rc = run(m, kind, at); if (!hit) continue; snprintf(hop, sizeof hop, "%s", hit_op); st = state_(0);
        if (!truth(m, rc, before, why)) { snprintf(key, 200, "[%s] %s", FN[kind], why); viol(key, "%s%c, panne au point %d (%s)", pre, m, at, hop); }
        if (at == 0 && (kind == NOFLUSH || kind == FULL) && (st != before || rc == 5)) { snprintf(key, 200, "[%s des le depart] la voiture a ete touchee : rc=%d", FN[kind], rc); viol(key, "%s%c -> %s", pre, m, lab(st)); }
        s1 = F; t1 = clock_reset ? 10 : 6000;
        for (t = 0; t < 5; t++) { int r = 0, b = 0; F = s1; now_t = t1;
            for (q = tails[t]; *q; q++, now_t += 60) { b = state_(0); r = run(*q, NONE, 0);
                if (!truth(*q, r, b, why)) { snprintf(key, 200, "[reprise] %s", why); viol(key, "%s%c + %s au point %d (%s) -> %s, puis %s%s", pre, m, FN[kind], at, hop, lab(st), tails[t], clock_reset ? " (horloge repartie)" : ""); } }
            if (r == 2 && garbage()) limits++; else if (state_(0) != ORIG) { snprintf(key, 200, "[final] apres %s, revert ne restaure pas : rc=%d", m == 'W' ? "panne au codage" : "panne au revert", r);
                viol(key, "%s%c + %s au point %d (%s) -> %s, puis %s -> %s%s", pre, m, FN[kind], at, hop, lab(st), tails[t], lab(state_(0)), clock_reset ? " (horloge repartie)" : ""); } } } }
static void plain(const char *seq, int step) { const char *q; char why[200], key[200]; int b, rc = 0;
    stick_new(); car_load(CAR); now_t = 100000; for (q = seq; *q; q++, now_t += step) { b = state_(0); rc = run(*q, NONE, 0); if (!truth(*q, rc, b, why)) { snprintf(key, 200, "[sans panne] %s", why); viol(key, "sequence %s, horloge %+d s", seq, step); } }
    if (seq[strlen(seq) - 1] == 'R' && strchr(seq, 'W') && state_(0) != ORIG) { snprintf(key, 200, "[sans panne] revert ne restaure pas : rc=%d", rc); viol(key, "sequence %s, horloge %+d s -> %s", seq, step, lab(state_(0))); } }
static void two_cars(long ta, long tb) { char why[200], key[200]; int rc, b;
    stick_new(); CAR = &A; car_load(&A); now_t = ta; run('W', NONE, 0);
    CAR = &B2; car_load(&B2); now_t = tb; run('W', NONE, 0); now_t = tb + 60; b = state_(0); rc = run('R', NONE, 0);
    if (!truth('R', rc, b, why) || state_(0) != ORIG) { snprintf(key, 200, "[deux voitures, meme cle] revert de la voiture B : rc=%d", rc);
        viol(key, "sauvegarde A a t=%ld, B a t=%ld ; B finit en %s%s", ta, tb, lab(state_(0)), blk(EEP_MASTER, A.o, A.c, 120, 0) == 0 ? " = CODAGE DE LA VOITURE A" : ""); }
    CAR = &A; }
/* ---------- etats que le revert doit refuser sans rien ecrire ---------- */
static void setb(const char *p, const void *d, int n) { put(p, d, n); }
static void must_refuse(const char *what) { char key[200]; int b = state_(0), rc; static struct fs s; s = F; rc = run('R', NONE, 0);
    if (rc != 2 || memcmp(F.e[find(EEP_MASTER)].d, s.e[find(EEP_MASTER)].d, 120) || memcmp(F.e[find(EEP_SIG)].d, s.e[find(EEP_SIG)].d, 132) || memcmp(F.e[find(EEP_BACKUP)].d, s.e[find(EEP_BACKUP)].d, 120)) {
        snprintf(key, 200, "[refus attendu] %s : rc=%d", what, rc); viol(key, "%s -> %s", lab(b), lab(state_(0))); } }
static void refusals(void) { struct car C; unsigned char h[120], g[132]; int i;
    /* deux origines signees differentes, meme cible : impossible de savoir laquelle rendre */
    stick_new(); CAR = &A; car_load(&A); now_t = 1000; run('W', NONE, 0);
    C = A; for (i = 0; i < 120; i++) if (A.o[i] != A.c[i]) { C.o[i] = A.o[i] ^ ((A.o[i] ^ A.c[i]) & -(A.o[i] ^ A.c[i])); if (memcmp(C.o, A.c, 120)) break; C.o[i] = A.o[i]; }
    ncd_sign_132(C.o, C.os); setb(EEP_MASTER, C.o, 120); setb(EEP_BACKUP, C.o, 120); setb(EEP_SIG, C.os, 132); now_t = 2000;
    if (run('W', NONE, 0) == 0 && state_(0) == CODE) { now_t = 3000; must_refuse("deux origines possibles"); } else viol("SIM : deux origines non construit", "%s", lab(state_(0)));
    /* voiture recodee ailleurs apres notre codage : HMI inconnu, signature valide */
    stick_new(); car_load(&A); now_t = 1000; run('W', NONE, 0); C = A; C.c[100] ^= 0x21; ncd_sign_132(C.c, C.cs);
    setb(EEP_MASTER, C.c, 120); setb(EEP_BACKUP, C.c, 120); setb(EEP_SIG, C.cs, 132); now_t = 2000; must_refuse("voiture recodee ailleurs");
    /* HMI inconnu sous notre signature, puis signature inconnue sous notre HMI */
    setb(EEP_SIG, A.cs, 132); must_refuse("HMI inconnu"); setb(EEP_MASTER, A.c, 120); setb(EEP_BACKUP, A.c, 120); setb(EEP_SIG, C.cs, 132); must_refuse("Signature inconnue");
    (void)h; (void)g; }
/* ---------- pannes enchainees : largeur d'abord sur les etats DISTINCTS (cle + EEPROM) ---------- */
#define HN (1 << 20)
static unsigned long long HS[HN];
static int seen(int salt) { unsigned long long h = 1469598103934665603ull + salt, *q; int i, j; const char *c;
#define H(x) (h = (h ^ (unsigned char)(x)) * 1099511628211ull)
    for (i = 0; i < NF; i++) { struct ent *x = &F.e[i]; if (!x->used) continue; for (c = x->path; *c; c++) H(*c); H(0); H(x->dir); H(x->dur); H(x->len); H(x->len >> 8);
        for (j = 0; j < x->len; j++) H(x->d[j]); if (x->dur) { H(x->dlen); H(x->dlen >> 8); for (j = 0; j < x->dlen; j++) H(x->dd[j]); } }
    if (!h) h = 1; for (i = (int)(h & (HN - 1)), j = 0; j < HN; j++, i = (i + 1) & (HN - 1)) { q = &HS[i]; if (*q == h) return 1; if (!*q) { *q = h; return 0; } }
    fprintf(stderr, "sim: table des etats pleine\n"); exit(9); }
struct node { struct fs f; char how[300]; };
/* cle ecrite par l'ancien writer : pas de Signature.mod.bin a cote de la sauvegarde */
static void legacy(void) { int i; size_t n; for (i = 0; i < NF; i++) if (F.e[i].used && !strncmp(F.e[i].path, "/u/BACKUP/", 10) && F.e[i].path[10] >= '0' && F.e[i].path[10] <= '9' && (n = strlen(F.e[i].path)) > 18 && !strcmp(F.e[i].path + n - 17, "Signature.mod.bin")) F.e[i].used = 0; }
static long deep(int depth, int old, int shard, int nsh) {
    static const char *tails[] = { "R", "WR" }; static struct fs s1; struct node *cur, *nxt; int nc = 1, nn, cap, lv, i, k, at, total, t, before; long uniq = 0; const char *q, *m; char why[200], key[200], how[300];
    memset(HS, 0, sizeof HS); cur = malloc(sizeof *cur); stick_new(); car_load(CAR); cur[0].f = F; cur[0].how[0] = 0;
    for (lv = 1; lv <= depth; lv++) { cap = 64; nn = 0; nxt = malloc(cap * sizeof *nxt);
        for (i = 0; i < nc; i++) { if (lv == depth && i % nsh != shard) continue;
          for (m = "WR"; *m; m++) { F = cur[i].f; before = state_(0); now_t = lv * 1000; run(*m, NONE, 0); total = nop;
            for (k = NONE; k <= LASTK; k++) for (at = 0; at < (k ? total : 1); at++) { int rc;
                F = cur[i].f; now_t = lv * 1000; rc = run(*m, k, at); if (k && !hit) continue;
                snprintf(how, sizeof how, "%s%s%c", cur[i].how, lv > 1 ? " ; " : "", *m); if (k) snprintf(how + strlen(how), sizeof how - strlen(how), " %s @%d (%.60s)", FN[k], at, hit_op);
                if (!truth(*m, rc, before, why)) { snprintf(key, 200, "[%d pannes%s] %s", lv, old ? ", vieille cle" : "", why); viol(key, "%s", how); }
                if (old && lv == 1) legacy();
                if (seen(0)) continue; uniq++; s1 = F;
                for (t = 0; t < 2; t++) { int r = 0, b; F = s1; now_t = 100000;
                    for (q = tails[t]; *q; q++, now_t += 60) { b = state_(0); r = run(*q, NONE, 0); if (!truth(*q, r, b, why)) { snprintf(key, 200, "[reprise, %d pannes%s] %s", lv, old ? ", vieille cle" : "", why); viol(key, "%s ; puis %s", how, tails[t]); } }
                    if (r == 2 && garbage()) limits++; else if (state_(0) != ORIG) { int z = state_(0); F = s1; snprintf(key, 200, "[final, %d pannes%s] %s ne restaure pas : rc=%d", lv, old ? ", vieille cle" : "", tails[t], r); viol(key, "%s -> %s ; puis %s -> %s", how, lab(state_(0)), tails[t], lab(z)); } }
                if (lv < depth) { if (nn == cap) nxt = realloc(nxt, (cap *= 2) * sizeof *nxt); nxt[nn].f = s1; snprintf(nxt[nn].how, 300, "%s", how); nn++; } } } }
        free(cur); cur = nxt; nc = nn; }
    free(cur); return uniq; }
int main(int ac, char **av) {
    int i, j, n; clock_t t0 = clock(); double s; car_make(&A, 1, 0); car_make(&B2, 2, 0); setvbuf(stdout, 0, _IONBF, 0);
    {
        struct car user;
        unsigned char expected[120];
        car_make(&user, 1, 1);
        memcpy(expected, user.o, sizeof expected);
        expected[19] = 0xce;  /* 0x46 plus the two target fields */
        expected[49] |= 0x08;
        expected[56] |= 0x04; /* SVS and CONNECTED_DRIVE already on */
        stick_new(); car_load(&user); now_t = 1;
        if (run('W', NONE, 0) != 0 ||
            memcmp(F.e[find(EEP_MASTER)].dd, expected, sizeof expected) ||
            memcmp(F.e[find(EEP_BACKUP)].dd, expected, sizeof expected)) {
            puts("FAIL: customized HMI refused or unrelated settings changed");
            return 1;
        }
        puts("PASS: customized HMI preserves CDMM_USB_COVER_ART and COMFORT_OPENING");
    }
    /* controle du simulateur : le chemin nominal doit marcher */
    stick_new(); car_load(&A); now_t = 1; if (state_(0) != ORIG || run('W', NONE, 0) != 0 || state_(0) != CODE) { printf("SIM INVALIDE : codage nominal\n%s\n", out); return 9; }
    now_t = 2; if (run('R', NONE, 0) != 0 || state_(0) != ORIG) { printf("SIM INVALIDE : revert nominal\n%s\n", out); return 9; }
    /* toutes les suites de 1 a 6 lancements, horloge avant / figee / arriere */
    if (ac > 1) { int d = atoi(av[1]), sd = ac > 3 ? atoi(av[2]) : 0, ns = ac > 3 ? atoi(av[3]) : 1; long u = deep(d, 0, sd, ns), v = deep(d, 1, sd, ns); printf("profondeur %d : %ld + %ld etats distincts\n", d, u, v); goto end; }
    for (n = 1; n <= 6; n++) for (i = 0; i < 1 << n; i++) { char q[8]; for (j = 0; j < n; j++) q[j] = i >> j & 1 ? 'R' : 'W'; q[n] = 0; plain(q, 60); plain(q, 0); plain(q, -60); }
    refusals();
    two_cars(1000, 2000); two_cars(2000, 1000); two_cars(1000, 1000);
    /* B identique a A sauf un octet HMI non code */
    B2 = A; B2.o[100] ^= 0x11; ncd_sign_132(B2.o, B2.os); ncd_apply_and_sign(B2.o, catalog_find("007_006_059"), B2.c, B2.cs);
    two_cars(1000, 2000); two_cars(2000, 1000); two_cars(1000, 1000);
    for (i = 0; i < 2; i++) { explore("", 'W', i); explore("W", 'R', i); explore("W", 'W', i); explore("WR", 'W', i); }
end:
    s = (double)(clock() - t0) / CLOCKS_PER_SEC;
    for (i = 0; i < nv; i++) printf("%7ld x %s\n            ex: %s\n", V[i].n, V[i].key, V[i].ex);
    printf("%ld lancements du writer en %.1f s (%.0f/s) ; %d famille(s) de violation\n", runs, s, runs / (s > 0 ? s : 1), nv); (void)ac; (void)av;
    if (limits) printf("limite connue : %ld reprises refusees car un octet EEPROM n'est ni d'origine ni code\n", limits);
    return nv ? 1 : 0; }
