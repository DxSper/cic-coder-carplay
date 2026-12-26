#ifndef DX_PREREQ_H
#define DX_PREREQ_H
#include <sys/stat.h>
#include <stdio.h>

#define MFI_IDENTITY_LEN 67
#define MFI_CERT_LEN     607

/* usb is the mounted stick root, not the template's parent directory.
 * Check structure and sizes only; this does not authenticate the identity. */
static int carplay_prereq_ok(const char *usb)
{
    char p[512];
    struct stat st;
    int n;
    if (usb == 0 || usb[0] == '\0') return 0;
    n = snprintf(p, sizeof p, "%s/MFI/identity.pk8", usb);
    if (n < 0 || (size_t)n >= sizeof p || stat(p, &st) != 0 ||
        !S_ISREG(st.st_mode) || st.st_size != MFI_IDENTITY_LEN) return 0;
    n = snprintf(p, sizeof p, "%s/MFI/certificate.p7b", usb);
    if (n < 0 || (size_t)n >= sizeof p || stat(p, &st) != 0 ||
        !S_ISREG(st.st_mode) || st.st_size != MFI_CERT_LEN) return 0;
    return 1;
}

#endif
