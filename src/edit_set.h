#ifndef DX_EDIT_SET_H
#define DX_EDIT_SET_H

/*
 * Declarative coding edit-set + compatibility catalog for CIC HIGH.
 *
 * Replaces the fixed pre-signed blob set. An edit is id / offset / mask / value /
 * width over the 120-byte Cod_Master/HMI block; the catalog is keyed by the HmiMain
 * build string (I-Stufe is informational only, witnesses are the real condition).
 * The writer computes the target from the block read in the car, so no reference
 * blob match is required. edit_set_validate() is mandatory before any use.
 *
 * Validation rules (spec deliverable A):
 *   - bounds:        offset + width <= EDIT_BLOCK_LEN
 *   - mask non-null
 *   - coherent width: 1..4, and the mask fits in `width` bytes
 *   - no overlap:    no bit of the block is claimed by two entries
 * plus one sanity rule: value must not set bits outside the mask.
 *
 * Host test: compile src/edit_set_test.c with any host C compiler and run it.
 */

#include <stdio.h>

#define EDIT_BLOCK_LEN 120

struct edit_entry {
    const char *id;      /* parameter name, e.g. "REMOTE_HMI" */
    unsigned    offset;  /* byte offset in the block */
    unsigned    width;   /* bytes spanned (1..4) */
    unsigned    mask;    /* big-endian mask across `width` bytes */
    unsigned    value;   /* target value; only bits inside `mask` are written */
};

/* Witness: a field whose current value must be PLAUSIBLE before the verdict can
 * go green. Derived from the PSdzData CAFD dictionary (per-parameter valid values).
 * `valid` holds the plausible (byte & mask) values; n_valid is 1..4. */
struct witness_entry {
    const char *name;
    unsigned    offset;   /* byte offset in the block */
    unsigned char mask;   /* field bits in that byte */
    unsigned char n_valid;
    unsigned char valid[4];
};

struct catalog_entry {
    const char *build;   /* key: HmiMain build string, e.g. "B1107-501-1123S" */
    const char *istufe;  /* informational only, e.g. "M15361A/M11232A" */
    const char *status;  /* "theorique" | "banc" | "voiture" */
    const struct edit_entry *edits;
    int          n_edits;
    const struct witness_entry *witnesses;
    int          n_witnesses;
};

/* Returns 0 when valid; otherwise -1 with the reason in err[0..err_len). */
static inline int edit_set_validate(const struct catalog_entry *ce, char *err, int err_len)
{
    unsigned claimed[EDIT_BLOCK_LEN];
    int i, j;

    if (err == 0 || err_len < 1) return -1;
    err[0] = '\0';
    if (ce == 0) { snprintf(err, err_len, "null catalog entry"); return -1; }
    if (ce->build == 0 || ce->build[0] == '\0') { snprintf(err, err_len, "empty build key"); return -1; }
    if (ce->n_edits < 1) { snprintf(err, err_len, "%s: no edits", ce->build); return -1; }
    for (i = 0; i < EDIT_BLOCK_LEN; i++) claimed[i] = 0u;

    for (i = 0; i < ce->n_edits; i++) {
        const struct edit_entry *e = &ce->edits[i];
        if (e->id == 0 || e->id[0] == '\0') { snprintf(err, err_len, "%s: edit %d has empty id", ce->build, i); return -1; }
        if (e->width < 1 || e->width > 4) { snprintf(err, err_len, "%s: width %u not in 1..4", e->id, e->width); return -1; }
        if (e->mask == 0) { snprintf(err, err_len, "%s: zero mask", e->id); return -1; }
        if ((e->mask >> (8 * e->width)) != 0) { snprintf(err, err_len, "%s: mask 0x%x does not fit width %u", e->id, e->mask, e->width); return -1; }
        if (e->offset + e->width > EDIT_BLOCK_LEN) { snprintf(err, err_len, "%s: offset %u + width %u out of bounds (> %u)", e->id, e->offset, e->width, (unsigned)EDIT_BLOCK_LEN); return -1; }
        if ((e->value & ~e->mask) != 0) { snprintf(err, err_len, "%s: value 0x%x sets bits outside mask 0x%x", e->id, e->value, e->mask); return -1; }
        for (j = 0; j < (int)e->width; j++) {
            unsigned mb = (e->mask >> (8 * (e->width - 1 - j))) & 0xffu;
            if (claimed[e->offset + j] & mb) { snprintf(err, err_len, "%s: overlaps another edit at byte %u", e->id, e->offset + (unsigned)j); return -1; }
            claimed[e->offset + j] |= mb;
        }
    }
    return 0;
}

static inline void edit_set_apply(const struct catalog_entry *ce,
                                  const unsigned char *cur, unsigned char *out)
{
    int i, j;
    for (i = 0; i < EDIT_BLOCK_LEN; i++) out[i] = cur[i];
    for (i = 0; i < ce->n_edits; i++) {
        const struct edit_entry *e = &ce->edits[i];
        for (j = 0; j < (int)e->width; j++) {
            unsigned mb = (e->mask >> (8 * (e->width - 1 - j))) & 0xffu;
            unsigned vb = (e->value >> (8 * (e->width - 1 - j))) & 0xffu;
            out[e->offset + j] = (unsigned char)((out[e->offset + j] & ~mb) | vb);
        }
    }
}

#endif
