/* SPDX-License-Identifier: GPL-3.0-only */
/* US-65: gen.c, the on-device composer. 65.1 every style x mood, keys, tempos, lengths and parts make a valid piece
 * of at most 32 KB; 65.2 a seed always makes the same piece (1,000 seeds, whatever the work area held before; that
 * it is text2midi's piece is tools/tests/test_gen.py), and the f64 steps match the host's doubles bit for bit;
 * 65.3 100 seeds make at least 90 different pieces over at least 3 progressions; 65.4 hostile options are refused
 * cleanly, nothing written past cap. Also: the slowest piece's time (US-65 asks under 200 ms on the host).
 * US-71: gen_part, a new take of one part (t71_*). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gen.c"
#if defined(__clang__)                       /* (the reference: Rust never fuses a multiply and an add) */
#pragma STDC FP_CONTRACT OFF
#elif defined(__GNUC__)
#pragma GCC optimize ("fp-contract=off")
#endif

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint8_t work[GEN_WORK], out[PIECE_MAX_BYTES + 64], again[PIECE_MAX_BYTES];

static gen_opts_t opts(uint32_t style, uint32_t mood, uint32_t key, uint32_t tempo, uint32_t bars, uint32_t parts, const uint8_t *roles)
{
    gen_opts_t o;
    uint32_t i;
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)style; o.mood = (uint8_t)mood; o.key = (uint8_t)key; o.tempo = (uint16_t)tempo; o.bars = (uint16_t)bars;
    o.parts = (uint8_t)parts;
    for (i = 0; i < parts && i < GEN_MAX_PARTS; i++) o.role[i] = roles[i];
    o.work = work;
    o.work_len = sizeof work;
    return o;
}
static const uint8_t BAND[8] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_ARP, ROLE_COUNTER, ROLE_PERC};
static const uint8_t ODD[8] = {ROLE_OTHER, ROLE_FX, ROLE_DRONE, ROLE_LEAD, ROLE_LEAD, ROLE_DRUMS, ROLE_PERC, ROLE_BASS};

