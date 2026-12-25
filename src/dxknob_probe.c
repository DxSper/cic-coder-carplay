/*
 * dxknob_probe.c  -- READ-ONLY iDrive-knob / HmiMain-build probe for onboarding a build.
 *
 * What it reports (nothing is ever written to the car):
 *   1) the running HmiMain: pid, binary path, load base, and build string (e.g.
 *      "B1107-501-1123S..."), read from the binary.
 *   2) whether that build is already supported: for each profile in hmi_profiles.h it
 *      scans memory for that profile's iDrive controller objects (rotary + push vtables);
 *      if a profile's objects are present, the build is supported.
 *   3) if supported, it then watches the live object members while you turn / push the
 *      knob, so the turn/push offsets can be confirmed.
 *
 * If your build is NOT in the table, this log (pid/path/build string) is exactly what a
 * maintainer needs to add a profile. Paste DXKNOB.TXT in the thread.
 *
 * SAFETY: opens /proc/<pid>/as and the HmiMain binary O_RDONLY, only lseek+read. No write,
 * no devctl other than the read-only MAPINFO/MAPDEBUG queries. Cannot alter HmiMain.
 *
 * Build (SH4, QNX 6.3.0, little-endian -ml), no CIC libraries needed:
 *   sh-...-gcc -std=gnu99 -Os -m4 -ml -D_QNX_SOURCE dxknob_probe.c -o dxknob_probe
 *
 * Run (on the car, with explicit GO):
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

#include "hmi_profiles.h"

#define MAX_MAPS   1024
#define MAX_CAND   32
#define WIN_DEF    0x80          /* member window bytes dumped per object */
#define POLL_MS    120
#define DUR_DEF    30
/* A live object's vptr is the _ZTV symbol + 8 (Itanium ABI). hmi_profiles.h stores the bare
 * symbol, so an object of profile p is found where a word == p->vt_rotary+8 (or +8 of push). */
#define VPTR(sym)  ((unsigned long)((sym) + 8))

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

static int find_hmimain(char *path, int sz, unsigned long *base){
    DIR *d; struct dirent *de; int pid = -1;
    d = opendir("/proc"); if (!d) return -1;
    while ((de = readdir(d))){ int q;
        if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
        q = atoi(de->d_name); if (q <= 0) continue;
        if (proc_name(q, path, sz, base) != 0) continue;
        if (strstr(path, "HmiMain")){ pid = q; break; } }
    closedir(d); return pid;
}

#define SCAN_CHUNK 0x10000
/* Find the HmiMain build string ("B1107-...") in its own readable memory, via the O_RDONLY
 * /proc/<pid>/as fd. This works even when the binary file is not on the live filesystem
 * (HmiMain usually runs from an in-memory image). Read-only; capped so it can't run long. */
static int read_build_mem(int fd, char *out, int sz){
    static unsigned char buf[SCAN_CHUNK + 64];
    procfs_mapinfo *maps; int num = 0, got, mi;
    unsigned long scanned = 0, CAP = 64UL * 1024 * 1024;
    out[0] = '\0';
    if (devctl(fd, DCMD_PROC_MAPINFO, NULL, 0, &num) != EOK || num <= 0) return -1;
    if (num > MAX_MAPS) num = MAX_MAPS;
    maps = calloc(num, sizeof *maps); if (!maps) return -1;
    got = num;
    if (devctl(fd, DCMD_PROC_MAPINFO, maps, num * sizeof *maps, &got) != EOK) got = 0;
    if (got > num) got = num;
    for (mi = 0; mi < got && !out[0] && scanned < CAP; mi++){
        unsigned long va = (unsigned long)maps[mi].vaddr, msz = (unsigned long)maps[mi].size, off;
        unsigned long fl = (unsigned long)maps[mi].flags;
        long keep = 0;
        if (!(fl & PROT_READ) || (fl & (MAP_PHYS | PROT_NOCACHE))) continue;  /* incl. read-only .rodata */
        for (off = 0; off < msz && !out[0] && scanned < CAP; off += SCAN_CHUNK){
            unsigned long want = msz - off < SCAN_CHUNK ? msz - off : SCAN_CHUNK; long rd = 0, n, k, i;
            if (lseek(fd, (off_t)(va + off), SEEK_SET) == (off_t)-1) break;
            while (rd < (long)want){ n = read(fd, buf + keep + rd, (size_t)(want - rd)); if (n <= 0) break; rd += n; }
            k = keep + rd; scanned += (unsigned long)rd;
            for (i = 0; i + 6 <= k; i++) if (!memcmp(buf + i, "B1107-", 6)){
                int j = 0; while (i + j < k && j < sz - 1){
                    unsigned char c = buf[i + j]; if (c <= ' ' || c >= 127) break; out[j++] = (char)c; }
                out[j] = '\0'; break; }
            if (out[0]) break;
            keep = k > 63 ? 63 : k; memmove(buf, buf + k - keep, (size_t)keep);
        }
    }
    free(maps);
    return out[0] ? 0 : -1;
}

