/* TEST ONLY. LD_PRELOAD fault injector: the writer/menu binaries under test stay unmodified.
 * FAULT_FLUSH=n[:rc]  the n-th and every later NOR flush returns rc (default 5 = EIO)
 * FAULT_FLUSHONCE=n[:rc]  only the n-th NOR flush fails; FAULT_FLUSHLEN=m: m in a row, then OK
 * FAULT_KILL=n[:k]    SIGKILL at the n-th write() to /dev/eeprom, after k bytes went through
 * FAULT_SHORT=k       each write() to /dev/eeprom accepts at most k bytes
 * FAULT_EINTR=n       the first n write() calls to /dev/eeprom fail with EINTR
 * FAULT_KNOB=1        feeds dxmenu a scripted knob: 5 detents (row APPLY) then a push */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <dlfcn.h>
#include <sys/types.h>
/* QNX 6.3 has no RTLD_NEXT: look the real functions up in libc itself */
static void *real(const char *n){ static void *h; void *p; if (!h) h = dlopen("libc.so.2", RTLD_NOW); p = h ? dlsym(h, n) : 0; if (!p) _exit(99); return p; }
static char eep[256], as_[256]; static int nflush, nwr, neintr, polls; static off_t pos, knob[2];
static int envn(const char *n, int *k, int dk){ const char *e = getenv(n), *c; *k = dk; if (!e) return 0; c = strchr(e, ':'); if (c) *k = atoi(c + 1); return atoi(e); }
static void say(const char *s, int a){ char b[96]; int n = snprintf(b, sizeof b, "[faultlib] %s %d\n", s, a); static ssize_t (*w)(int, const void *, size_t); if (!w) w = real("write"); w(2, b, n); }
int open(const char *p, int fl, ...){
    static int (*r)(const char *, int, ...); va_list ap; int m, fd; if (!r) r = real("open");
    va_start(ap, fl); m = (fl & O_CREAT) ? va_arg(ap, int) : 0; va_end(ap); fd = r(p, fl, m);
    if (fd >= 0 && fd < 256) { eep[fd] = !strncmp(p, "/dev/eeprom/", 12); as_[fd] = !strncmp(p, "/proc/", 6) && !strcmp(p + strlen(p) - 3, "/as"); }
    return fd; }
ssize_t write(int fd, const void *b, size_t n){
    static ssize_t (*r)(int, const void *, size_t); int k = 0, x; if (!r) r = real("write");
    if (fd < 0 || fd > 255 || !eep[fd]) return r(fd, b, n);
    if (neintr++ < envn("FAULT_EINTR", &k, 0)) { say("EINTR", neintr); errno = EINTR; return -1; }
    ++nwr; x = envn("FAULT_KILL", &k, 0);
    if (x && nwr == x && access("/tmp/fault_killed", F_OK) != 0) { int kf = open("/tmp/fault_killed", O_CREAT | O_WRONLY, 0666); if (kf >= 0) close(kf); if (k > 0) r(fd, b, (size_t)k < n ? (size_t)k : n); say("SIGKILL at eeprom write", nwr); kill(getpid(), SIGKILL); for (;;) pause(); }
    x = envn("FAULT_SHORT", &k, 0); if (x && n > x) n = x;
    return r(fd, b, n); }
int devctl(int fd, int c, void *d, size_t n, int *i){
    static int (*r)(int, int, void *, size_t, int *); int rc = EIO, x; if (!r) r = real("devctl");
    if (c == (int)0xc0050504 && (x = envn("FAULT_FLUSH", &rc, EIO)) && ++nflush >= x) { say("flush refused", nflush); return rc; }
    if (c == (int)0xc0050504 && (x = envn("FAULT_FLUSHONCE", &rc, EIO))) { static int nf; int z, len = envn("FAULT_FLUSHLEN", &z, 0); if (len < 1) len = 1; ++nf; if (nf >= x && nf < x + len) { say("flush refused", nf); return rc; } }
    return r(fd, c, d, n, i); }
off_t lseek(int fd, off_t o, int w){
    static off_t (*r)(int, off_t, int); if (!r) r = real("lseek"); if (fd >= 0 && fd < 256 && as_[fd]) pos = o; return r(fd, o, w); }
ssize_t read(int fd, void *b, size_t n){
    static ssize_t (*r)(int, void *, size_t); unsigned v = 0; if (!r) r = real("read");
    if (n != 4 || fd < 0 || fd > 255 || !as_[fd] || !getenv("FAULT_KNOB")) return r(fd, b, n);
    if (!knob[0]) knob[0] = pos; else if (!knob[1] && pos != knob[0]) knob[1] = pos;   /* 1st offset read = turn, 2nd = push */
    if (pos == knob[0]) { ++polls; v = polls > 40 ? 5 : 0; } else v = polls > 70 ? 1 : 0;
    memcpy(b, &v, 4); return 4; }
