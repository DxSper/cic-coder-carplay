#ifndef DX_NCD_SIGN_H
#define DX_NCD_SIGN_H
#include <stdint.h>
#include <string.h>
#include "edit_set.h"
#include "catalog.h"
#include "key_000003FC.h"

/* NCD signer for the CIC, on-stick: MD5 (RFC 1321) + RSA-1024 (e=3) with CRT.
 * Verified against the real car NCD + Signature (see ncd_sign_test.c). */

/* ================= MD5 ================= */

typedef struct {
    uint32_t a, b, c, d;
    uint64_t len;
    unsigned char buf[64];
    unsigned buflen;
} md5_ctx;

static const uint32_t MD5_K[64] = {
    0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu, 0x4787c62au, 0xa8304613u, 0xfd469501u,
    0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu, 0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u,
    0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau, 0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
    0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu, 0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au,
    0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu, 0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
    0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u, 0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
    0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
    0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u, 0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u
};
static const unsigned MD5_S[64] = {
    7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
    5,9,14,20, 5,9,14,20, 5,9,14,20, 5,9,14,20,
    4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
    6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
};

static uint32_t md5_rol(uint32_t x, unsigned s) { return (x << s) | (x >> (32u - s)); }

static void md5_block(md5_ctx *c, const unsigned char *p)
{
    uint32_t M[16], A = c->a, B = c->b, Cc = c->c, D = c->d;
    int i;
    for (i = 0; i < 16; i++)
        M[i] = (uint32_t)p[4*i] | ((uint32_t)p[4*i+1] << 8) | ((uint32_t)p[4*i+2] << 16) | ((uint32_t)p[4*i+3] << 24);
    for (i = 0; i < 64; i++) {
        uint32_t F; int g;
        if (i < 16)      { F = (B & Cc) | (~B & D);     g = i; }
        else if (i < 32) { F = (D & B) | (~D & Cc);     g = (5*i + 1) & 15; }
        else if (i < 48) { F = B ^ Cc ^ D;              g = (3*i + 5) & 15; }
        else             { F = Cc ^ (B | ~D);           g = (7*i) & 15; }
        { uint32_t t = D; D = Cc; Cc = B;
          B = B + md5_rol(A + F + MD5_K[i] + M[g], MD5_S[i]);
          A = t; }
    }
    c->a += A; c->b += B; c->c += Cc; c->d += D;
}

static void md5_init(md5_ctx *c)
{
    c->a = 0x67452301u; c->b = 0xefcdab89u; c->c = 0x98badcfeu; c->d = 0x10325476u;
    c->len = 0; c->buflen = 0;
}

static void md5_update(md5_ctx *c, const unsigned char *p, size_t n)
{
    c->len += n;
    while (n > 0) {
        size_t take = 64u - c->buflen;
        if (take > n) take = n;
        memcpy(c->buf + c->buflen, p, take);
        c->buflen += (unsigned)take;
        p += take; n -= take;
        if (c->buflen == 64) { md5_block(c, c->buf); c->buflen = 0; }
    }
}

static void md5_final(md5_ctx *c, unsigned char out[16])
{
    uint64_t bits = c->len * 8u;
    unsigned char pad[72];
    size_t padlen;
    c->buf[c->buflen++] = 0x80;
    if (c->buflen > 56) { memset(c->buf + c->buflen, 0, 64 - c->buflen); md5_block(c, c->buf); c->buflen = 0; }
    memset(c->buf + c->buflen, 0, 56 - c->buflen);
    for (int i = 0; i < 8; i++) c->buf[56 + i] = (unsigned char)(bits >> (8*i));
    md5_block(c, c->buf);
    for (int i = 0; i < 4; i++) { out[i] = (unsigned char)(c->a >> (8*i)); }
    for (int i = 0; i < 4; i++) { out[4+i] = (unsigned char)(c->b >> (8*i)); }
    for (int i = 0; i < 4; i++) { out[8+i] = (unsigned char)(c->c >> (8*i)); }
    for (int i = 0; i < 4; i++) { out[12+i] = (unsigned char)(c->d >> (8*i)); }
    (void)pad; (void)padlen;
}

/* ================= big-int (uint32_t limbs, little-endian) ================= */

static void be_to_limbs(uint32_t *limbs, const unsigned char *be, int nbytes)
{
    int n = nbytes / 4, i;
    for (i = 0; i < n; i++)
        limbs[i] = ((uint32_t)be[nbytes-4-4*i] << 24) | ((uint32_t)be[nbytes-3-4*i] << 16)
                 | ((uint32_t)be[nbytes-2-4*i] << 8) | be[nbytes-1-4*i];
}