static off_t        g_cand[MAX_CAND];
static int          g_cprof[MAX_CAND];     /* profile index this candidate matched */
static int          g_ckind[MAX_CAND];     /* 0 = rotary, 1 = push */
static int          g_ncand = 0;

static void scan_candidates(int fd){
    static unsigned char buf[SCAN_CHUNK];
    procfs_mapinfo *maps; int num = 0, got, i, pi;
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
                for (pi = 0; pi < N_HMI_PROFILES; pi++){
                    int kind = w == VPTR(HMI_PROFILES[pi].vt_rotary) ? 0
                             : w == VPTR(HMI_PROFILES[pi].vt_push)   ? 1 : -1;
                    if (kind >= 0){
                        g_cprof[g_ncand] = pi; g_ckind[g_ncand] = kind;
                        g_cand[g_ncand] = (off_t)(va + off + pos); g_ncand++;
                        break;
                    }
                }
            }
        }
    }
    free(maps);
}

int main(int argc, char **argv){
    int dur = DUR_DEF, win = WIN_DEF, pid, fd, i, j, ticks, t, ncol, pi, matched = -1;
    const char *logdir; char lp[320], path[512] = "", build[64] = ""; unsigned long base = 0;
    unsigned long *snap;

    if (argc > 1) dur = atoi(argv[1]); if (dur <= 0) dur = DUR_DEF;
    if (argc > 2) win = (int)strtol(argv[2], NULL, 0); if (win <= 0 || win > 0x400) win = WIN_DEF;
    win &= ~3; ncol = win / 4;

    logdir = getenv("DXKNOB_LOG");
    if (logdir && logdir[0]){ snprintf(lp, sizeof lp, "%s/DXKNOB.TXT", logdir); g_log = fopen(lp, "a"); }

    lg("================= dxknob_probe (READ-ONLY) epoch=%ld =================", (long)time(NULL));
    lg("known profiles in this build: %d", N_HMI_PROFILES);
    for (pi = 0; pi < N_HMI_PROFILES; pi++) lg("  profile[%d] = %s", pi, HMI_PROFILES[pi].tag);

    pid = find_hmimain(path, sizeof path, &base);
    if (pid < 0){ lg("ABORT: HmiMain not found in /proc"); if (g_log) fclose(g_log); return 1; }
    lg("HmiMain pid=%d base=0x%08lX path=%s", pid, base, path);

    { char p[64]; snprintf(p, sizeof p, "/proc/%d/as", pid); fd = open(p, O_RDONLY); }
    if (fd < 0){ lg("ABORT: open /proc/%d/as O_RDONLY: %s", pid, strerror(errno)); if (g_log) fclose(g_log); return 1; }

    if (read_build_mem(fd, build, sizeof build) == 0) lg("HmiMain build = %s", build);
    else lg("HmiMain build string not found -- please report your HmiMain version manually");

    scan_candidates(fd);
    lg("iDrive controller objects found = %d", g_ncand);
    for (i = 0; i < g_ncand; i++){
        if (matched < 0) matched = g_cprof[i];
        lg("  cand[%d] base=0x%08lX profile=%s (%s)", i, (unsigned long)g_cand[i],
           HMI_PROFILES[g_cprof[i]].tag, g_ckind[i] == 0 ? "ROTARY" : "PUSH");
    }
    if (matched >= 0) lg(">> BUILD SUPPORTED: profile '%s' matches this unit.", HMI_PROFILES[matched].tag);
    else {
        lg(">> BUILD NOT SUPPORTED YET: no known profile's knob objects were found.");
        lg(">> Share this DXKNOB.TXT (pid/path/build above) so a profile can be added.");
        close(fd); if (g_log) fclose(g_log); return 2;
    }

    ticks = (dur * 1000) / POLL_MS; if (ticks < 2) ticks = 2;
    snap = calloc((size_t)g_ncand * ncol, sizeof *snap);
    if (!snap){ close(fd); if (g_log) fclose(g_log); return 1; }

    lg("--- TURN the knob (left/right) then PUSH it for %d s (confirms turn/push offsets) ---", dur);
    for (t = 0; t < ticks; t++){
        for (i = 0; i < g_ncand; i++){
            unsigned long w[0x400 / 4]; int ok = lseek(fd, g_cand[i], SEEK_SET) != (off_t)-1 && read(fd, w, (size_t)win) == win;
            for (j = 0; j < ncol; j++){
                unsigned long v, *slot = &snap[(size_t)i * ncol + j];
                v = ok ? w[j] : 0xDEADBEEFUL;
                if (t > 0 && v != *slot)
                    lg("t=%4dms cand[%d] +0x%02x : 0x%08lX -> 0x%08lX  (d=%ld)",
                       t * POLL_MS, i, j * 4, *slot, v, (long)((long)v - (long)*slot));
                *slot = v;
            }
        }
        usleep(POLL_MS * 1000);
    }
    lg("--- window done. The offset that moved on TURN = turn member; on PUSH = push member. ---");
    free(snap); close(fd); if (g_log) fclose(g_log);
    return 0;
}
