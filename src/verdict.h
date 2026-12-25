#ifndef DX_VERDICT_H
#define DX_VERDICT_H
#include <string.h>
#include "edit_set.h"
#include "catalog.h"

enum verdict { VERDICT_INCOMPATIBLE = 0, VERDICT_COMPATIBLE = 1, VERDICT_DEJA_CODE = 2 };

static const struct catalog_entry *catalog_find(const char *build)
{
    int i;
    if (build == 0) return 0;
    for (i = 0; i < N_CATALOG; i++)
        if (strcmp(CATALOG[i].build, build) == 0) return &CATALOG[i];
    return 0;
}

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

#endif
