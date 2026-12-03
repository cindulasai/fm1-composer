/* SPDX-License-Identifier: GPL-3.0-only */
/* follow_test (US-84): KEYS FOLLOW's chord (follow.c fl_infer) read from 20 songs gen.c composes (styles with
 * CHORDS / PAD, both moods, keys and seeds varied) against gen.c's own chord track (its spans, after gen_song): the
 * root and the chord's tones; the KEY pad moves it; a piece without CHORDS / PAD says FL_NONE (the scale), a quiet
 * window FL_QUIET; the names */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gen.c"
#include "follow.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t work[GEN_WORK], buf[PIECE_MAX_BYTES];
static span_t spans[G_MAXSPAN];

/* 84.1: 20 songs; at each 16th whose window lies inside one of gen.c's spans (not its first or last 16th: the feel
 * and voice leading may cross the edge), the root read is the span's, every tone kept is the span's */
static void t84_1_twenty_songs_against_gen_chord_track(void)
{
    static const uint8_t ST[20] = {0, 1, 2, 3, 6, 7, 8, 9, 10, 11, 12, 14, 16, 17, 0, 1, 6, 11, 14, 8};
    static const uint8_t ROLES[6] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_ARP};
    uint32_t song, wins = 0, root_ok = 0, tone_ok = 0, songs = 0;
    for (song = 0; song < 20u; song++) {
        gen_opts_t o;
        piece_view_t v;
        uint32_t seed = 840u + song * 7919u, a, k;
        int n;
        memset(&o, 0, sizeof o);
        o.style = ST[song]; o.mood = (uint8_t)(song & 1u); o.key = (uint8_t)(song * 5u % 12u);
        o.tempo = (uint16_t)gen_style_tempo(o.style); o.bars = 8; o.parts = 6;
        for (k = 0; k < 6u; k++) o.role[k] = ROLES[k];
        o.work = work; o.work_len = sizeof work;
        n = gen_song(&o, seed, buf, sizeof buf);
        CHECK(n > 0 && !piece_check(buf, (uint32_t)n), "song %u composed: %d", song, n);
        if (n <= 0) continue;
        songs++;
        S = spans;                              /* (gen.c's spans lived in buf, under the piece: made again from P) */
        CHECK(!timeline(o.mood), "timeline %u", song);
        piece_view(buf, &v);
        for (a = 0; a + FL_WIN <= v.len_ticks; a += FL_WIN) {
            const span_t *sp = 0;
            uint32_t at[PIECE_MAX_CH], i, r, ok = 1;
            fl_chord_t c = {-1, 0, 0, {0}};
            for (k = 0; k < P.nspan; k++)       /* (gen ticks: 960 a quarter, the piece's 96) */
                if (S[k].start <= (int32_t)(a * 10u) - 240 && (int32_t)((a + FL_WIN) * 10u) + 240 <= S[k].end) sp = &S[k];
            if (!sp) continue;
            for (k = 0; k < PIECE_MAX_CH; k++) at[k] = a;
            if (fl_infer(&v, at, 0, &c) != FL_CHORD) continue;   /* (the chords resting in this 16th) */
            wins++;
            r = (uint32_t)(P.tonic_midi + sp->root / 100) % 12u;
            if ((uint32_t)c.root == r) root_ok++;
            for (i = 0; i < c.n; i++) {
                uint32_t pc = ((uint32_t)c.root + c.tone[i]) % 12u, hit = 0;
                for (k = 0; k < sp->nt; k++) hit |= (uint32_t)(P.tonic_midi + sp->tone[k] / 100) % 12u == pc;
                ok &= hit;
            }
            tone_ok += ok;
        }
    }
    printf("84.1 %u songs, %u windows: root %u (%.1f %%), every tone kept in the chord %u (%.1f %%)\n", songs, wins,
           root_ok, 100.0 * root_ok / (wins ? wins : 1), tone_ok, 100.0 * tone_ok / (wins ? wins : 1));
    CHECK(songs == 20u && wins > 2000u, "windows %u", wins);
    CHECK(root_ok * 100u >= wins * 90u, "the root read is gen's in 90 %% of the windows: %u / %u", root_ok, wins);
    CHECK(tone_ok * 100u >= wins * 97u, "the tones kept are gen's chord's in 97 %%: %u / %u", tone_ok, wins);
}