static uint32_t fnv32(const uint8_t *b, uint32_t n) { uint32_t h = 2166136261u; while (n--) h = (h ^ *b++) * 16777619u; return h; }
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static uint64_t bits(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static double dbl(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }

static void t65_1_every_style(void)
{
    static const uint32_t KEYS[3] = {0, 5, 11}, TEMPOS[3] = {30, 120, 300}, BARS[4] = {1, 8, 32, 64}, PARTS[3] = {1, 4, 8};
    uint32_t s, m, k, n = 0, ok = 0;
    for (s = 0; s < gen_nstyles(); s++)
        for (m = 0; m < 2; m++)
            for (k = 0; k < 3 * 3 * 4 * 3; k++) {
                uint32_t key = KEYS[k % 3], tempo = TEMPOS[k / 3 % 3], bars = BARS[k / 9 % 4], parts = PARTS[k / 36 % 3];
                gen_opts_t o = opts(s, m, key, tempo, bars, parts, k & 1 ? ODD : BAND);
                int len = gen_song(&o, s * 7919u + k, out, PIECE_MAX_BYTES);
                n++;
                if (len == GEN_EEMPTY && (k & 1) && parts == 1) continue;   /* (an OTHER part alone: never empty, but tolerated) */
                CHECK(len > 0 && (uint32_t)len <= PIECE_MAX_BYTES, "style %u mood %u key %u tempo %u bars %u parts %u: %d", s, m, key, tempo, bars, parts, len);
                if (len > 0) {
                    CHECK(piece_check(out, (uint32_t)len) == PE_OK, "style %u case %u: piece_check", s, k);
                    ok++;
                }
            }
    printf("65.1: %u settings, %u valid pieces\n", n, ok);
}

static void t65_2_deterministic(void)
{
    uint32_t seed, same = 0;
    for (seed = 0; seed < 1000; seed++) {
        gen_opts_t o = opts(seed % 12, seed / 12 % 2, seed % 12, 60 + seed % 180, 4 + seed % 61, 1 + seed % 8, seed & 1 ? ODD : BAND);
        int a, b;
        uint32_t i;
        memset(work, 0, sizeof work);
        a = gen_song(&o, seed, out, PIECE_MAX_BYTES);
        if (a > 0) memcpy(again, out, (size_t)a);
        for (i = 0; i < sizeof work; i++) work[i] = (uint8_t)(i * 37u + seed);   /* whatever the work area held */
        memset(out, 0xA5, PIECE_MAX_BYTES);
        b = gen_song(&o, seed, out, PIECE_MAX_BYTES);
        CHECK(a == b && (a <= 0 || !memcmp(again, out, (size_t)a)), "seed %u: %d then %d", seed, a, b);
        same += a == b && a > 0;
    }
    printf("65.2: 1000 seeds, %u made twice the same\n", same);
}

static void t65_2_f64(void)                     /* the soft f64 against the host's doubles */
{
    uint32_t i, k, v, bad = 0, n = 0;
    uint64_t x = 88172645463325252ull;
    for (i = 0; i < 2000000; i++) {
        double a, b;
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        a = (double)(int32_t)(x & 0xFFFFF) / (double)(1 + (x >> 20 & 0xFFFF));
        b = (double)(int32_t)((x >> 36) & 0x3FFF) / 16.0 - 300.0;
        if (f_add(bits(a), bits(b)) != bits(a + b)) bad++;
        if (f_sub(bits(a), bits(b)) != bits(a - b)) bad++;
        if (a != 0 && b != 0 && f_mul(bits(a), bits(b)) != bits(a * b)) bad++;
        if (b != 0 && f_div(bits(a), bits(b)) != bits(a / b)) bad++;
        if (f_round(bits(a * 3)) != (int32_t)__builtin_round(a * 3)) bad++;
        n += 5;
    }
    for (k = 0; k < T2M_NSTYLE * 8; k++)        /* expression's velocity, every place in a phrase, every scale */
        for (v = 1; v < 128; v += 7)
            for (i = 0; i < 4 * G_BAR; i += 1 + (i % 13)) {
                double sc = dbl(T2M_FORM[k % (sizeof T2M_FORM / sizeof T2M_FORM[0])].scale), pl = (double)i / (double)(4 * G_BAR);
                double want = (double)v * sc + ((1.0 - __builtin_fabs(2.0 * pl - 1.0)) - 0.5) * 2.0 * 12.0;
                f64_t p = f_div(f_int((int32_t)i), f_int(4 * G_BAR)), y;
                y = f_sub(f_mul(F_TWO, p), F_ONE) & ~F_SIGN;
                y = f_add(f_mul(f_int((int32_t)v), T2M_FORM[k % (sizeof T2M_FORM / sizeof T2M_FORM[0])].scale),
                          f_mul(f_mul(f_sub(f_sub(F_ONE, y), F_HALF), F_TWO), F_TWELVE));
                if (y != bits(want) || f_round(y) != (int32_t)__builtin_round(want)) bad++;
                n++;
            }
    CHECK(!bad, "%u of %u f64 results differ from the host's", bad, n);
    printf("65.2: %u f64 results, %u differ\n", n, bad);
}

static void t65_3_variety(void)
{
    uint32_t h[100], i, j, distinct = 0, progs = 0, seen = 0;
    for (i = 0; i < 100; i++) {
        gen_opts_t o = opts(i % 12, i / 12 % 2, i % 12, 120, 16, 4, BAND);
        int n = gen_song(&o, 4821u + i * 7u, out, PIECE_MAX_BYTES);
        CHECK(n > 0, "seed %u: %d", i, n);
        h[i] = n > 0 ? fnv32(out, (uint32_t)n) : 0;
        if (!(seen >> sty()->prog[o.mood] & 1u)) { seen |= 1u << sty()->prog[o.mood]; progs++; }
    }
    for (i = 0; i < 100; i++) {
        for (j = 0; j < i && h[j] != h[i]; j++) {}
        distinct += j == i;
    }
    CHECK(distinct >= 90 && progs >= 3, "%u distinct pieces, %u progressions", distinct, progs);
    {                                           /* and one style, one mood: the seed alone makes them differ */
        uint32_t d1 = 0;
        for (i = 0; i < 100; i++) {
            gen_opts_t o = opts(3, 1, 9, 130, 16, 5, BAND);
            int n = gen_song(&o, i, out, PIECE_MAX_BYTES);
            h[i] = n > 0 ? fnv32(out, (uint32_t)n) : 0;
        }
        for (i = 0; i < 100; i++) { for (j = 0; j < i && h[j] != h[i]; j++) {} d1 += j == i; }
        CHECK(d1 >= 90, "TECHNO MIN, 100 seeds: %u distinct", d1);
        printf("65.3: %u distinct of 100 over %u progressions; one style: %u distinct\n", distinct, progs, d1);
    }
}

static void t65_4_hostile(void)
{
    gen_opts_t o;
    uint32_t i;
    int n;
    static const struct { const char *what; uint32_t style, mood, key, tempo, bars, parts; uint8_t role0; } BAD[] = {
        {"0 parts", 0, 0, 0, 120, 16, 0, ROLE_LEAD}, {"9 parts", 0, 0, 0, 120, 16, 9, ROLE_LEAD},
        {"999 bars", 0, 0, 0, 120, 999, 4, ROLE_LEAD}, {"0 bars", 0, 0, 0, 120, 0, 4, ROLE_LEAD},
        {"style 255", 255, 0, 0, 120, 16, 4, ROLE_LEAD}, {"style past the last", T2M_NSTYLE, 0, 0, 120, 16, 4, ROLE_LEAD},
        {"mood 2", 0, 2, 0, 120, 16, 4, ROLE_LEAD}, {"key 12", 0, 0, 12, 120, 16, 4, ROLE_LEAD},
        {"tempo 0", 0, 0, 0, 0, 16, 4, ROLE_LEAD}, {"tempo 999", 0, 0, 0, 999, 16, 4, ROLE_LEAD},
        {"role 11", 0, 0, 0, 120, 16, 4, ROLE_COUNT}, {"role 255", 0, 0, 0, 120, 16, 4, 255}};
    for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
        o = opts(BAD[i].style, BAD[i].mood, BAD[i].key, BAD[i].tempo, BAD[i].bars, BAD[i].parts, BAND);
        o.role[0] = BAD[i].role0;
        memset(out, 0x5A, sizeof out);
        n = gen_song(&o, 1, out, PIECE_MAX_BYTES);
        CHECK(n == GEN_EARG, "%s: %d", BAD[i].what, n);
        for (n = 0; n < (int)sizeof out && out[n] == 0x5A; n++) {}
        CHECK(n == (int)sizeof out, "%s: wrote byte %d", BAD[i].what, n);
    }
    o = opts(0, 0, 0, 120, 16, 4, BAND);
    CHECK(gen_song(0, 1, out, PIECE_MAX_BYTES) == GEN_EARG, "no options");
    CHECK(gen_song(&o, 1, 0, PIECE_MAX_BYTES) == GEN_EARG, "no buffer");
    memset(out, 0x5A, sizeof out);
    CHECK(gen_song(&o, 1, out, 1000) == GEN_ESPACE, "cap 1000");
    CHECK(gen_song(&o, 1, out, GEN_MIN_CAP - 1) == GEN_ESPACE, "cap 32767");
    for (n = 0; n < (int)sizeof out && out[n] == 0x5A; n++) {}
    CHECK(n == (int)sizeof out, "a cap too small: wrote byte %d", n);
    o.work = 0;
    CHECK(gen_song(&o, 1, out, PIECE_MAX_BYTES) == GEN_ESPACE, "no work area");
    o.work = work; o.work_len = GEN_WORK - 1;
    CHECK(gen_song(&o, 1, out, PIECE_MAX_BYTES) == GEN_ESPACE, "work area too small");
    o = opts(0, 0, 0, 120, 64, 8, BAND);       /* a big cap: still at most 32 KB, nothing past it */
    memset(out, 0x5A, sizeof out);
    n = gen_song(&o, 7, out, sizeof out - 1);
    CHECK(n > 0 && (uint32_t)n <= PIECE_MAX_BYTES && out[sizeof out - 1] == 0x5A, "cap 32 KB + 63: %d", n);
    o = opts(5, 1, 0, 90, 16, 1, (const uint8_t[]){ROLE_FX});   /* an FX part with no riser: nothing to play */
    CHECK(gen_song(&o, 1, out, PIECE_MAX_BYTES) == GEN_EEMPTY, "an empty piece");
    printf("65.4: hostile options refused\n");
}

