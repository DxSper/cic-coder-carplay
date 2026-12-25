#ifndef DX_CATALOG_H
#define DX_CATALOG_H
#include "edit_set.h"
#include <string.h>

/*
 * CIC HIGH CarPlay coding: the six parameters, set to aktiv.
 *
 * Offsets/masks are IDENTICAL across F30 (I-Stufe M15361A) and F10 (M11232A),
 * both on HmiMain B1107-501-1123S. Decode rule (value = (byte & mask) >> ntz(mask))
 * confirmed against the real F10 log (Q1) and the write validated on the bench
 * (Q3, out-accel): only the mask bits move.
 *
 * SVS (byte 3, mask 0x40) is the voice/mic path required by the MMI project. The
 * competitor's write is `coding[3] |= 0x40` (hard literal); their confirm checks bit
 * 7 (0x80) instead — flagged, and on the F30 both bits are already set so the edit is
 * a no-op there. It is coded aktiv so a car with SVS off gets it on.
 *
 * Status "voiture": the F30 was coded on the car and survived a power cycle; the F10
 * (same build) is bench-validated, car acceptance pending.
 */
static const struct edit_entry EDITS_1123S[] = {
    { "REMOTE_HMI",        19, 1, 0x38, 0x08 },
    { "A4A",               19, 1, 0x80, 0x80 },
    { "TERMINAL_UI",       49, 1, 0x08, 0x08 },
    { "A4A_REMOTE_APPS",   56, 1, 0x04, 0x04 },
    { "CONNECTED_DRIVE",   56, 1, 0x40, 0x40 },
    { "SVS",                3, 1, 0x40, 0x40 },
};

/*
 * Witnesses for B1107-501-1123S, from the PSdzData CAFD dictionary
 * (CAFD_000000F9): each edited parameter's valid values. The five 1-bit params
 * accept {nicht_aktiv, aktiv}; REMOTE_HMI is 3-bit (mask 0x38) with the three
 * documented states {nicht_aktiv=0x00, aktiv=0x08, restricted=0x10} — one-hot,
 * bit 5 (0x20) is reserved and any other pattern is refused. The current field
 * must be plausible BEFORE the verdict goes green; the F30's own values
 * (REMOTE_HMI=0x00, A4A=0x00, TERMINAL_UI=0x00, A4A_REMOTE_APPS=0x00,
 * CONNECTED_DRIVE=0x40, SVS=0x40) all pass.
 */
static const struct witness_entry WITNESSES_1123S[] = {
    { "REMOTE_HMI",      19, 0x38, 3, { 0x00, 0x08, 0x10 } },
    { "A4A",             19, 0x80, 2, { 0x00, 0x80 } },
    { "TERMINAL_UI",     49, 0x08, 2, { 0x00, 0x08 } },
    { "A4A_REMOTE_APPS", 56, 0x04, 2, { 0x00, 0x04 } },
    { "CONNECTED_DRIVE", 56, 0x40, 2, { 0x00, 0x40 } },
    { "SVS",              3, 0x40, 2, { 0x00, 0x40 } },
};

/* Last 8 bytes of the signed data: CAFD ID block @0x340000, fixed per build. */
static const unsigned char CAFD_HEADER_1123S[8] = {
    0x05, 0x00, 0x00, 0x00, 0xF9, 0x07, 0x06, 0x3B,
};

static const struct catalog_entry CATALOG[] = {
    { "B1107-501-1123S", "M15361A/M11232A", "voiture", EDITS_1123S,
      (int)(sizeof EDITS_1123S / sizeof EDITS_1123S[0]),
      WITNESSES_1123S, (int)(sizeof WITNESSES_1123S / sizeof WITNESSES_1123S[0]) },
};
#define N_CATALOG ((int)(sizeof CATALOG / sizeof CATALOG[0]))

static inline const struct catalog_entry *catalog_find(const char *build)
{
    int i;
    if (build == 0) return 0;
    for (i = 0; i < N_CATALOG; i++)
        if (strcmp(CATALOG[i].build, build) == 0) return &CATALOG[i];
    return 0;
}
#endif
