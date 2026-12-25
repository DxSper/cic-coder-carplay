#ifndef DX_VERDICT_H
#define DX_VERDICT_H
#include <string.h>
#include "edit_set.h"
#include "catalog.h"
#include "prereq.h"

enum verdict { VERDICT_INCOMPATIBLE = 0, VERDICT_COMPATIBLE = 1, VERDICT_DEJA_CODE = 2 };

/*
 * Fail-closed gate: VERDICT_COMPATIBLE needs every prerequisite. The three boolean
 * prerequisites are the result of separate checks (witnesses from the PSdzData
 * catalog, signature policy from branch D, CarPlay prerequisites incl. MFi); until
 * a check is implemented its caller passes 0 and the verdict refuses. Read-only:
 * this computes the target and decides, it never writes.
 */
/* Witness gate: every edited field's current value must be plausible (in the
 * PSdzData-derived value list). An entry with no witnesses cannot go green, which
 * is what keeps a "theorique" entry from ever being written. Read-only. */
static int witnesses_ok(const struct catalog_entry *ce, const unsigned char *cur,
                        char *reason, int reason_len)
{
    int i, j;
    if (reason && reason_len > 0) reason[0] = '\0';
    if (ce == 0 || cur == 0) { snprintf(reason, reason_len, "bloc manquant pour temoins"); return 0; }
    if (ce->n_witnesses < 1) { snprintf(reason, reason_len, "entree sans temoins valides (theorique)"); return 0; }
    for (i = 0; i < ce->n_witnesses; i++) {
        const struct witness_entry *w = &ce->witnesses[i];
        unsigned char v;
        int found = 0;
        if (w->name == 0 || w->offset >= EDIT_BLOCK_LEN || w->mask == 0 || w->n_valid < 1) {
            snprintf(reason, reason_len, "temoin %d malforme", i);
            return 0;
        }
        v = (unsigned char)(cur[w->offset] & w->mask);
        for (j = 0; j < w->n_valid; j++)
            if (v == w->valid[j]) { found = 1; break; }
        if (!found) {
            snprintf(reason, reason_len, "temoin %s hors valeurs plausibles (0x%02X)", w->name, v);
            return 0;
        }
    }
    return 1;
}

static enum verdict compute_verdict(const char *build, const unsigned char *cur,
                                    unsigned char *target, char *reason, int reason_len,
                                    int signature_ok, int carplay_prereq_ok)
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
    if (!witnesses_ok(ce, cur, reason, reason_len)) return VERDICT_INCOMPATIBLE;
    if (!signature_ok) { snprintf(reason, reason_len, "politique de signature non satisfaite (branche D, P1 en attente)"); return VERDICT_INCOMPATIBLE; }
    if (!carplay_prereq_ok) { snprintf(reason, reason_len, "prerequis CarPlay absents (MFi)"); return VERDICT_INCOMPATIBLE; }
    snprintf(reason, reason_len, "jeu applicable");
    return VERDICT_COMPATIBLE;
}

/* Flow gate: the two implemented prerequisites (signature policy, CarPlay/MFi)
 * are computed here; witnesses are checked from the catalog. This is the single
 * call the menu/writer will use before any write. */
static int signature_policy_ok(const unsigned char *sig, char *reason, int reason_len);
static enum verdict verdict_gate(const char *build, const unsigned char *cur,
                                 const unsigned char *sig, const char *usb,
                                 unsigned char *target, char *reason, int reason_len)
{
    char sig_reason[96];
    if (reason == 0 || reason_len < 1) return VERDICT_INCOMPATIBLE;
    reason[0] = '\0';
    if (!signature_policy_ok(sig, sig_reason, sizeof sig_reason)) {
        snprintf(reason, reason_len, "%s", sig_reason);
        return VERDICT_INCOMPATIBLE;
    }
    if (!carplay_prereq_ok(usb)) {
        snprintf(reason, reason_len, "prerequis CarPlay absents (MFi)");
        return VERDICT_INCOMPATIBLE;
    }
    return compute_verdict(build, cur, target, reason, reason_len, 1, 1);
}

/* Bootloader key ids we hold (sec_ncdkeys.xml). 000003FC = the F30/F10 CIC key,
 * verified by reproducing the car's Signature byte-for-byte. The id itself is read
 * from the SVT/bootloader, NOT from the Signature. */
static const unsigned KNOWN_BL_ID[][4] = {
    { 0x00, 0x00, 0x03, 0xFC },
};
#define N_KNOWN_BL_ID ((int)(sizeof KNOWN_BL_ID / sizeof KNOWN_BL_ID[0]))

static inline int bl_id_known(const unsigned char *bl_id)
{
    int i, j;
    if (bl_id == 0) return 0;
    for (i = 0; i < N_KNOWN_BL_ID; i++) {
        for (j = 0; j < 4; j++) if (bl_id[j] != KNOWN_BL_ID[i][j]) break;
        if (j == 4) return 1;
    }
    return 0;
}

static int signature_policy_ok(const unsigned char *sig, char *reason, int reason_len)
{
    if (reason && reason_len > 0) reason[0] = '\0';
    if (sig == 0) { snprintf(reason, reason_len, "Signature absente"); return 0; }
    if (sig[0] != 0 || sig[1] != 0 || sig[2] != 0 || sig[3] != 0x20) {
        snprintf(reason, reason_len, "Signature non valide (prefixe %02X%02X%02X%02X)",
                 sig[0], sig[1], sig[2], sig[3]);
        return 0;
    }
    return 1;
}

#endif