static void t65_time(void)
{
    uint32_t s, m, i;
    double worst = 0;
    int n;
    for (s = 0; s < gen_nstyles(); s++)
        for (m = 0; m < 2; m++)
            for (i = 0; i < 2; i++) {
                gen_opts_t o = opts(s, m, 4, gen_style_tempo(s), 64, 8, i ? ODD : BAND);
                double t0 = now_ms(), t;
                n = gen_song(&o, 99u + s, out, PIECE_MAX_BYTES);
                t = now_ms() - t0;
                CHECK(n > 0, "style %u: %d", s, n);
                if (t > worst) worst = t;
            }
    CHECK(worst < 200.0, "slowest piece %.1f ms", worst);
    printf("time: slowest 64-bar 8-part piece %.2f ms (this build)\n", worst);
}

/* US-70: gen_vary's fields: out of range refused; legato / staccato / another progression change the piece; the
 * densest brief at full length, every articulation and progression, still at most 32 KB and valid */
static void t70_vary(void)
{
    gen_opts_t o = opts(3, 1, 9, 130, 16, 4, BAND), v;
    uint32_t k, a, h0;
    int n;
    n = gen_song(&o, 77, out, PIECE_MAX_BYTES);
    CHECK(n > 0, "plain: %d", n);
    h0 = fnv32(out, (uint32_t)n);
    v = o; v.art[3] = GEN_NART;
    CHECK(gen_song(&v, 77, out, PIECE_MAX_BYTES) == GEN_EARG, "an articulation out of range");
    v = o; v.prog = (uint8_t)(gen_nprogs() + 1u);
    CHECK(gen_song(&v, 77, out, PIECE_MAX_BYTES) == GEN_EARG, "a progression out of range");
    for (a = GEN_ART_LEGATO; a < GEN_NART; a++) {
        v = o; v.art[3] = (uint8_t)a;
        n = gen_song(&v, 77, out, PIECE_MAX_BYTES);
        CHECK(n > 0 && fnv32(out, (uint32_t)n) != h0, "articulation %u changes the lead", a);
    }
    for (k = 1; k <= gen_nprogs(); k++) {
        v = o; v.prog = (uint8_t)k;
        n = gen_song(&v, 77, out, PIECE_MAX_BYTES);
        CHECK(n > 0 && piece_check(out, (uint32_t)n) == PE_OK, "progression %u: %d", k, n);
    }
    for (k = 0; k < 40; k++) {                  /* the densest: FUNK, 8 parts, 64 bars, drawn fields */
        static const uint8_t DENSE[8] = {ROLE_DRUMS, ROLE_PERC, ROLE_ARP, ROLE_ARP, ROLE_CHORDS, ROLE_BASS, ROLE_LEAD, ROLE_COUNTER};
        uint32_t bars = 0;
        v = opts(7, k % 2u, k % 12u, 240, 64, 8, DENSE);
        gen_vary(&v, k * 2654435761u);
        n = gen_song_bars(&v, k, out, PIECE_MAX_BYTES, &bars);
        CHECK(n > 0 && (uint32_t)n <= PIECE_MAX_BYTES && piece_check(out, (uint32_t)n) == PE_OK && bars >= 6u && bars <= 64u,
              "dense %u: %d, %u bars", k, n, bars);
    }
    v = o;
    gen_vary(&v, 12345);
    o = v;
    gen_vary(&v, 12345);
    CHECK(!memcmp(&o, &v, sizeof o), "gen_vary: the same seed, the same fields");
}

