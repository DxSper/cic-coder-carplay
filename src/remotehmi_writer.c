/*
 * remotehmi_writer.c -- CIC HIGH voie-A pre-built coding writer (SH4 / QNX 6.3.0)
 *
 * Purpose: apply a PRE-BUILT, PRE-SIGNED coding set to the car's EEPROM,
 * backup-first, read-back-verified, with a hard arm gate. The blobs are opaque
 * inputs: this tool never computes or alters them. It only touches three files:
 * Cod_Master/HMI, Signature and the Cod_Backup/HMI mirror. The other NCD blocks are
 * neither read nor written. What actually changes is whatever differs between the
 * *.orig.bin and *.mod.bin sets; the real diff is logged at run time.
 *
 * SAFETIES
 *   1. DISARMED BY DEFAULT. Un-armed, nothing is ever written to a device.
 *   2. ARM GATE, any of:
 *          --arm                         (flag)
 *          CIC_CODER_ARM=1               (env)
 *          <USB>/CFW/fsprobe_write.marker OR /CFW/fsprobe_write.marker  (marker file)
 *      Marker files are removed after any write attempt (one arming = one attempt).
 *   3. ONLY the exact modes `write` and `revert` can write. `plan`, an unknown mode,
 *      an unknown flag or two modes at once = dry-run, even when armed.
 *   4. Before the first byte: verified backup, start state == reference, and every
 *      target must open read-write AND accept the NOR flush command.
 *   5. If any step fails midway, the start state is written back automatically. If
 *      that fails too, a loud INCOHERENT message gives the exact recovery command.
 *
 * Modes:
 *   plan     (default) read + backup + verify-orig + dry-run plan. Never writes.
 *   write    armed: write the mod set, flush, verify. Un-armed: same as plan.
 *   revert   armed: write the *.orig.bin set back, flush, verify. Accepts only orig,
 *            mod, or a byte-wise mix of the two (interrupted write). Needs neither
 *            the *.mod.bin files nor (for a recognised state) room on the stick.
 *
 * Exit codes (callers must rely on these, not on the text):
 *   0  a real write/revert was done, flushed and read back
 *   1  error, nothing written
 *   2  refused: car state does not match the expected reference, nothing written
 *   3  dry-run, nothing written
 *   4  write failed, start state restored and read back
 *   5  INCOHERENT state (left by this run, or found at start in plan/write mode):
 *      keep ignition on, run revert
 *
 * Stick files (base = env CIC_USB_DIR, else /fs/usb0):
 *   <USB>/CFW/Cod_Master_HMI.mod.bin   (120)   <USB>/CFW/Cod_Master_HMI.orig.bin (120)
 *   <USB>/CFW/Signature.mod.bin        (132)   <USB>/CFW/Signature.orig.bin      (132)
 *   <USB>/BACKUP/<epoch>[_n]/          car backup, never overwritten
 *   <USB>/BACKUP/last_write/           copy of the last mod set written, so revert can
 *                                      recognise it if CFW/ was changed or lost
 *   <USB>/CODINGMENU.TXT               log (append)
 *
 * Build (CIC, real):
 *   sh-unknown-nto-qnx6.3.0-gcc.exe -std=gnu99 -ml -O2 -Wall \
 *       -o remotehmi_writer remotehmi_writer.c
 *   (no -lsocket needed: no diag/network path in this writer.)
 */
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
#include <devctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "catalog.h"
#include "verdict.h"
#include "ncd_sign.h"

#define HMI_LEN 120
#define SIG_LEN 132

#define EEP_MASTER "/dev/eeprom/Coding/Cod_Master/HMI"
#define EEP_BACKUP "/dev/eeprom/Coding/Cod_Backup/HMI"
#define EEP_SIG    "/dev/eeprom/Coding/Signature"

/*
 * NOR flush. By the <devctl.h> macros this value decodes as direction TOFROM,
 * size 5, class 0x05, command 0x04, i.e. it announces a 5-byte payload, whereas the
 * known usage passes NULL,0. No available source documents that payload, so none is
 * invented here. Whether the driver accepts NULL,0 is therefore TESTED: preflight()
 * issues the flush on every target before the first byte is written and any non-EOK
 * return blocks the write. An EOK return means "accepted by the driver"; it does
 * not prove persistence, which only a reboot + re-read can show.
 */
#define DCMD_EEPROM_FLUSH 0xc0050504u

#define IO_RETRY    20      /* consecutive no-progress retries in one transfer */
#define BLOCK_TRIES 3       /* full write+flush+read-back attempts per block   */

enum { RC_OK = 0, RC_ERR = 1, RC_MISMATCH = 2, RC_DRYRUN = 3, RC_ROLLED_BACK = 4, RC_INCOHERENT = 5 };

struct block {
    const char *path;
    const char *name;
    long len;
    const unsigned char *want;  /* content to write                          */
    const unsigned char *snap;  /* content read at start, used for rollback  */
    int present;                /* 0 = leave this block alone                */
    int touched;                /* a write() was attempted                   */
    char err[96];               /* last failure, logged after the sequence   */
};

struct blobset { unsigned char hmi[HMI_LEN], sig[SIG_LEN]; };

/* 5 non-HMI signed blocks for the write-signed re-sign; the 120/120 and 100/100
 * order is resolved by ncd_reconstruct (signature match), not by this table. */
