/* ncd_sign_cli: offline CLI for ncd_apply_and_sign. usage: ncd_sign_cli <in648> <out132>
 * (sign as-is) or ncd_sign_cli -a <in648> <out648> <out132> (apply 1123S edit-set, sign). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "ncd_sign.h"

#define NCD_LEN 648
#define SIG_LEN 132

static int read_all(const char *path, unsigned char *buf, long n)
{
    FILE *f = fopen(path, "rb");
    long got;
    if (!f) return -1;
    got = (long)fread(buf, 1, (size_t)n, f);
    fclose(f);
    return got == n ? 0 : -1;
}

static int write_all(const char *path, const unsigned char *buf, long n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    if (fwrite(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); return -1; }
    return fclose(f) != 0 ? -1 : 0;
}

int main(int argc, char **argv)
{
    unsigned char in648[NCD_LEN], out648[NCD_LEN], sig132[SIG_LEN];
    int apply = 0;
    const char *inp, *outp, *outsig;

    if (argc >= 2 && !strcmp(argv[1], "-a")) {
        apply = 1;
        if (argc != 5) { fprintf(stderr, "usage: %s -a <in648> <out648> <out132>\n", argv[0]); return 1; }
        inp = argv[2]; outp = argv[3]; outsig = argv[4];
    } else if (argc == 3) {
        inp = argv[1]; outp = argv[2]; outsig = NULL;
    } else {
        fprintf(stderr, "usage: %s [ -a ] <in648> [<out648>] <out132>\n", argv[0]);
        return 1;
    }

    if (read_all(inp, in648, NCD_LEN)) { fprintf(stderr, "read %s: %s\n", inp, strerror(errno)); return 2; }

    if (apply) {
        ncd_apply_and_sign(in648, &CATALOG[0], out648, sig132);
        if (write_all(outp, out648, NCD_LEN)) { fprintf(stderr, "write %s: %s\n", outp, strerror(errno)); return 3; }
    } else {
        ncd_sign_132(in648, sig132);
    }

    if (write_all(outsig ? outsig : outp, sig132, SIG_LEN)) {
        fprintf(stderr, "write %s: %s\n", outsig ? outsig : outp, strerror(errno));
        return 3;
    }
    printf("signed %d bytes -> 132-byte Signature (BL_ID %02X%02X%02X%02X)\n",
           NCD_LEN, sig132[0], sig132[1], sig132[2], sig132[3]);
    return 0;
}
