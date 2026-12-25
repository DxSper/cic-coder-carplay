/*
 * dxknob_probe.c  -- READ-ONLY iDrive-knob offset finder for the interactive menu.
 *
 * Mechanism (= instmenu / our proven voie-B introspection, but READ ONLY):
 *   1) find HmiMain pid, open /proc/<pid>/as  O_RDONLY  (never O_RDWR here).
 *   2) DCMD_PROC_MAPINFO -> enumerate mappings.
 *   3) scan readable mappings for the little-endian 4-byte value of the
 *      CccsRotaryEncoder vtable VA (0x0920c86c) and CccsPushButton (0x0920c828).
 *      A word == vtable VA at object offset 0 => that address is a live object base.
 *   4) poll each candidate's member window [base .. base+WIN] every POLL_MS for
 *      DUR seconds; print every 4-byte member whose value CHANGED since the last
 *      sample. The user turns the knob -> the "turn" member flips; pushes -> the
 *      "push" member flips. This pins turn-vs-push offsets WITHOUT inference.
 *
 * SAFETY: opens /proc/<pid>/as read-only, only lseek+read. No write, no devctl
 * other than the read-only MAPINFO/MAPDEBUG queries. Cannot alter HmiMain.
 *
 * Build (SH4, QNX 6.3.0, little-endian -ml), link -lsocket not needed:
 *   sh-...-gcc -std=gnu99 -Os -m4 -ml -D_QNX_SOURCE dxknob_probe.c -o dxknob_probe
 *
 * Run (on the car, later, with explicit user GO):
 *   DXKNOB_LOG=/fs/usb0 ./dxknob_probe [dur_s=30] [win=0x80]
 *   -> turn the knob a few clicks each way, then push it, during the window.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <dirent.h>
#include <devctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/procfs.h>
#include <sys/mman.h>

#define MAX_MAPS   1024
#define MAX_CAND   32
#define WIN_DEF    0x80          /* member window bytes dumped per object */
#define POLL_MS    120
#define DUR_DEF    30

/* An object vptr points at _ZTV symbol + 8 (Itanium ABI: offset-to-top + typeinfo come first).
 * The bare symbol value (0x0920c86c / 0x0920c828) only matches GOT slots, never an object. */
/* --- RE anchors from HmiMain.elf (build B1107-501-1123S/C1A), -ml little-endian --- */
#define VT_ROTARY  0x0920c874UL  /* _ZTVN24CPxyCentralControlSystem17CccsRotaryEncoderE */
#define VT_PUSH    0x0920c830UL  /* CccsPushButton */

static FILE *g_log = NULL;
static void lg(const char *fmt, ...){
    va_list ap; char line[512];
    va_start(ap, fmt); vsnprintf(line, sizeof line, fmt, ap); va_end(ap);
    fputs(line, stdout); fputc('\n', stdout); fflush(stdout);
    if (g_log){ fputs(line, g_log); fputc('\n', g_log); fflush(g_log); }
}

static int proc_name(int pid, char *path, int sz, unsigned long *base){
    char p[64]; int fd, r; struct { procfs_debuginfo info; char buff[512]; } di;
    snprintf(p, sizeof p, "/proc/%d/as", pid); fd = open(p, O_RDONLY); if (fd < 0) return -1;
    memset(&di, 0, sizeof di); di.info.vaddr = 0;
    r = devctl(fd, DCMD_PROC_MAPDEBUG_BASE, &di, sizeof di, NULL); close(fd);
    if (r != EOK){ errno = r; return -1; }
    strncpy(path, di.info.path, sz - 1); path[sz - 1] = '\0';
    if (base) *base = (unsigned long)di.info.vaddr; return 0;
}

static int find_hmimain(void){
    DIR *d; struct dirent *de; int pid = -1; char path[512]; unsigned long b = 0;
    d = opendir("/proc"); if (!d) return -1;
    while ((de = readdir(d))){ int q;
        if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
        q = atoi(de->d_name); if (q <= 0) continue;
        if (proc_name(q, path, sizeof path, &b) != 0) continue;
        if (strstr(path, "HmiMain")){ pid = q; break; } }
    closedir(d); return pid;
}

/* read 4 bytes little-endian at va from fd (read-only). returns 0 ok */
static int __attribute__((unused)) rd_u32(int fd, off_t va, unsigned long *out){
    unsigned char b[4]; long rd = 0, n;
    if (lseek(fd, va, SEEK_SET) == (off_t)-1) return -1;
    while (rd < 4){ n = read(fd, b + rd, (size_t)(4 - rd)); if (n <= 0) break; rd += n; }
    if (rd != 4) return -1;
    *out = (unsigned long)b[0] | ((unsigned long)b[1] << 8)
         | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
    return 0;
}

static off_t     g_cand[MAX_CAND];
static unsigned long g_cvt[MAX_CAND];     /* which vtable this candidate matched */
static int       g_ncand = 0;

/* Live objects sit in ordinary writable RAM (heap / .data). Never read device registers
 * (MAP_PHYS / uncached mappings: a read there can hang the unit), and skip read-only
 * segments, where the vtable value is only a literal and not an object. */
