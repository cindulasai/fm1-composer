/* SPDX-License-Identifier: GPL-3.0-only */
/* prefs_test: each piece's saved choices: found by id, updated in place, 200 kept, the oldest saved replaced */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "piece.h"
static uint8_t blob1[4096];                     /* (US-89) blob 1 as the flash holds it: its length, then the bytes */
static uint32_t blob1_n;
static int blob_load(uint32_t i, void *p, uint32_t n)
{
    if (i != 1u || n != blob1_n) return -1;
    memcpy(p, blob1, n);
    return 0;
}
#include "prefs.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void put(uint32_t id, uint32_t tempo)
{
    uint8_t s[PIECE_MAX_CH];
    uint32_t ch;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) s[ch] = (uint8_t)(id + ch);
    pref_put(id, tempo, s, id & 0xFFu);
}

static int has(uint32_t id, uint32_t tempo)
{
    const pref_t *p = pref_find(id);
    uint32_t ch;
    if (!p || p->tempo_x10 != tempo || p->mute != (id & 0xFFu)) return 0;
    for (ch = 0; ch < PIECE_MAX_CH; ch++)
        if (p->sound[ch] != (uint8_t)(id + ch)) return 0;
    return 1;
}

static uint32_t used(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < NPREF; i++) n += prefs.p[i].used;
    return n;
}

static void fxput(uint32_t id, uint8_t base)
{
    uint8_t v[PIECE_MAX_CH][PREF_FXN];
    uint32_t ch;
    memset(v, base, sizeof v);
    for (ch = 0; ch < PIECE_MAX_CH; ch++) v[ch][6] = v[ch][7] = 0;   /* (BASS, TREBLE 0 dB) */
    fxpref_put(id, (const uint8_t (*)[PREF_FXN])v);
}

/* 89.7 BASS / TREBLE packed into the six bytes' spare bits and one more byte: every value -12..+12 comes back, the
 * six as put; an FXP1 blob (v4..v38) read once: its 74 newest kept, each value as before (past its range: its
 * maximum), BASS / TREBLE 0 dB */
static void test_89_7_packed_eq_and_fxp1_made_over(void)
{
    uint8_t v[PIECE_MAX_CH][PREF_FXN], u[PREF_FXN];
    uint32_t ch, k, i, ok = 1;
    int32_t b, t;
    fxprefs_reset();
    for (b = -12; b <= 12; b++)
        for (t = -12; t <= 12; t += 3) {
            for (ch = 0; ch < PIECE_MAX_CH; ch++) {
                v[ch][0] = 127; v[ch][1] = (uint8_t)(ch * 9u); v[ch][2] = 64; v[ch][3] = (uint8_t)(127u - ch); v[ch][4] = 10; v[ch][5] = 127;
                v[ch][6] = (uint8_t)(int8_t)(ch & 1u ? -b : b); v[ch][7] = (uint8_t)(int8_t)(ch & 2u ? -t : t);
            }
            fxpref_put(7, (const uint8_t (*)[PREF_FXN])v);
            for (ch = 0; ch < PIECE_MAX_CH; ch++) {
                fxpref_get(fxpref_find(7), ch, u);
                for (k = 0; k < PREF_FXN; k++) ok &= u[k] == v[ch][k];
            }
        }
    CHECK(ok, "every BASS / TREBLE and the six come back");
    CHECK(sizeof(fxpref_t) == 55u && sizeof fxprefs <= 4084u && NFXP >= 73u, "74 of 55 B in a blob");
    memset(blob1, 0, sizeof blob1);             /* an FXP1 blob: 75 entries of 54 B, all used, stamps 1..75 */
    blob1_n = 8u + 75u * 54u;
    memcpy(blob1, "FXP1", 4);
    for (i = 0; i < 75u; i++) {
        uint8_t *e = blob1 + 8u + i * 54u;
        uint16_t st = (uint16_t)(i + 1u);
        uint32_t id = 1000u + i;
        memcpy(e, &id, 4); memcpy(e + 4, &st, 2);
        for (k = 0; k < 48u; k++) e[6u + k] = (uint8_t)(i == 40u ? 200u : (i + k) % 120u);
    }
    fxprefs_load();
    CHECK(fxprefs.magic == FXP_MAGIC && !fxpref_find(1000) && fxpref_find(1001) && fxpref_find(1074), "the oldest dropped");
    ok = 1;
    for (i = 1; i < 75u; i++) {
        const fxpref_t *p = fxpref_find(1000u + i);
        if (!p) { ok = 0; continue; }
        for (ch = 0; ch < PIECE_MAX_CH; ch++) {
            fxpref_get(p, ch, u);
            for (k = 0; k < 6u; k++) {
                uint32_t want = i == 40u ? (k == 4u ? 15u : 127u) : (i + ch * 6u + k) % 120u;
                if (k == 4u && want > 15u) want = 15u;   /* (RESO: 0..10 read; past it its maximum after fx_clamp) */
                ok &= u[k] == want;
            }
            ok &= !u[6] && !u[7];
        }
    }
    CHECK(ok, "FXP1's values kept, BASS / TREBLE 0 dB");
    blob1_n = 1;                                /* (nothing readable) */
    fxprefs_load();
    CHECK(fxprefs.magic == FXP_MAGIC && !fxpref_find(1001), "no blob: empty");
}

