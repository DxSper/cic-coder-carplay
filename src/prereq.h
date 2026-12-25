#ifndef DX_PREREQ_H
#define DX_PREREQ_H
#include <sys/stat.h>
#include <stdio.h>

#define MFI_IDENTITY_LEN 67
#define MFI_CERT_LEN     607

/* CarPlay prerequisite: the shared MFi identity must be present and intact
 * (non-truncated) on the stick before install is allowed. Size-check only;
 * a full SHA-256 check can be added when the write gate is wired. */
static int carplay_prereq_ok(const char *usb)
{
    char p[512];
    struct stat st;
    if (usb == 0 || usb[0] == '\0') return 0;
    snprintf(p, sizeof p, "%s/key/MFI/identity.pk8", usb);
    if (stat(p, &st) != 0 || st.st_size != MFI_IDENTITY_LEN) return 0;
    snprintf(p, sizeof p, "%s/key/MFI/certificate.p7b", usb);
    if (stat(p, &st) != 0 || st.st_size != MFI_CERT_LEN) return 0;
    return 1;
}

#endif