#define SCAN_CHUNK 0x10000
static void scan_candidates(int fd){
    static unsigned char buf[SCAN_CHUNK];
    procfs_mapinfo *maps; int num = 0, got, i;
    if (devctl(fd, DCMD_PROC_MAPINFO, NULL, 0, &num) != EOK || num <= 0) return;
    if (num > MAX_MAPS) num = MAX_MAPS;
    maps = calloc(num, sizeof *maps); if (!maps) return;
    got = num;
    if (devctl(fd, DCMD_PROC_MAPINFO, maps, num * sizeof *maps, &got) != EOK) got = 0;
    if (got > num) got = num;
    for (i = 0; i < got && g_ncand < MAX_CAND; i++){
        unsigned long va = (unsigned long)maps[i].vaddr, sz = (unsigned long)maps[i].size, off;
        unsigned long fl = (unsigned long)maps[i].flags;
        if (!(fl & PROT_READ) || !(fl & PROT_WRITE) || (fl & (MAP_PHYS | PROT_NOCACHE))) continue;
        for (off = 0; off < sz && g_ncand < MAX_CAND; off += SCAN_CHUNK){
            unsigned long want = sz - off < SCAN_CHUNK ? sz - off : SCAN_CHUNK, pos; long rd = 0, n;
            if (lseek(fd, (off_t)(va + off), SEEK_SET) == (off_t)-1) break;
            while (rd < (long)want){ n = read(fd, buf + rd, (size_t)(want - rd)); if (n <= 0) break; rd += n; }
            for (pos = 0; pos + 4 <= (unsigned long)rd && g_ncand < MAX_CAND; pos += 4){
                unsigned long w = *(unsigned long *)(buf + pos);
                if (w == VT_ROTARY || w == VT_PUSH){
                    g_cvt[g_ncand] = w; g_cand[g_ncand] = (off_t)(va + off + pos); g_ncand++;
                }
            }
        }
    }
    free(maps);
}

int main(int argc, char **argv){
    int dur = DUR_DEF, win = WIN_DEF, pid, fd, i, j, ticks, t, ncol;
    const char *logdir; char lp[320];
    unsigned long *snap;   /* flat [g_ncand * ncol], ncol = win/4 */

    if (argc > 1) dur = atoi(argv[1]); if (dur <= 0) dur = DUR_DEF;
    if (argc > 2) win = (int)strtol(argv[2], NULL, 0); if (win <= 0 || win > 0x400) win = WIN_DEF;
    win &= ~3;             /* 4-byte aligned */
    ncol = win / 4;

    logdir = getenv("DXKNOB_LOG");
    if (logdir && logdir[0]){ snprintf(lp, sizeof lp, "%s/DXKNOB.TXT", logdir); g_log = fopen(lp, "a"); }

    lg("================= dxknob_probe (READ-ONLY) epoch=%ld =================", (long)time(NULL));
    lg("cherche vtable rotary=0x%08lX push=0x%08lX  (dur=%ds win=0x%x poll=%dms)",
       VT_ROTARY, VT_PUSH, dur, win, POLL_MS);

    pid = find_hmimain();
    if (pid < 0){ lg("ABORT: HmiMain introuvable dans /proc"); if (g_log) fclose(g_log); return 1; }
    lg("HmiMain pid=%d", pid);

    { char p[64]; snprintf(p, sizeof p, "/proc/%d/as", pid); fd = open(p, O_RDONLY); }
    if (fd < 0){ lg("ABORT: open /proc/%d/as O_RDONLY: %s", pid, strerror(errno)); if (g_log) fclose(g_log); return 1; }

    scan_candidates(fd);
    lg("candidats objets (vtable@+0) = %d", g_ncand);
    for (i = 0; i < g_ncand; i++)
        lg("  cand[%d] base=0x%08lX  vtable=0x%08lX (%s)", i, (unsigned long)g_cand[i],
           g_cvt[i], g_cvt[i] == VT_ROTARY ? "ROTARY" : "PUSH");
    if (g_ncand <= 0){ lg("aucun objet encodeur live trouve (menu iDrive peut-etre pas en avant-plan)");
                       close(fd); if (g_log) fclose(g_log); return 2; }

    ticks = (dur * 1000) / POLL_MS; if (ticks < 2) ticks = 2;
    snap = calloc((size_t)g_ncand * ncol, sizeof *snap);
    if (!snap){ close(fd); if (g_log) fclose(g_log); return 1; }

    lg("--- TOURNE la molette (gauche/droite) puis APPUIE pendant %d s ---", dur);
    for (t = 0; t < ticks; t++){
        for (i = 0; i < g_ncand; i++){
            unsigned long w[0x400 / 4]; int ok = lseek(fd, g_cand[i], SEEK_SET) != (off_t)-1 && read(fd, w, (size_t)win) == win;
            for (j = 0; j < ncol; j++){
                unsigned long v, *slot = &snap[(size_t)i * ncol + j];
                v = ok ? w[j] : 0xDEADBEEFUL;
                if (t > 0 && v != *slot){
                    lg("t=%4dms cand[%d] +0x%02x : 0x%08lX -> 0x%08lX  (d=%ld)",
                       t * POLL_MS, i, j * 4, *slot, v, (long)((long)v - (long)*slot));
                }
                *slot = v;
            }
        }
        usleep(POLL_MS * 1000);
    }
    lg("--- fin fenetre. offsets listes ci-dessus = membres molette/bouton vivants. ---");
    lg("Interprete : l'offset qui bouge a la ROTATION = turn member ; a l'APPUI = push member.");
    free(snap); close(fd); if (g_log) fclose(g_log);
    return 0;
}
