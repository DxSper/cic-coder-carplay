#ifndef HMI_PROFILES_H
#define HMI_PROFILES_H
/* Per-build knob profile for CIC HIGH HmiMain.
 *
 * Each firmware build places the iDrive controller objects at build-specific vtable
 * addresses, so one profile pins them for one known build. A build that is not in this
 * table is REFUSED (the menu can't be navigated and nothing is written) — never guessed,
 * because reading the knob at the wrong addresses would be meaningless.
 *
 * To add a build:
 *   1. Get that unit's HmiMain ELF and run `python tools/knob_profile.py "<tag>" <HmiMain.elf>`
 *      (reads the two _ZTV symbol addresses for CccsRotaryEncoder and CccsPushButton).
 *   2. Confirm the state offsets at runtime with tools/dxknob_probe.
 *   3. Add a row below and verify on the car before shipping it.
 *
 * vt_* are the bare _ZTV symbol values; a live object's vptr is that + 8 (Itanium ABI). */
struct hmi_profile {
    const char   *tag;          /* human label for this build (shown in logs/UI when matched) */
    unsigned long vt_rotary;    /* _ZTV ...CccsRotaryEncoder */
    unsigned long vt_push;      /* _ZTV ...CccsPushButton */
    unsigned      rot_state;    /* offset of the rotary state u32 (abs pos<<16 | counter) */
    unsigned      psh_state;    /* offset of the push state block u32[5] */
    unsigned      field_press;  /* v[3] value meaning "knob push" (not a hard key, not a tilt) */
};

static const struct hmi_profile HMI_PROFILES[] = {
    /* BMW F30 CIC HIGH, measured on the real unit (knob/KNOB-RE-NOTES.md, verified 2026-12). */
    { "B1107-501-1123S", 0x0920c86cUL, 0x0920c828UL, 0x84, 0x84, 0x1e },
};
#define N_HMI_PROFILES ((int)(sizeof HMI_PROFILES / sizeof HMI_PROFILES[0]))
#endif