static const char *NCD_BLK_PATH[5] = {
    "/dev/eeprom/Coding/Cod_Master/Audio_System",
    "/dev/eeprom/Coding/Cod_Master/ExBox",
    "/dev/eeprom/Coding/Cod_Master/Telefon_Telematik_Online",
    "/dev/eeprom/Coding/Cod_Master/APIX",
    "/dev/eeprom/Coding/Cod_Master/System_Adjustment",
};
static const long NCD_BLK_LEN[5] = { 120, 120, 80, 100, 100 };

static FILE *g_log = NULL;
static char  g_usb[256];

static void lg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    if (g_log) { vfprintf(g_log, fmt, ap); fputc('\n', g_log); fflush(g_log); }
    va_end(ap);
    va_start(ap, fmt);
    vprintf(fmt, ap); putchar('\n');
    va_end(ap);
    fflush(stdout);
}

static int finish(int rc)
{
    lg("fin : code retour=%d", rc);
    if (g_log) { fsync(fileno(g_log)); fclose(g_log); g_log = NULL; }
    return rc;
}

/* ================= low-level I/O ================= */

/* No progress on a read/write: 1 = try again, 0 = give up. */
static int may_retry(long k, int *tries)
{
    if (k < 0 && errno != EINTR && errno != EAGAIN) return 0;
    if (++*tries > IO_RETRY) { if (k == 0) errno = EIO; return 0; }
    usleep(10000);
    return 1;
}

/* read exactly n bytes; 0 ok, -1 with errno set */
static int read_n(const char *path, unsigned char *buf, long n)
{
    int fd = open(path, O_RDONLY), tries = 0, e = 0;
    long rd = 0, k;
    if (fd < 0) return -1;
    while (rd < n) {
        k = read(fd, buf + rd, (size_t)(n - rd));
        if (k > 0) { rd += k; tries = 0; continue; }
        if (k == 0) { e = EIO; break; }                 /* EOF: file too short */
        if (!may_retry(k, &tries)) { e = errno; break; }
    }
    close(fd);
    if (rd != n) { errno = e; return -1; }
    return 0;
}

/* regular files only: write n bytes, resuming short/interrupted writes; 0 ok, else errno */
static int write_all(int fd, const unsigned char *buf, long n)
{
    long wr = 0, k;
    int tries = 0;
    while (wr < n) {
        k = write(fd, buf + wr, (size_t)(n - wr));
        if (k > 0) { wr += k; tries = 0; continue; }
        if (!may_retry(k, &tries)) return errno;
    }
    return 0;
}

/* One EEPROM block, in ONE write(). vdev-eeprom ignores the file offset: every write()
 * lands at the START of the block (seen on the VM). Resuming a short write would
 * therefore copy the tail over the head, so a short write is a failed attempt and the
 * caller rewrites the whole block. 0 ok, else errno value */
static int write_block(int fd, const unsigned char *buf, long n)
{
    long k;
    int tries = 0;
    do k = write(fd, buf, (size_t)n); while (k < 0 && may_retry(k, &tries));
    if (k < 0) return errno;
    return k == n ? 0 : EIO;
}

static int open_rw(const char *path)
{
    int fd = open(path, O_RDWR);
    return fd >= 0 ? fd : open(path, O_WRONLY);
}

/* devctl() returns the error number itself (EOK = 0), it does not set errno */
static int nor_flush(int fd)
{
    int rc, tries = 0;
    do { rc = devctl(fd, DCMD_EEPROM_FLUSH, NULL, 0, NULL); } while (rc == EINTR && ++tries < IO_RETRY);
    return rc;
}

static int same_as(const char *path, const unsigned char *want, long n)
{
    unsigned char chk[SIG_LEN];
    return n <= (long)sizeof chk && read_n(path, chk, n) == 0 && memcmp(chk, want, (size_t)n) == 0;
}

/* save to the stick: synced, closed without error and read back */
static int save_file(const char *path, const unsigned char *buf, long n)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644), bad;
    if (fd < 0) return -1;
    bad = write_all(fd, buf, n) != 0;
    if (fsync(fd) != 0) bad = 1;
    if (close(fd) != 0) bad = 1;
    return (!bad && same_as(path, buf, n)) ? 0 : -1;
}

/* ================= device sequence ================= */
/* Nothing below logs while a sequence is running: a slow or removed stick must not
 * widen the window in which HMI and Signature do not match. */

/* test-only: CIC_FAULT_AFTER=hmi makes the Signature write fail -> rollback (rc=4). */
static int fault_inject(const struct block *b)
{
    const char *f = getenv("CIC_FAULT_AFTER");
    return f && !strcmp(f, "hmi") && strstr(b->path, "Signature") != 0;
}

/* write + flush + close + read back, retried as a whole. 0 ok, -1 with b->err set */
static int put_block(struct block *b, const unsigned char *data)
{
    int t, fd, e;
    const char *step;
    if (fault_inject(b)) {
        snprintf(b->err, sizeof b->err, "write: injected fault (CIC_FAULT_AFTER)");
        return -1;
    }
    for (t = 0; t < BLOCK_TRIES; ++t) {
        if (t) usleep(50000);
        step = "open";
        fd = open_rw(b->path);
        if (fd < 0) e = errno;
        else {
            step = "write";
            b->touched = 1;
            e = write_block(fd, data, b->len);
            if (!e) { step = "flush NOR"; e = nor_flush(fd); }
            if (close(fd) != 0 && !e) { step = "close"; e = errno; }
            if (!e) {
                if (same_as(b->path, data, b->len)) return 0;
                step = "relecture"; e = EIO;
            }
        }
        snprintf(b->err, sizeof b->err, "%s: %s", step, strerror(e));
    }
    return -1;
}