/* 71.1: every style, every channel of the song: gen_part makes a valid one-channel piece of that channel's role and
 * src; the same take, the same bytes; take after take, new notes (at least 90% of the parts: a take differs from
 * the song's and from the take before); the whole song is still byte for byte what it was (gen_part leaves no state) */
static uint8_t part[PIECE_MAX_BYTES + 64], part2[PIECE_MAX_BYTES];
static void t71_1_part(void)
{
    uint32_t s, k, ch, t, bars = 0, total = 0, fresh = 0, pairs = 0, moved = 0;
    for (s = 0; s < gen_nstyles(); s++)
        for (k = 0; k < 4; k++) {
            gen_opts_t o = opts(s, k & 1u, (s * 5u + k) % 12u, 90 + 10 * k, 8 + 8 * k, 4 + k, BAND);
            uint32_t seed = s * 7919u + k * 31u + 1u, h;
            piece_view_t v;
            int n;
            gen_vary(&o, seed);
            n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
            CHECK(n > 0, "71.1 style %u case %u: %d", s, k, n);
            if (n <= 0) continue;
            h = fnv32(out, (uint32_t)n);
            piece_view(out, &v);
            for (ch = 0; ch < v.nch; ch++) {
                const uint8_t *c = out + PIECE_HDR + ch * PIECE_CHREC;
                uint32_t prev = 0, same = 1;
                for (t = 1; t <= 4; t++) {
                    piece_view_t pv;
                    uint32_t ph;
                    int m = gen_part(&o, seed, bars, c, t, part, sizeof part - 64), m2;
                    if (m == GEN_EEMPTY) continue;
                    CHECK(m > 0 && piece_check(part, (uint32_t)m) == PE_OK, "71.1 style %u case %u ch %u take %u: %d", s, k, ch, t, m);
                    if (m <= 0) continue;
                    piece_view(part, &pv);
                    CHECK(pv.nch == 1 && pv.ch[0].role == v.ch[ch].role && pv.ch[0].src == v.ch[ch].src, "71.1 style %u ch %u: role %u/%u src %u/%u",
                          s, ch, pv.ch[0].role, v.ch[ch].role, pv.ch[0].src, v.ch[ch].src);
                    if (pv.ch[0].nev != v.ch[ch].nev || memcmp(pv.ch[0].ev, v.ch[ch].ev, pv.ch[0].nev * PIECE_EV)) same = 0;
                    ph = fnv32(pv.ch[0].ev, pv.ch[0].nev * PIECE_EV);
                    if (t > 1) { pairs++; moved += ph != prev; }
                    prev = ph;
                    m2 = gen_part(&o, seed, bars, c, t, part2, sizeof part2);
                    CHECK(m2 == m && !memcmp(part, part2, (size_t)m), "71.1 style %u ch %u take %u: not the same twice", s, ch, t);
                }
                total++;
                fresh += !same;
            }
            n = gen_song_bars(&o, seed, again, PIECE_MAX_BYTES, 0);
            CHECK(n > 0 && fnv32(again, (uint32_t)n) == h, "71.1 style %u case %u: the song changed after gen_part", s, k);
        }
    CHECK(fresh * 10u >= total * 9u, "71.1: %u of %u parts got new notes", fresh, total);
    CHECK(moved * 10u >= pairs * 9u, "71.1: %u of %u takes differ from the one before", moved, pairs);
    printf("t71_1: %u parts, %u new, %u of %u takes new\n", total, fresh, moved, pairs);
}

