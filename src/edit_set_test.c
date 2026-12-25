/* Host test of edit_set_validate(). Build: gcc -std=gnu99 -Wall -I. edit_set_test.c -o edit_set_test && ./edit_set_test */
#include <stdio.h>
#include <string.h>
#include "edit_set.h"
#include "catalog.h"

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

int main(void)
{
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
        if (out[19] == 0xcc && out[49] == 0x18 && out[56] == 0x6e)
            printf("ok   apply matches Q3 (b19 0xcc, b49 0x18, b56 0x6e)\n");
        else { failures++; printf("FAIL apply: b19=0x%02x b49=0x%02x b56=0x%02x\n", out[19], out[49], out[56]); }
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("all edit-set validation checks passed\n");
    return 0;
}
