/* End-to-end check of the on-stick NCD signer against the real car. */
#include <stdio.h>
#include <string.h>
#include "ncd_sign.h"
#include "ncd_test_vec.h"

int main(void)
{
    unsigned char sig[132];
    int i;
    ncd_sign_132(T_NCD, sig);
    if (memcmp(sig, T_SIG, 132) == 0) {
        printf("ok   ncd_sign matches the reference signature (132 bytes)\n");
    } else {
        for (i = 0; i < 132; i++)
            if (sig[i] != T_SIG[i]) { printf("FAIL first diff at %d: got 0x%02x want 0x%02x\n", i, sig[i], T_SIG[i]); break; }
        return 1;
    }

    {
        unsigned char out648[648], nsig[132];
        ncd_apply_and_sign(T_NCD, &CATALOG[0], out648, nsig);
        if (out648[19] == 0xcc && out648[49] == 0x68 && out648[56] == 0x6e)
            printf("ok   apply edits HMI (b19 0xcc, b49 0x68, b56 0x6e)\n");
        else { printf("FAIL apply: b19=0x%02x b49=0x%02x b56=0x%02x\n", out648[19], out648[49], out648[56]); return 1; }
        if (nsig[0] == 0 && nsig[1] == 0 && nsig[2] == 0 && nsig[3] == 0x20 && memcmp(nsig, T_SIG, 132) != 0)
            printf("ok   re-sign after edit (prefix 00000020, differs from original)\n");
        else { printf("FAIL re-sign: prefix %02x%02x%02x%02x, differs=%d\n", nsig[0], nsig[1], nsig[2], nsig[3], memcmp(nsig, T_SIG, 132) != 0); return 1; }
    }
    {
        unsigned char blk[5][NCD_BLK_MAX], hmi[120], hdr[8], out[648];
        int i;
        memcpy(hmi, T_NCD, 120);
        memcpy(hdr, T_NCD + 640, 8);
        for (i = 0; i < 5; i++) memset(blk[i], 0, NCD_BLK_MAX);
        memcpy(blk[0], T_NCD + 240, 120);   /* group@0x300200, swapped */
        memcpy(blk[1], T_NCD + 120, 120);   /* group@0x300100 */
        memcpy(blk[2], T_NCD + 360, 80);    /* group@0x300300 */
        memcpy(blk[3], T_NCD + 540, 100);   /* group@0x300500, swapped */
        memcpy(blk[4], T_NCD + 440, 100);   /* group@0x300400 */
        if (ncd_reconstruct(hmi, blk, hdr, T_SIG, out) == 0 && memcmp(out, T_NCD, 648) == 0)
            printf("ok   reconstruct finds the order from shuffled blocks\n");
        else { printf("FAIL reconstruct shuffled blocks\n"); return 1; }
        {
            unsigned char bad[132]; memcpy(bad, T_SIG, 132); bad[5] ^= 0xFF;
            if (ncd_reconstruct(hmi, blk, hdr, bad, out) != 0)
                printf("ok   reconstruct refuses a non-matching signature\n");
            else { printf("FAIL reconstruct accepted bad sig\n"); return 1; }
        }
    }
    return 0;
}
