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
        printf("ok   ncd_sign matches the real car signature (132 bytes)\n");
        return 0;
    }
    for (i = 0; i < 132; i++)
        if (sig[i] != T_SIG[i]) { printf("FAIL first diff at %d: got 0x%02x want 0x%02x\n", i, sig[i], T_SIG[i]); break; }
    return 1;
}