/* every target must open read-write and accept the flush; writes no data */
static struct block *preflight(struct block *b, int n)
{
    int i, fd, e;
    for (i = 0; i < n; ++i) {
        if (!b[i].present) continue;
        fd = open_rw(b[i].path);
        if (fd < 0) { snprintf(b[i].err, sizeof b[i].err, "open: %s", strerror(errno)); return &b[i]; }
        e = nor_flush(fd);
        close(fd);
        if (e) { snprintf(b[i].err, sizeof b[i].err, "flush NOR: %s", strerror(e)); return &b[i]; }
    }
    return NULL;
}

/* write all blocks, then read all of them back again. NULL ok, else failing block */
static struct block *write_blocks(struct block *b, int n)
{
    int i;
    for (i = 0; i < n; ++i)
        if (b[i].present && put_block(&b[i], b[i].want)) return &b[i];
    for (i = 0; i < n; ++i)
        if (b[i].present && !same_as(b[i].path, b[i].want, b[i].len)) {
            snprintf(b[i].err, sizeof b[i].err, "relecture finale differente");
            return &b[i];
        }
    return NULL;
}

/* Does the EEPROM really hold `data`? The accepted flush also drops the driver's read
 * cache (seen on the VM), so this is the same proof as after a successful write. */
static int holds(const struct block *b, const unsigned char *data)
{
    int fd = open_rw(b->path), e;
    if (fd < 0) return 0;
    e = nor_flush(fd);
    if (close(fd) != 0) e = -1;
    return e == 0 && same_as(b->path, data, b->len);
}

/* Restore every touched block, even if one fails. 0 = start state is back. A block that
 * refuses to be written but provably still holds its start content is not a failure. */
static int rollback(struct block *b, int n)
{
    int i, bad = 0;
    for (i = 0; i < n; ++i)
        if (b[i].touched && put_block(&b[i], b[i].snap) && !holds(&b[i], b[i].snap)) bad = 1;
    for (i = 0; i < n; ++i)
        if (b[i].present && !same_as(b[i].path, b[i].snap, b[i].len)) bad = 1;
    return bad ? -1 : 0;
}

static void alert_incoherent(void)
{
    lg("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
    lg("!!!  ETAT INCOHERENT -- NE PAS COUPER LE CONTACT -- lancer `revert`");
    lg("!!!  Laisser la cle USB branchee. Commande exacte :");
    lg("!!!  cp %s/CFW/remotehmi_writer /tmp/rhw && chmod 755 /tmp/rhw && CIC_USB_DIR=%s /tmp/rhw revert --arm",
       g_usb, g_usb);
    lg("!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!");
}

/* Run the armed sequence and report. coherent = the start state is a matched pair,
 * i.e. going back to it is a valid recovery. */
static int run_sequence(struct block *b, int n, int coherent)
{
    struct block *bad;
    int i, rb;

    bad = preflight(b, n);
    if (bad) {
        lg("   PREFLIGHT ECHEC sur %s (%s)", bad->name, bad->err);
        if (coherent) { lg("   ABORT : aucun octet ecrit."); return RC_ERR; }
        lg("   Etat de depart deja incoherent : tentative de restauration malgre tout.");
    }

    /* not interruptible from here on */
    signal(SIGHUP, SIG_IGN); signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN); signal(SIGTERM, SIG_IGN);

    bad = write_blocks(b, n);
    if (!bad) {
        for (i = 0; i < n; ++i)
            if (b[i].present) lg("   - %s : ecrit, flush accepte par le driver, relu identique", b[i].name);
        return RC_OK;
    }

    if (!coherent) {
        lg("   ECHEC sur %s (%s)", bad->name, bad->err);
        lg("   Pas de rollback : l'etat de depart etait deja incoherent. Etat relu :");
        for (i = 0; i < n; ++i)
            if (b[i].present)
                lg("   - %s : %s", b[i].name,
                   same_as(b[i].path, b[i].want, b[i].len) ? "conforme au jeu orig" : "NON conforme au jeu orig");
        alert_incoherent();
        return RC_INCOHERENT;
    }

    {   /* roll back first, talk afterwards */
        char why[96];
        strcpy(why, bad->err);
        rb = rollback(b, n);
        lg("   ECHEC sur %s (%s)", bad->name, why);
    }
    if (rb == 0) {
        lg("   ROLLBACK OK : etat de depart en place, flush accepte, relu identique.");
        return RC_ROLLED_BACK;
    }
    lg("   ROLLBACK ECHOUE.");
    for (i = 0; i < n; ++i)
        if (b[i].present)
            lg("   - %s : %s%s%s", b[i].name,
               same_as(b[i].path, b[i].snap, b[i].len) ? "relu = etat de depart" : "relu DIFFERENT de l'etat de depart",
               b[i].err[0] ? " ; derniere erreur " : "", b[i].err);
    alert_incoherent();
    return RC_INCOHERENT;
}