static void test_18_6_effects_kept_by_id(void)
{
    uint32_t i;
    const fxpref_t *p;
    fxprefs_reset();
    CHECK(fxprefs.magic == FXP_MAGIC && !fxpref_find(1), "empty");
    for (i = 1; i <= NFXP; i++) fxput(i, (uint8_t)i);
    for (i = 1; i <= NFXP; i++) CHECK((p = fxpref_find(i)) && p->v[7][5] == (uint8_t)i, "kept %u", i);
    fxput(3, 99);                                   /* again: in place */
    CHECK(fxpref_find(3)->v[0][0] == 99, "updated in place");
    fxput(500, 7);                                  /* full: the one saved longest ago (1) gives way */
    CHECK(!fxpref_find(1) && fxpref_find(500) && fxpref_find(2) && fxpref_find(3), "oldest replaced");
    fxput(501, 7);
    CHECK(!fxpref_find(2) && fxpref_find(3), "then the next oldest (3 was saved again)");
    CHECK(sizeof fxprefs <= 4084u && NFXP >= 73u, "a blob holds more than the library's pieces");
}

static void test_18_6_stamps_renumbered_before_they_wrap(void)
{
    uint32_t i;
    fxprefs_reset();
    for (i = 1; i <= 3u; i++) fxput(i, 1);
    fxprefs.stamp = 0xFFFEu;                        /* (as after 65534 saves) */
    fxprefs.p[0].stamp = 0xFFF0u, fxprefs.p[1].stamp = 0xFFF5u, fxprefs.p[2].stamp = 0xFFFEu;
    fxput(4, 1);
    CHECK(fxprefs.p[0].stamp == 1u && fxprefs.p[1].stamp == 6u && fxprefs.p[2].stamp == 15u, "renumbered: %u %u %u",
          fxprefs.p[0].stamp, fxprefs.p[1].stamp, fxprefs.p[2].stamp);
    CHECK(fxpref_find(4)->stamp == 16u && fxprefs.stamp == 16u, "the new one newest: %u", fxpref_find(4)->stamp);
    for (i = 5; i < 5u + NFXP - 4u; i++) fxput(i, 1);
    fxput(900, 1);
    CHECK(!fxpref_find(1) && fxpref_find(2), "order kept: the oldest still goes first");
}

int main(void)
{
    test_18_6_effects_kept_by_id();
    test_18_6_stamps_renumbered_before_they_wrap();
    test_89_7_packed_eq_and_fxp1_made_over();
    uint32_t i;
    prefs_reset();
    CHECK(prefs.magic == PREF_MAGIC && !pref_find(0) && !pref_find(7), "empty");
    put(0, 1200); put(0xFFFFFFFFu, 900); put(7, 1000);
    CHECK(has(0, 1200) && has(0xFFFFFFFFu, 900) && has(7, 1000) && used() == 3, "three, by id (0 and ~0 too)");
    put(7, 1500);
    CHECK(has(7, 1500) && used() == 3, "saved again: updated in place");
    for (i = 100; used() < NPREF; i++) put(i, 1200);
    CHECK(has(0, 1200) && has(i - 1u, 1200), "200 kept");
    put(0, 1300);                                       /* 0 is now saved most recently; ~0 longest ago */
    put(5000, 600);
    CHECK(has(5000, 600) && !pref_find(0xFFFFFFFFu) && has(0, 1300) && has(7, 1500) && used() == NPREF,
          "the 201st replaces the one saved longest ago");
    put(5001, 600);
    CHECK(has(5001, 600) && !pref_find(7) && has(0, 1300), "then the next oldest");
    printf(fails ? "prefs_test: %d FAILED\n" : "prefs_test: ok\n", fails);
    return fails != 0;
}