static int bn_cmp(const uint32_t *a, const uint32_t *b, int n)
{
    int i;
    for (i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

static int bn_sub(uint32_t *a, const uint32_t *b, int n)
{
    uint64_t borrow = 0;
    int i;
    for (i = 0; i < n; i++) {
        uint64_t ai = a[i], bi = (uint64_t)b[i] + borrow;
        borrow = (ai < bi);
        a[i] = (uint32_t)(ai - bi);
    }
    return (int)borrow;
}

static void bn_add(uint32_t *a, const uint32_t *b, int n)
{
    uint64_t carry = 0;
    int i;
    for (i = 0; i < n; i++) {
        uint64_t s = (uint64_t)a[i] + b[i] + carry;
        a[i] = (uint32_t)s; carry = s >> 32;
    }
}

static void bn_mul(uint32_t *t, const uint32_t *a, const uint32_t *b, int n)
{
    int i, j;
    memset(t, 0, (size_t)2*n*4);
    for (i = 0; i < n; i++) {
        uint64_t carry = 0;
        for (j = 0; j < n; j++) {
            uint64_t cur = (uint64_t)t[i+j] + (uint64_t)a[j]*b[i] + carry;
            t[i+j] = (uint32_t)cur; carry = cur >> 32;
        }
        for (j = i + n; carry && j < 2*n; j++) {
            uint64_t cur = (uint64_t)t[j] + carry;
            t[j] = (uint32_t)cur; carry = cur >> 32;
        }
    }
}

/* t (2n limbs) -> t mod m (n limbs); bit-by-bit long division with an
 * n+1-limb accumulator (no wrap: the accumulator is always < 2m). */
static void bn_reduce(uint32_t *t, const uint32_t *m, int n)
{
    uint32_t r[33];
    int i, k, bit;
    memset(r, 0, (size_t)(n + 1) * 4);
    for (i = 2*n - 1; i >= 0; i--) {
        for (bit = 31; bit >= 0; bit--) {
            uint32_t in = (t[i] >> bit) & 1u;
            uint32_t carry = in;
            for (k = 0; k <= n; k++) {
                uint32_t nxt = r[k] >> 31;
                r[k] = (r[k] << 1) | carry;
                carry = nxt;
            }
            if (r[n] != 0u || bn_cmp(r, m, n) >= 0) {
                uint64_t borrow = 0;
                for (k = 0; k < n; k++) {
                    uint64_t cur = (uint64_t)r[k] - m[k] - borrow;
                    borrow = (cur >> 63) & 1u;
                    r[k] = (uint32_t)cur;
                }
                r[n] -= (uint32_t)borrow;
            }
        }
    }
    memcpy(t, r, (size_t)n * 4);
    memset(t + n, 0, (size_t)n * 4);
}

static void bn_modmul(uint32_t *dst, const uint32_t *a, const uint32_t *b, const uint32_t *m, int n)
{
    uint32_t t[64];
    bn_mul(t, a, b, n);
    bn_reduce(t, m, n);
    memcpy(dst, t, (size_t)n*4);
}

static void bn_modexp(uint32_t *dst, const uint32_t *base, const uint32_t *exp, int explimbs,
                      const uint32_t *m, int n)
{
    uint32_t acc[32], b[32];
    int i;
    memset(acc, 0, sizeof acc);
    acc[0] = 1;
    memset(b, 0, sizeof b);
    memcpy(b, base, (size_t)n*4);
    bn_reduce(b, m, n);
    for (i = explimbs - 1; i >= 0; i--) {
        int bit;
        for (bit = 31; bit >= 0; bit--) {
            bn_modmul(acc, acc, acc, m, n);
            if ((exp[i] >> bit) & 1u) bn_modmul(acc, acc, b, m, n);
        }
    }
    memcpy(dst, acc, (size_t)n*4);
}

/* ================= NCD signer ================= */

/* coding648 (the signed bytes) -> sig132 (BL_ID prefix + RSA-1024 signature) */
static void ncd_sign_132(const unsigned char *coding648, unsigned char *sig132)
{
    unsigned char h[16], buf[128], m[128], s_be[128];
    uint32_t P[16], Q[16], DP[16], DQ[16], QINV[16];
    uint32_t mp[32], mq[32], sp[16], sq[16], t[16], s[32], prod[32];
    md5_ctx ctx;
    int i, w;
    uint64_t carry;

    md5_init(&ctx); md5_update(&ctx, coding648, 648); md5_final(&ctx, h);
    memcpy(buf, h, 16); memset(buf + 16, 0, 112);
    for (i = 0; i < 128; i++) m[i] = buf[127 - i];

    be_to_limbs(P, RSA_P, 64); be_to_limbs(Q, RSA_Q, 64);
    be_to_limbs(DP, RSA_DP, 64); be_to_limbs(DQ, RSA_DQ, 64); be_to_limbs(QINV, RSA_QINV, 64);

    be_to_limbs(s, m, 128);              /* message, 32 limbs */
    memcpy(mp, s, 128); bn_reduce(mp, P, 16);   /* mp = M mod p */
    memcpy(mq, s, 128); bn_reduce(mq, Q, 16);   /* mq = M mod q */

    bn_modexp(sp, mp, DP, 16, P, 16);
    bn_modexp(sq, mq, DQ, 16, Q, 16);

    memcpy(t, sp, 64);
    if (bn_sub(t, sq, 16)) bn_add(t, P, 16);    /* t = (sp - sq) mod p */
    bn_modmul(t, t, QINV, P, 16);               /* t = t * qInv mod p */

    bn_mul(prod, Q, t, 16);                     /* prod = q * t (32 limbs) */
    carry = 0;
    for (i = 0; i < 16; i++) { uint64_t v = (uint64_t)prod[i] + sq[i] + carry; prod[i] = (uint32_t)v; carry = v >> 32; }
    for (i = 16; carry && i < 32; i++) { uint64_t v = (uint64_t)prod[i] + carry; prod[i] = (uint32_t)v; carry = v >> 32; }
    memcpy(s, prod, 128);

    for (i = 0; i < 32; i++) {
        s_be[124-4*i] = (unsigned char)(s[i] >> 24);
        s_be[125-4*i] = (unsigned char)(s[i] >> 16);
        s_be[126-4*i] = (unsigned char)(s[i] >> 8);
        s_be[127-4*i] = (unsigned char)s[i];
    }

    sig132[0] = 0; sig132[1] = 0; sig132[2] = 0; sig132[3] = 0x20;
    for (w = 0; w < 32; w++) {
        int src = (31 - w) * 4;
        sig132[4 + 4*w + 0] = s_be[src + 0];
        sig132[4 + 4*w + 1] = s_be[src + 1];
        sig132[4 + 4*w + 2] = s_be[src + 2];
        sig132[4 + 4*w + 3] = s_be[src + 3];
    }
}

/* Modify the HMI (first 120 of the 648 signed bytes) per the edit-set, then sign. */
static void ncd_apply_and_sign(const unsigned char *ncd648, const struct catalog_entry *ce,
                               unsigned char *out648, unsigned char *sig132)
{
    memcpy(out648, ncd648, 648);
    edit_set_apply(ce, ncd648, out648);
    ncd_sign_132(out648, sig132);
}

/* Reconstruct the 648 signed bytes from the 6 coding blocks + the 8-byte header.
 * The two 120-byte blocks and the two 100-byte blocks are order-ambiguous in the
 * /dev/eeprom directory view; the 4 permutations are tried and the one whose
 * signature matches sig wins (which also proves the key is 000003FC). 0 = found. */
#define NCD_BLK_MAX 120
static int ncd_reconstruct(const unsigned char *hmi120,
                           unsigned char blk[5][NCD_BLK_MAX],
                           const unsigned char *hdr8,
                           const unsigned char *sig132,
                           unsigned char *out648)
{
    static const int perm[4][5] = {
        { 0, 1, 2, 3, 4 }, { 1, 0, 2, 3, 4 }, { 0, 1, 2, 4, 3 }, { 1, 0, 2, 4, 3 }
    };
    static const int blen[5] = { 120, 120, 80, 100, 100 };
    int p, i, o;
    unsigned char cand[648], s[132];
    for (p = 0; p < 4; p++) {
        o = 0;
        memcpy(cand + o, hmi120, 120); o += 120;
        for (i = 0; i < 5; i++) { memcpy(cand + o, blk[perm[p][i]], blen[perm[p][i]]); o += blen[perm[p][i]]; }
        memcpy(cand + o, hdr8, 8); o += 8;
        ncd_sign_132(cand, s);
        if (memcmp(s, sig132, 132) == 0) { memcpy(out648, cand, 648); return 0; }
    }
    return -1;
}

#endif