/* 71.7 hostile: no such part (GEN_ENOPART), take 0, bad options, too little memory, out-of-range bars refused; the
 * densest part (FUNK, 64 bars, 8 parts, 240 BPM drums) made or refused (GEN_EFULL), nothing written past cap */
static void t71_7_hostile(void)
{
    static const uint8_t ODDC[16] = {ROLE_FX, 0, 100, 64, 3};
    gen_opts_t o = opts(7, 0, 4, 240, 64, 8, BAND);
    uint32_t bars = 0, k, guard = 1;
    int n = gen_song_bars(&o, 99, out, PIECE_MAX_BYTES, &bars), m;
    piece_view_t v;
    CHECK(n > 0, "71.7 dense song: %d", n);
    if (n <= 0) return;
    piece_view(out, &v);
    CHECK(gen_part(&o, 99, bars, ODDC, 1, part, sizeof part - 64) == GEN_ENOPART, "71.7: an FX channel no part wrote");
    CHECK(gen_part(&o, 99, bars, out + PIECE_HDR, 0, part, sizeof part - 64) == GEN_EARG, "71.7: take 0");
    CHECK(gen_part(&o, 99, 0, out + PIECE_HDR, 1, part, sizeof part - 64) == GEN_EARG, "71.7: 0 bars");
    CHECK(gen_part(&o, 99, 65, out + PIECE_HDR, 1, part, sizeof part - 64) == GEN_EARG, "71.7: 65 bars");
    CHECK(gen_part(&o, 99, bars, out + PIECE_HDR, 1, part, GEN_PART_MIN - 1) == GEN_ESPACE, "71.7: too little memory");
    CHECK(gen_part(0, 99, bars, out + PIECE_HDR, 1, part, sizeof part - 64) == GEN_EARG, "71.7: no options");
    o.style = 200;
    CHECK(gen_part(&o, 99, bars, out + PIECE_HDR, 1, part, sizeof part - 64) == GEN_EARG, "71.7: a bad style");
    o.style = 7;
    for (k = 0; k < v.nch; k++) {
        uint32_t cap = GEN_PART_MIN + k * 2048u, i;
        memset(part, 0xA5, sizeof part);
        m = gen_part(&o, 99, bars, out + PIECE_HDR + k * PIECE_CHREC, 1, part, cap);
        CHECK(m == GEN_EFULL || m == GEN_EEMPTY || m == GEN_ESPACE || (m > 0 && piece_check(part, (uint32_t)m) == PE_OK), "71.7 ch %u: %d", k, m);
        for (i = cap; i < sizeof part; i++) guard &= part[i] == 0xA5;
    }
    CHECK(guard, "71.7: written past cap");
}

int main(void)
{
    setvbuf(stdout, 0, _IONBF, 0);
    t65_1_every_style();
    t65_2_deterministic();
    t65_2_f64();
    t65_3_variety();
    t65_4_hostile();
    t65_time();
    t70_vary();
    t71_1_part();
    t71_7_hostile();
    {
        gen_opts_t o = opts(0, 0, 0, 116, 16, 4, BAND);
        int n = gen_song(&o, 4821, out, PIECE_MAX_BYTES);
        CHECK(n > 0 && !memcmp(out + 16, "POP 4821", 9), "the default name: %.24s", out + 16);
    }
    if (fails) { printf("gen_test: %d failures\n", fails); return 1; }
    printf("gen_test: ok\n");
    return 0;
}