/* ================= arm gate ================= */

static void marker_path(int i, char *m, size_t sz)
{
    if (i == 0) snprintf(m, sz, "%s/CFW/fsprobe_write.marker", g_usb);
    else        snprintf(m, sz, "/CFW/fsprobe_write.marker");
}

static int armed(void)
{
    const char *e;
    char m[320];
    struct stat st;
    int i;
    e = getenv("CIC_CODER_ARM");
    if (e && !strcmp(e, "1")) return 1;
    for (i = 0; i < 2; ++i) { marker_path(i, m, sizeof m); if (stat(m, &st) == 0) return 1; }
    return 0;   /* --arm handled in main() */
}

static void consume_markers(void)
{
    char m[320];
    int i;
    for (i = 0; i < 2; ++i) {
        marker_path(i, m, sizeof m);
        if (unlink(m) == 0) lg("   marqueur d'armement consomme : %s", m);
        else if (errno != ENOENT && errno != ENOTDIR)
            lg("   WARN: marqueur %s non supprime (%s) : l'outil RESTE ARME, le retirer a la main", m, strerror(errno));
    }
}

/* ================= state recognition ================= */

static int is_mix(const unsigned char *, const unsigned char *, const unsigned char *, long);

/* A timestamp is not an identity. Only accept a verified pre-edit snapshot
 * whose transaction explains the current state, including interrupted writes. */
static int load_car_backup(const char *version, const unsigned char *header,
                           const unsigned char *hmi, const unsigned char *sig,
                           struct blobset *orig, struct blobset *target)
{
    const struct catalog_entry *ce = catalog_find(version);
    unsigned char blocks[5][NCD_BLK_MAX], checked[648];
    struct blobset s, t;
    char bdir[320], p[640], err[128];
    DIR *d; struct dirent *de;
    int i, found = 0;
    if (!ce || edit_set_validate(ce, err, sizeof err)) return RC_MISMATCH;
    for (i = 0; i < 5; ++i)
        if (read_n(NCD_BLK_PATH[i], blocks[i], NCD_BLK_LEN[i])) return RC_ERR;
    snprintf(bdir, sizeof bdir, "%s/BACKUP", g_usb);
    d = opendir(bdir);
    if (!d) return errno == ENOENT ? RC_MISMATCH : RC_ERR;
    while ((de = readdir(d))) {
        if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
        snprintf(p, sizeof p, "%s/%s/Cod_Master_HMI.car.bin", bdir, de->d_name);
        if (read_n(p, s.hmi, HMI_LEN)) continue;
        edit_set_apply(ce, s.hmi, t.hmi);
        if (!memcmp(s.hmi, t.hmi, HMI_LEN) || !is_mix(hmi, s.hmi, t.hmi, HMI_LEN)) continue;
        snprintf(p, sizeof p, "%s/%s/Signature.car.bin", bdir, de->d_name);
        if (read_n(p, s.sig, SIG_LEN)) continue;
        if (found && !memcmp(orig, &s, sizeof s)) continue;
        snprintf(p, sizeof p, "%s/%s/Signature.mod.bin", bdir, de->d_name);
        if (read_n(p, t.sig, SIG_LEN)) {
            if (errno != ENOENT) continue;
            /* Older sticks only saved the target in last_write. */
            snprintf(p, sizeof p, "%s/last_write/Signature.mod.bin", bdir);
            if (read_n(p, t.sig, SIG_LEN)) continue;
        }
        if (!is_mix(sig, s.sig, t.sig, SIG_LEN) ||
            ncd_reconstruct(s.hmi, blocks, header, s.sig, checked) ||
            ncd_reconstruct(t.hmi, blocks, header, t.sig, checked)) continue;
        if (found) {
            lg("REVERT REFUSE : plusieurs origines possibles.");
            closedir(d);
            return RC_MISMATCH;
        }
        *orig = s;
        *target = t;
        found = 1;
    }
    closedir(d);
    return found ? RC_OK : RC_MISMATCH;
}

static int load_set(const char *subdir, const char *kind, struct blobset *s)
{
    char p[400];
    snprintf(p, sizeof p, "%s/%s/Cod_Master_HMI.%s.bin", g_usb, subdir, kind);
    if (read_n(p, s->hmi, HMI_LEN)) { lg("lecture %s impossible (%s)", p, strerror(errno)); return -1; }
    snprintf(p, sizeof p, "%s/%s/Signature.%s.bin", g_usb, subdir, kind);
    if (read_n(p, s->sig, SIG_LEN)) { lg("lecture %s impossible (%s)", p, strerror(errno)); return -1; }
    return 0;
}

/* every byte comes from a or from b: covers a block cut in the middle of a write */
static int is_mix(const unsigned char *cur, const unsigned char *a, const unsigned char *b, long n)
{
    long i;
    for (i = 0; i < n; ++i) if (cur[i] != a[i] && cur[i] != b[i]) return 0;
    return 1;
}

static int same_set(const unsigned char *hmi, const unsigned char *sig, const struct blobset *s)
{
    return !memcmp(hmi, s->hmi, HMI_LEN) && !memcmp(sig, s->sig, SIG_LEN);
}