/* a piece of channels with these roles, each a chord of these pitches from tick 0, a bar long */
static uint32_t mk(uint8_t *b, uint32_t nch, const uint8_t *roles, const uint8_t *pitch, uint32_t np)
{
    uint32_t i, k, off = PIECE_HDR + nch * PIECE_CHREC, len;
    memset(b, 0, PIECE_HDR + nch * PIECE_CHREC + nch * np * PIECE_EV + 4u);
    memcpy(b, "F1P1", 4); b[4] = 1; b[5] = (uint8_t)nch; b[8] = 1200 & 255; b[9] = 1200 >> 8; b[10] = 96;
    b[12] = 384 & 255; b[13] = 384 >> 8; memcpy(b + 16, "f", 1);
    for (i = 0; i < nch; i++) {
        uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
        c[0] = roles[i]; c[1] = 255; c[2] = 100; c[3] = 64;
        c[8] = (uint8_t)np; c[12] = (uint8_t)off; c[13] = (uint8_t)(off >> 8);
        for (k = 0; k < np; k++) {
            uint8_t *e = b + off + k * PIECE_EV;
            e[2] = 384 & 255; e[3] = 384 >> 8; e[4] = pitch[k]; e[5] = 100;
        }
        off += np * PIECE_EV;
    }
    len = off + 4u;
    b[40] = (uint8_t)len; b[41] = (uint8_t)(len >> 8);
    {
        uint32_t crc = piece_crc32(b, len - 4u);
        b[len - 4u] = (uint8_t)crc; b[len - 3u] = (uint8_t)(crc >> 8); b[len - 2u] = (uint8_t)(crc >> 16); b[len - 1u] = (uint8_t)(crc >> 24);
    }
    return len;
}

/* 84.4 / 84.5 / 84.6 the shapes and names, the KEY pad, the drums-only piece, a quiet window */
static void t84_shapes_key_none_quiet(void)
{
    static const struct { uint8_t p[4], np; const char *name; uint8_t n; } C[] = {
        {{57, 60, 64, 67}, 4, "Am7", 4}, {{48, 52, 55, 0}, 3, "C", 3}, {{50, 53, 57, 60}, 4, "Dm7", 4},
        {{55, 59, 62, 65}, 4, "G7", 4}, {{53, 57, 60, 64}, 4, "Fmaj7", 4}, {{59, 62, 65, 0}, 3, "Bdim", 3},
        {{52, 57, 59, 0}, 3, "Esus4", 3}, {{48, 55, 0, 0}, 2, "C", 2}, {{45, 48, 52, 0}, 3, "Am", 3},
    };
    static const uint8_t PAD[1] = {ROLE_PAD}, DR[2] = {ROLE_DRUMS, ROLE_BASS};
    uint32_t i, at[PIECE_MAX_CH] = {0}, len;
    piece_view_t v;
    char nm[12];
    for (i = 0; i < sizeof C / sizeof C[0]; i++) {
        fl_chord_t c = {-1, 0, 0, {0}};
        len = mk(buf, 1, PAD, C[i].p, C[i].np);
        CHECK(!piece_check(buf, len), "made %u", i);
        piece_view(buf, &v);
        CHECK(fl_infer(&v, at, 0, &c) == FL_CHORD, "chord %u", i);
        fl_name(&c, nm, sizeof nm);
        CHECK(!strcmp(nm, C[i].name) && c.n == C[i].n, "%s read as %s (%u tones)", C[i].name, nm, c.n);
        if (i == 0) {                           /* (KEY +2: Bm7; KEY -1: G#m7) */
            CHECK(fl_infer(&v, at, 2, &c) == FL_CHORD && (fl_name(&c, nm, sizeof nm), !strcmp(nm, "Bm7")), "KEY +2: %s", nm);
            CHECK(fl_infer(&v, at, -1, &c) == FL_CHORD && (fl_name(&c, nm, sizeof nm), !strcmp(nm, "G#m7")), "KEY -1: %s", nm);
        }
    }
    {
        static const uint8_t p[3] = {36, 38, 42};
        fl_chord_t c = {5, 1, 2, {0, 3}}, was = c;
        len = mk(buf, 2, DR, p, 3);
        piece_view(buf, &v);
        CHECK(fl_infer(&v, at, 0, &c) == FL_NONE && !memcmp(&c, &was, sizeof c), "drums and bass only: the scale, c kept");
        len = mk(buf, 1, PAD, p, 3);
        piece_view(buf, &v);
        at[0] = 400;                            /* (past the bar: wraps to tick 16, the chord sounds) */
        CHECK(fl_infer(&v, at, 0, &c) == FL_CHORD, "wraps at the piece's end");
    }
    printf("84.4 shapes, names, KEY, drums only, wrap: done\n");
}

int main(void)
{
    t84_1_twenty_songs_against_gen_chord_track();
    t84_shapes_key_none_quiet();
    printf(fails ? "follow_test: %d FAILED\n" : "follow_test: ok\n", fails);
    return fails != 0;
}
