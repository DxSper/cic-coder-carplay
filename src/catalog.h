#ifndef DX_CATALOG_H
#define DX_CATALOG_H
#include "edit_set.h"
#include <string.h>

/*
 * CIC HIGH CarPlay coding: the five parameters, set to aktiv.
 *
 * Offsets/masks are IDENTICAL across F30 (I-Stufe M15361A) and F10 (M11232A),
 * both on HmiMain B1107-501-1123S. Decode rule (value = (byte & mask) >> ntz(mask))
 * confirmed against the real F10 log (Q1) and the write validated on the bench
 * (Q3, out-accel): only the mask bits move.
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
};

static const struct catalog_entry CATALOG[] = {
    { "B1107-501-1123S", "M15361A/M11232A", "voiture", EDITS_1123S,
      (int)(sizeof EDITS_1123S / sizeof EDITS_1123S[0]) },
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