static void log_diff(const struct blobset *from, const struct blobset *to)
{
    int i, nh = 0, ns = 0;
    for (i = 0; i < HMI_LEN; ++i)
        if (from->hmi[i] != to->hmi[i]) {
            lg("     HMI[%d] 0x%02X -> 0x%02X", i, from->hmi[i], to->hmi[i]);
            ++nh;
        }
    for (i = 0; i < SIG_LEN; ++i) if (from->sig[i] != to->sig[i]) ++ns;
    lg("     HMI : %d octet(s) different(s) sur %d ; Signature : %d sur %d", nh, HMI_LEN, ns, SIG_LEN);
    lg("     soit %d bloc(s) dont le contenu change, HMI etant aussi copie dans le miroir Cod_Backup",
       (nh > 0) + (ns > 0));
    lg("     autres blocs NCD : ni lus ni ecrits par cet outil");
}

/* ================= main ================= */

int main(int argc, char **argv)
{
    static unsigned char cur_hmi[HMI_LEN], cur_bak[HMI_LEN], cur_sig[SIG_LEN];
    static struct blobset orig, mod;
    static struct block blk[3];
    char p[400], bdir[320], logpath[320];
    const char *usb, *mode = "plan";
    int i, rc, nmode = 0, is_armed = 0, is_write, is_write_hmi, is_write_signed, is_revert;
    char cafd_ver[16] = "";
    unsigned char cafid8[8];
    int have_bak, have_mirror = 1, orig_ok = 1;
    long ts;

    signal(SIGPIPE, SIG_IGN);   /* a dead parent must not kill us mid-sequence */

    /* ---- parse args: anything not understood ends up as a dry-run ---- */
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--arm")) is_armed = 1;
        else { mode = argv[i]; ++nmode; }
    }
    is_write       = nmode == 1 && !strcmp(mode, "write");
    is_write_hmi   = nmode == 1 && !strcmp(mode, "write-hmi");
    is_write_signed= nmode == 1 && !strcmp(mode, "write-signed");
    is_revert      = nmode == 1 && !strcmp(mode, "revert");

    usb = getenv("CIC_USB_DIR");
    if (!usb || !usb[0]) usb = "/fs/usb0";
    strncpy(g_usb, usb, sizeof g_usb - 1);

    /* ---- log ---- */
    snprintf(logpath, sizeof logpath, "%s/CODINGMENU.TXT", g_usb);
    g_log = fopen(logpath, "a");

    if (!is_armed && armed()) is_armed = 1;   /* env or marker */

    ts = (long)time(NULL);
    lg("==================================================================");
    lg("remotehmi_writer : voie A, jeu de coding pre-construit  (epoch=%ld)", ts);
    lg("mode=%s  arme=%s  USB=%s", mode, is_armed ? "OUI" : "NON", g_usb);
    if (nmode > 1 || (nmode == 1 && !is_write && !is_write_hmi && !is_write_signed && !is_revert && strcmp(mode, "plan")))
        lg("WARN: arguments non reconnus ou multiples -> DRY-RUN, aucune ecriture");
    lg("------------------------------------------------------------------");

    /* ---- load stick artifacts (write-hmi/write-signed compute their target) ---- */
    if (!is_write_hmi && !is_write_signed && !is_revert) {
        if (load_set("CFW", "orig", &orig)) { lg("ABORT: jeu orig indisponible, aucune ecriture."); return finish(RC_ERR); }
        if (load_set("CFW", "mod", &mod)) { lg("ABORT: jeu mod indisponible, aucune ecriture."); return finish(RC_ERR); }
    }

    /* ---- read current car coding ---- */
    if (read_n(EEP_MASTER, cur_hmi, HMI_LEN)) { lg("ABORT: lecture %s impossible (%s)", EEP_MASTER, strerror(errno)); return finish(RC_ERR); }
    if (read_n(EEP_SIG,    cur_sig, SIG_LEN)) { lg("ABORT: lecture %s impossible (%s)", EEP_SIG, strerror(errno)); return finish(RC_ERR); }
    if (read_n(EEP_BACKUP, cur_bak, HMI_LEN)) {
        if (errno != ENOENT) {
            lg("ABORT: miroir %s illisible (%s), aucune ecriture.", EEP_BACKUP, strerror(errno));
            return finish(RC_ERR);
        }
        have_mirror = 0;
        lg("WARN: miroir %s absent : il ne sera pas touche", EEP_BACKUP);
    }
    lg("1. lecture voiture OK : Signature[0..3]=%02X %02X %02X %02X",
       cur_sig[0], cur_sig[1], cur_sig[2], cur_sig[3]);
    if (read_n("/dev/eeprom/Coding/Cod_Master/CAF_ID", cafid8, 8) == 0) {
        cafd_version(cafid8, cafd_ver, sizeof cafd_ver);
        lg("1. CAFD version lue : %s", cafd_ver);
    } else {
        lg("1. WARN: CAF_ID non lu (%s) : verdict sur le build seul.", strerror(errno));
    }

    if (is_revert) {
        if (!cafd_ver[0]) { lg("REVERT REFUSE : CAF_ID illisible."); return finish(RC_ERR); }
        rc = load_car_backup(cafd_ver, cafid8, cur_hmi, cur_sig, &orig, &mod);
        if (rc) {
            lg("REVERT REFUSE : %s.", rc == RC_ERR ? "lecture impossible" : "origine non verifiable ou ambigue");
            return finish(rc);
        }
    }

    /* ---- backup (ALWAYS attempted, before anything), in a directory of its own ---- */
    snprintf(bdir, sizeof bdir, "%s/BACKUP", g_usb);
    mkdir(bdir, 0755);
    snprintf(bdir, sizeof bdir, "%s/BACKUP/%ld", g_usb, ts);
    rc = mkdir(bdir, 0755);
    for (i = 1; rc != 0 && errno == EEXIST && i < 100; ++i) {
        snprintf(bdir, sizeof bdir, "%s/BACKUP/%ld_%d", g_usb, ts, i);
        rc = mkdir(bdir, 0755);
    }
    have_bak = rc == 0;
    if (have_bak) {
        snprintf(p, sizeof p, "%s/Cod_Master_HMI.car.bin", bdir);
        if (save_file(p, cur_hmi, HMI_LEN)) have_bak = 0;
        snprintf(p, sizeof p, "%s/Signature.car.bin", bdir);
        if (save_file(p, cur_sig, SIG_LEN)) have_bak = 0;
        snprintf(p, sizeof p, "%s/Cod_Backup_HMI.car.bin", bdir);
        if (have_mirror && save_file(p, cur_bak, HMI_LEN)) have_bak = 0;
    }
    lg("2. sauvegarde voiture -> %s : %s%s", bdir, have_bak ? "OK, relue" : "PARTIELLE/ECHEC",
       have_mirror ? "" : " (SANS le miroir, non lu)");
    if (!have_bak && !is_revert) { lg("ABORT: sauvegarde incomplete, aucune ecriture."); return finish(RC_ERR); }

    /* ---- compare the car with the known-good orig ---- */
    if (!is_write_hmi && !is_write_signed) {
        if (memcmp(cur_hmi, orig.hmi, HMI_LEN) != 0) { orig_ok = 0; lg("3. HMI voiture != Cod_Master_HMI.orig.bin"); }
        if (memcmp(cur_sig, orig.sig, SIG_LEN) != 0) { orig_ok = 0; lg("3. Signature voiture != Signature.orig.bin"); }
        if (orig_ok) lg("3. verif orig : la voiture correspond au jeu de reference connu (OK)");
        if (have_mirror && memcmp(cur_bak, cur_hmi, HMI_LEN) != 0)
            lg("3. WARN: le miroir Cod_Backup differe de Cod_Master");
    } else {
        lg("3. cible calculee du bloc relu");
    }

    /* Master and Signature are adjacent so the pair is mismatched as briefly as
     * possible; the mirror keeps its old content until the pair has been verified. */
    blk[0].path = EEP_MASTER; blk[0].name = "Cod_Master/HMI"; blk[0].len = HMI_LEN; blk[0].snap = cur_hmi;
    blk[1].path = EEP_SIG;    blk[1].name = "Signature";      blk[1].len = SIG_LEN; blk[1].snap = cur_sig;
    blk[2].path = EEP_BACKUP; blk[2].name = "Cod_Backup/HMI"; blk[2].len = HMI_LEN; blk[2].snap = cur_bak;
    blk[0].present = blk[1].present = 1;
    blk[2].present = have_mirror;

    /* ---- write-hmi (branch A, P1): computed target, HMI + mirror only, Signature
     * intact. The write is VERDICT-GATED: verdict_gate must return COMPATIBLE
     * (catalog + witnesses + signature policy + MFi) before any byte is written. */
    if (is_write_hmi) {
        const char *build = getenv("CIC_HMIMAIN_BUILD");
        const char *key = cafd_ver[0] ? cafd_ver : build;
        unsigned char decl_target[HMI_LEN];
        char vreason[160];
        enum verdict v;
        lg("4. verdict (lecture seule) ...");
        v = verdict_gate(key, cur_hmi, cur_sig, g_usb, decl_target, vreason, sizeof vreason);
        lg("   verdict : %s", vreason);
        if (v == VERDICT_INCOMPATIBLE) {
            lg("ABORT: verdict NON VERT (%s). Aucune ecriture.", vreason);
            return finish(RC_MISMATCH);
        }
        if (v == VERDICT_DEJA_CODE) {
            if (have_mirror && memcmp(cur_bak, cur_hmi, HMI_LEN)) {
                lg("REFUS : miroir divergent, aucune ecriture.");
                return finish(RC_MISMATCH);
            }
            lg("4. DEJA CODE : saut a l'installation. Aucune ecriture.");
            return finish(RC_DRYRUN);
        }
        if (!is_armed) { lg("4. DRY-RUN (non arme) : ecrirait le HMI calcule, Signature INTACTE. Aucune ecriture. (--arm pour executer)"); return finish(RC_DRYRUN); }
        snprintf(p, sizeof p, "%s/BACKUP/last_write", g_usb);
        mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/BACKUP/last_write/Cod_Master_HMI.mod.bin", g_usb);
        if (save_file(p, decl_target, HMI_LEN)) { lg("4. ABORT : copie BACKUP/last_write impossible. Aucune ecriture."); return finish(RC_ERR); }
        blk[0].want = blk[2].want = decl_target;
        blk[1].present = 0;
        lg("4. ARME (write-hmi) : sequence d'ecriture, Signature INTACTE ...");
        rc = run_sequence(blk, 3, 1);
        if (rc == RC_OK) {
            lg("5. ECRIT + RELU : HMI calcule en place, Signature INTACTE.");
            lg("   Persistance NON prouvee ici : P1 = relire apres cycle de contact.");
        }
        consume_markers();
        return finish(rc);
    }

    /* ---- write-signed (branch B): read the full 648, apply the edit-set, re-sign
     * with 000003FC, write HMI + Signature + mirror. Verdict-gated like write-hmi. */
    if (is_write_signed) {
        const char *build = getenv("CIC_HMIMAIN_BUILD");
        const char *key = cafd_ver[0] ? cafd_ver : build;
        const struct catalog_entry *ce;
        unsigned char decl_target[HMI_LEN], ncd648[648], mod648[648], modsig[SIG_LEN];
        unsigned char ncd_blk[5][NCD_BLK_MAX];
        char vreason[160];
        enum verdict v;
        int i;

        v = verdict_gate(key, cur_hmi, cur_sig, g_usb, decl_target, vreason, sizeof vreason);
        lg("4. verdict : %s", vreason);
        if (v == VERDICT_INCOMPATIBLE) { lg("ABORT: verdict NON VERT (%s). Aucune ecriture.", vreason); return finish(RC_MISMATCH); }

        /* Reconstruction BEFORE the DEJA_CODE short-circuit: a coded HMI with a stale
         * Signature must be refused, not treated as already coded. */
        memset(ncd_blk, 0, sizeof ncd_blk);
        for (i = 0; i < 5; i++) {
            if (read_n(NCD_BLK_PATH[i], ncd_blk[i], NCD_BLK_LEN[i])) {
                lg("ABORT: lecture %s impossible (%s). Aucune ecriture.", NCD_BLK_PATH[i], strerror(errno));
                return finish(RC_ERR);
            }
        }
        unsigned char hdr8[8];
        if (read_n("/dev/eeprom/Coding/Cod_Master/CAF_ID", hdr8, 8)) {
            lg("ABORT: lecture CAF_ID impossible (%s). Aucune ecriture.", strerror(errno));
            return finish(RC_ERR);
        }
        if (ncd_reconstruct(cur_hmi, ncd_blk, hdr8, cur_sig, ncd648)) {
            lg("ABORT: reconstruction impossible (cle differente ou Signature incoherente avec le coding). Aucune ecriture.");
            return finish(RC_MISMATCH);
        }
        lg("4. 648 octets signes reconstruits (ordre + Signature coherents).");

        if (v == VERDICT_DEJA_CODE && have_mirror && memcmp(cur_bak, cur_hmi, HMI_LEN)) {
            /* Only finish an identified transaction, never overwrite an unknown mirror. */
            if (!is_armed || !cafd_ver[0]) return finish(RC_MISMATCH);
            rc = load_car_backup(cafd_ver, hdr8, cur_hmi, cur_sig, &orig, &mod);
            if (rc || !same_set(cur_hmi, cur_sig, &mod) ||
                !is_mix(cur_bak, orig.hmi, mod.hmi, HMI_LEN)) {
                lg("REFUS : miroir divergent sans transaction reconnue.");
                return finish(rc ? rc : RC_MISMATCH);
            }
            /* An interruption may have left the master pair unflushed. */
            blk[0].want = blk[2].want = cur_hmi;
            blk[1].want = cur_sig;
            rc = run_sequence(blk, 3, 1);
            if (rc == RC_OK) lg("5. miroir repare.");
            consume_markers();
            return finish(rc);
        }
        if (v == VERDICT_DEJA_CODE) { lg("4. DEJA CODE (Signature coherente) : saut a l'installation. Aucune ecriture."); return finish(RC_DRYRUN); }

        ce = catalog_find(key);
        ncd_apply_and_sign(ncd648, ce, mod648, modsig);
        lg("4. edit-set applique + Signature recalculee (prefixe %02X%02X%02X%02X).",
           modsig[0], modsig[1], modsig[2], modsig[3]);

        if (!is_armed) { lg("4. DRY-RUN (non arme) : ecrirait le HMI modifie + Signature recalculee. (--arm pour executer)"); return finish(RC_DRYRUN); }

        snprintf(p, sizeof p, "%s/BACKUP/last_write", g_usb);
        mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/BACKUP/last_write/Cod_Master_HMI.mod.bin", g_usb);
        if (save_file(p, mod648, HMI_LEN)) { lg("4. ABORT : copie BACKUP/last_write impossible. Aucune ecriture."); return finish(RC_ERR); }
        snprintf(p, sizeof p, "%s/Signature.mod.bin", bdir);
        if (save_file(p, modsig, SIG_LEN)) { lg("ABORT: cible non sauvegardee. Aucune ecriture."); return finish(RC_ERR); }
        snprintf(p, sizeof p, "%s/BACKUP/last_write/Signature.mod.bin", g_usb);
        if (save_file(p, modsig, SIG_LEN)) { lg("4. ABORT : copie BACKUP/last_write (Signature) impossible. Aucune ecriture."); return finish(RC_ERR); }

        blk[0].want = blk[2].want = mod648;   /* HMI + mirror = first 120 of mod648 */
        blk[1].want = modsig;
        blk[1].present = 1;
        lg("4. ARME (write-signed) : sequence d'ecriture, Signature recalculee ...");
        rc = run_sequence(blk, 3, 1);
        if (rc == RC_OK) {
            lg("5. ECRIT + RELU : HMI modifie + Signature recalculee en place.");
            lg("   Persistance NON prouvee ici : relire apres cycle de contact complet (10 min).");
        }
        consume_markers();
        return finish(rc);
    }

    /* ---- REVERT mode ---- */
    if (is_revert) {
        int coherent = orig_ok || same_set(cur_hmi, cur_sig, &mod);
        lg("4. etat de depart reconnu : %s", orig_ok ? "orig" : coherent ? "mod" : "MELANGE / INCOHERENT");
        if (!is_armed) {
            lg("5. REVERT DRY-RUN : ecrirait le jeu orig. Aucune ecriture. (--arm pour executer)");
            return finish(RC_DRYRUN);
        }
        if (!have_bak) { lg("REVERT REFUSE : sauvegarde incomplete."); return finish(RC_ERR); }
        blk[0].want = blk[2].want = orig.hmi;
        blk[1].want = orig.sig;
        lg("5. REVERT ARME : ecriture du jeu orig ...");
        rc = run_sequence(blk, 3, coherent);
        if (rc == RC_OK) {
            lg("6. REVERT OK : jeu orig ecrit et relu%s.", blk[2].present ? "" : " (miroir Cod_Backup NON traite)");
            lg("   Persistance NON prouvee ici : a confirmer par relecture apres reboot.");
        }
        consume_markers();
        return finish(rc);
    }

    /* ---- plan preview (both plan and pre-write) ---- */
    lg("4. PLAN : differences entre le jeu orig et le jeu mod");
    log_diff(&orig, &mod);

    /* declarative plan: computed target from the read block, read-only */
    {
        const char *build = getenv("CIC_HMIMAIN_BUILD");
        const struct catalog_entry *ce = build && build[0] ? catalog_find(build) : 0;
        if (ce) {
            unsigned char decl_target[HMI_LEN];
            char verr[160];
            int i, nd = 0;
            if (edit_set_validate(ce, verr, sizeof verr) != 0)
                lg("4. EDIT-SET invalide (%s) : aucune ecriture declarative", verr);
            else {
                edit_set_apply(ce, cur_hmi, decl_target);
                for (i = 0; i < HMI_LEN; ++i)
                    if (cur_hmi[i] != decl_target[i]) { lg("     HMI[%d] 0x%02X -> 0x%02X", i, cur_hmi[i], decl_target[i]); ++nd; }
                lg("4. EDIT-SET plan (build %s) : %d octet(s) different(s) sur %d", build, nd, HMI_LEN);
            }
        }
    }

    /* ---- leftover of an interrupted write (power cut, kill): never exit quietly ---- */
    if (!orig_ok && !same_set(cur_hmi, cur_sig, &mod) &&
        is_mix(cur_hmi, orig.hmi, mod.hmi, HMI_LEN) && is_mix(cur_sig, orig.sig, mod.sig, SIG_LEN)) {
        lg("5. ABORT : HMI et Signature sont un MELANGE orig/mod (ecriture interrompue ?). Aucune ecriture.");
        alert_incoherent();
        return finish(RC_INCOHERENT);
    }

    /* ---- gate: `write` AND armed, nothing else ---- */
    if (!is_write || !is_armed) {
        lg("5. DRY-RUN (%s) : AUCUNE ecriture.", !is_write ? "seul le mode `write` ecrit" : "non arme");
        if (!orig_ok) lg("   NB: en l'etat, `write` serait refuse (voiture != reference).");
        return finish(RC_DRYRUN);
    }
    if (!orig_ok) {
        if (same_set(cur_hmi, cur_sig, &mod)) lg("5. ABORT : le jeu mod est DEJA en place. Aucune ecriture.");
        else lg("5. ARME mais ABORT : coding voiture != reference. Aucune ecriture.");
        return finish(RC_MISMATCH);
    }
    /* ---- keep a copy of what is about to be written, for a later revert ---- */
    snprintf(p, sizeof p, "%s/BACKUP/last_write", g_usb);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/BACKUP/last_write/Cod_Master_HMI.mod.bin", g_usb);
    rc = save_file(p, mod.hmi, HMI_LEN);
    snprintf(p, sizeof p, "%s/BACKUP/last_write/Signature.mod.bin", g_usb);
    if (save_file(p, mod.sig, SIG_LEN)) rc = -1;
    if (rc) { lg("5. ABORT : copie BACKUP/last_write impossible. Aucune ecriture."); return finish(RC_ERR); }

    /* ---- ARMED WRITE SEQUENCE ---- */
    blk[0].want = blk[2].want = mod.hmi;
    blk[1].want = mod.sig;
    lg("5. ARME : sequence d'ecriture ...");
    rc = run_sequence(blk, 3, 1);
    if (rc == RC_OK) {
        lg("6. ECRIT + RELU : jeu mod en place%s.", have_mirror ? "" : " (pas de miroir Cod_Backup)");
        lg("   Persistance NON prouvee ici : a confirmer par relecture apres reboot.");
        lg("   Revert : remotehmi_writer revert --arm");
    }
    consume_markers();
    return finish(rc);
}
