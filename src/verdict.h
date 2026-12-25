#ifndef DX_VERDICT_H
#define DX_VERDICT_H
#include <string.h>
#include "edit_set.h"
#include "catalog.h"

enum verdict { VERDICT_INCOMPATIBLE = 0, VERDICT_COMPATIBLE = 1, VERDICT_DEJA_CODE = 2 };

/*
 * Fail-closed gate: VERDICT_COMPATIBLE needs every prerequisite. The three boolean
 * prerequisites are the result of separate checks (witnesses from the PSdzData
 * catalog, signature policy from branch D, CarPlay prerequisites incl. MFi); until
 * a check is implemented its caller passes 0 and the verdict refuses. Read-only:
 * this computes the target and decides, it never writes.
 */
static enum verdict compute_verdict(const char *build, const unsigned char *cur,
                                    unsigned char *target, char *reason, int reason_len,
                                    int witnesses_ok, int signature_ok, int carplay_prereq_ok)
{
    const struct catalog_entry *ce;

    if (reason == 0 || reason_len < 1) return VERDICT_INCOMPATIBLE;
    reason[0] = '\0';
    ce = catalog_find(build);
    if (ce == 0) { snprintf(reason, reason_len, "build %s absent du catalogue", build ? build : "(null)"); return VERDICT_INCOMPATIBLE; }
    if (edit_set_validate(ce, reason, reason_len) != 0) return VERDICT_INCOMPATIBLE;
    if (cur == 0 || target == 0) { snprintf(reason, reason_len, "bloc manquant"); return VERDICT_INCOMPATIBLE; }
    edit_set_apply(ce, cur, target);
    if (memcmp(cur, target, EDIT_BLOCK_LEN) == 0) { snprintf(reason, reason_len, "valeurs cibles deja en place"); return VERDICT_DEJA_CODE; }
    if (!witnesses_ok) { snprintf(reason, reason_len, "temoins non verifies (PSdzData en attente)"); return VERDICT_INCOMPATIBLE; }
    if (!signature_ok) { snprintf(reason, reason_len, "politique de signature non satisfaite (branche D, P1 en attente)"); return VERDICT_INCOMPATIBLE; }
    if (!carplay_prereq_ok) { snprintf(reason, reason_len, "prerequis CarPlay absents (MFi)"); return VERDICT_INCOMPATIBLE; }
    snprintf(reason, reason_len, "jeu applicable");
    return VERDICT_COMPATIBLE;
}

/* Known signing BL_IDs (first 4 bytes of the Signature). The trousseau is the
 * exhaustive index extracted from PSdzData (directive item 5); this first entry
 * is 000003FC, the F30/F10 bootloader key, verified on the car. */
static const unsigned KNOWN_BL_ID[][4] = {
    { 0x00, 0x00, 0x03, 0xFC },
};
#define N_KNOWN_BL_ID ((int)(sizeof KNOWN_BL_ID / sizeof KNOWN_BL_ID[0]))

static int bl_id_known(const unsigned char *sig)
{
    int i, j;
    if (sig == 0) return 0;
    for (i = 0; i < N_KNOWN_BL_ID; i++) {
        for (j = 0; j < 4; j++) if (sig[j] != KNOWN_BL_ID[i][j]) break;
        if (j == 4) return 1;
    }
    return 0;
}

static int signature_policy_ok(const unsigned char *sig, char *reason, int reason_len)
{
    if (reason && reason_len > 0) reason[0] = '\0';
    if (!bl_id_known(sig)) {
        if (reason && reason_len > 0)
            snprintf(reason, reason_len, "KEY_ID_UNKNOWN %02X%02X%02X%02X",
                     sig ? sig[0] : 0, sig ? sig[1] : 0, sig ? sig[2] : 0, sig ? sig[3] : 0);
        return 0;
    }
    return 1;
}

#endif
