/* Host test of edit_set_validate(). Build: gcc -std=gnu99 -Wall -I. edit_set_test.c -o edit_set_test && ./edit_set_test */
#include <stdio.h>
#include <string.h>
#include "edit_set.h"
#include "catalog.h"
#include "verdict.h"
#include "prereq.h"

static int failures = 0;

static struct edit_entry mk(const char *id, unsigned off, unsigned w, unsigned mask, unsigned val)
{
    struct edit_entry e = { id, off, w, mask, val };
    return e;
}

static void expect_valid(const char *what, int rc)
{
    if (rc != 0) { failures++; printf("FAIL %s: expected valid\n", what); }
    else printf("ok   %s\n", what);
}

static void expect_invalid(const char *what, int rc, const char *err)
{
    if (rc == 0) { failures++; printf("FAIL %s: expected invalid, got valid\n", what); }
    else printf("ok   %s -> %s\n", what, err);
}

int main(int argc, char **argv)
{
    const char *usb = argc > 1 ? argv[1] : "key";
    char err[128];
    int i;

    for (i = 0; i < N_CATALOG; i++)
        expect_valid(CATALOG[i].build, edit_set_validate(&CATALOG[i], err, sizeof err));

    {
        struct edit_entry e[] = { mk("REMOTE_HMI", 19, 1, 0x38, 0x38), mk("A4A", 19, 1, 0x80, 0x80) };
        struct catalog_entry c = { "T", "i", "theorique", e, 2 };
        expect_valid("disjoint masks on one byte", edit_set_validate(&c, err, sizeof err));
    }
    {
        struct edit_entry e[] = { mk("x", 120, 1, 0x01, 0x01) };
        struct catalog_entry c = { "T", "i", "theorique", e, 1 };
        expect_invalid("bounds", edit_set_validate(&c, err, sizeof err), err);
    }
    {
        struct edit_entry e[] = { mk("x", 0, 1, 0x00, 0x00) };
        struct catalog_entry c = { "T", "i", "theorique", e, 1 };
        expect_invalid("zero mask", edit_set_validate(&c, err, sizeof err), err);
    }
    {
        struct edit_entry e[] = { mk("x", 0, 1, 0x100, 0x100) };
        struct catalog_entry c = { "T", "i", "theorique", e, 1 };
        expect_invalid("mask wider than width", edit_set_validate(&c, err, sizeof err), err);
    }
    {
        struct edit_entry e[] = { mk("x", 0, 5, 0x01, 0x01) };
        struct catalog_entry c = { "T", "i", "theorique", e, 1 };
        expect_invalid("width out of 1..4", edit_set_validate(&c, err, sizeof err), err);
    }
    {
        struct edit_entry e[] = { mk("a", 19, 1, 0x38, 0x38), mk("b", 19, 1, 0x08, 0x08) };
        struct catalog_entry c = { "T", "i", "theorique", e, 2 };
        expect_invalid("overlap", edit_set_validate(&c, err, sizeof err), err);
    }
    {
        struct edit_entry e[] = { mk("x", 0, 1, 0x07, 0x0f) };
        struct catalog_entry c = { "T", "i", "theorique", e, 1 };
        expect_invalid("value outside mask", edit_set_validate(&c, err, sizeof err), err);
    }

    {
        unsigned char cur[EDIT_BLOCK_LEN], out[EDIT_BLOCK_LEN];
        memset(cur, 0, sizeof cur);
        cur[19] = 0x44; cur[49] = 0x10; cur[56] = 0x6a;
        edit_set_apply(&CATALOG[0], cur, out);
        if (out[19] == 0xcc && out[49] == 0x18 && out[56] == 0x6e && out[3] == 0x40)
            printf("ok   apply matches Q3 (b19 0xcc, b49 0x18, b56 0x6e, SVS b3 0x40)\n");
        else { failures++; printf("FAIL apply: b19=0x%02x b49=0x%02x b56=0x%02x b3=0x%02x\n", out[19], out[49], out[56], out[3]); }
    }

    {
        unsigned char cur[EDIT_BLOCK_LEN], target[EDIT_BLOCK_LEN];
        memset(cur, 0, sizeof cur);
        cur[19] = 0x44; cur[49] = 0x10; cur[56] = 0x6a;
        if (compute_verdict("B1107-501-1123S", cur, target, err, sizeof err, 1, 1) == VERDICT_COMPATIBLE)
            printf("ok   verdict compatible (prereqs ok)\n");
        else { failures++; printf("FAIL verdict compatible: %s\n", err); }
    }
    {
        unsigned char cur[EDIT_BLOCK_LEN], target[EDIT_BLOCK_LEN];
        memset(cur, 0, sizeof cur);
        cur[3] = 0x40; cur[19] = 0xcc; cur[49] = 0x18; cur[56] = 0x6e;
        if (compute_verdict("B1107-501-1123S", cur, target, err, sizeof err, 1, 1) == VERDICT_DEJA_CODE)
            printf("ok   verdict deja code\n");
        else { failures++; printf("FAIL verdict deja code: %s\n", err); }
    }
    {
        unsigned char cur[EDIT_BLOCK_LEN], target[EDIT_BLOCK_LEN];
        memset(cur, 0, sizeof cur);
        if (compute_verdict("UNKNOWN", cur, target, err, sizeof err, 1, 1) == VERDICT_INCOMPATIBLE)
            printf("ok   verdict build absent -> %s\n", err);
        else { failures++; printf("FAIL verdict build absent\n"); }
    }
    {
        unsigned char cur[EDIT_BLOCK_LEN], target[EDIT_BLOCK_LEN];
        memset(cur, 0, sizeof cur);
        cur[19] = 0x20;   /* REMOTE_HMI = 0x20 : hors valeurs plausibles */
        if (compute_verdict("B1107-501-1123S", cur, target, err, sizeof err, 1, 1) == VERDICT_INCOMPATIBLE
            && strstr(err, "REMOTE_HMI"))
            printf("ok   verdict witness hors valeurs -> %s\n", err);
        else { failures++; printf("FAIL verdict witness hors valeurs: %s\n", err); }
    }
    {
        struct edit_entry e[] = { mk("x", 0, 1, 0x38, 0x08) };
        struct catalog_entry c = { "T", "i", "theorique", e, 1, 0, 0 };
        unsigned char cur[EDIT_BLOCK_LEN];
        memset(cur, 0, sizeof cur);
        if (!witnesses_ok(&c, cur, err, sizeof err) && strstr(err, "temoins"))
            printf("ok   entry sans temoins -> %s\n", err);
        else { failures++; printf("FAIL entry sans temoins: %s\n", err); }
    }

    if (carplay_prereq_ok(usb))
        printf("ok   MFi files at USB root with expected sizes\n");
    else { failures++; printf("FAIL MFi prereq present\n"); }
    if (!carplay_prereq_ok(""))
        printf("ok   MFi prereq empty usb -> absent\n");
    else { failures++; printf("FAIL MFi prereq empty usb\n"); }
    if (!carplay_prereq_ok(0))
        printf("ok   MFi prereq null usb -> absent\n");
    else { failures++; printf("FAIL MFi prereq null usb\n"); }
    if (!carplay_prereq_ok("/nonexistent-dx-xyz"))
        printf("ok   MFi prereq missing dir -> absent\n");
    else { failures++; printf("FAIL MFi prereq missing dir\n"); }

    {
        unsigned char sig[4] = { 0x00, 0x00, 0x00, 0x20 };
        if (signature_policy_ok(sig, err, sizeof err))
            printf("ok   signature policy prefixe 00000020 valide\n");
        else { failures++; printf("FAIL signature policy valid: %s\n", err); }
    }
    {
        unsigned char sig[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
        if (!signature_policy_ok(sig, err, sizeof err) && strstr(err, "Signature non valide"))
            printf("ok   signature policy garbage -> %s\n", err);
        else { failures++; printf("FAIL signature policy garbage\n"); }
    }

    {
        unsigned char cur[EDIT_BLOCK_LEN], target[EDIT_BLOCK_LEN];
        unsigned char bad_sig[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
        unsigned char ok_sig[4] = { 0x00, 0x00, 0x00, 0x20 };
        memset(cur, 0, sizeof cur);
        cur[19] = 0x44;
        if (verdict_gate("B1107-501-1123S", cur, bad_sig, usb, target, err, sizeof err) == VERDICT_INCOMPATIBLE && strstr(err, "Signature non valide"))
            printf("ok   verdict gate signature non valide -> %s\n", err);
        else { failures++; printf("FAIL verdict gate signature non valide: %s\n", err); }
        if (verdict_gate("B1107-501-1123S", cur, ok_sig, "", target, err, sizeof err) == VERDICT_INCOMPATIBLE && strstr(err, "MFi"))
            printf("ok   verdict gate missing MFi -> %s\n", err);
        else { failures++; printf("FAIL verdict gate missing MFi: %s\n", err); }
        if (verdict_gate("B1107-501-1123S", cur, ok_sig, usb, target, err, sizeof err) == VERDICT_COMPATIBLE)
            printf("ok   verdict gate compatible (witnesses + signature + MFi)\n");
        else { failures++; printf("FAIL verdict gate compatible: %s\n", err); }
    }
    {
        unsigned char cur[EDIT_BLOCK_LEN], target[EDIT_BLOCK_LEN];
        unsigned char ok_sig[4] = { 0x00, 0x00, 0x00, 0x20 };
        memset(cur, 0, sizeof cur);
        cur[19] = 0x20;   /* REMOTE_HMI hors valeurs plausibles */
        if (verdict_gate("B1107-501-1123S", cur, ok_sig, usb, target, err, sizeof err) == VERDICT_INCOMPATIBLE && strstr(err, "REMOTE_HMI"))
            printf("ok   verdict gate witness hors valeurs -> %s\n", err);
        else { failures++; printf("FAIL verdict gate witness hors valeurs: %s\n", err); }
    }

    {
        unsigned char cafid[8] = { 0x05, 0x00, 0x00, 0x00, 0xF9, 0x07, 0x06, 0x3B };
        char v[16];
        cafd_version(cafid, v, sizeof v);
        if (!strcmp(v, "007_006_059") && catalog_find("007_006_059") != 0 && catalog_find("006_008_004") == 0)
            printf("ok   CAFD version key %s -> entry, FDL name absent\n", v);
        else { failures++; printf("FAIL CAFD version key: %s\n", v); }
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("all edit-set validation checks passed\n");
    return 0;
}
