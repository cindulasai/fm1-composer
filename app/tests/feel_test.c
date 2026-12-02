/* SPDX-License-Identifier: GPL-3.0-only */
/* US-74 (decision 101): feel.c, a song composed on the FM-1 gets its style's sounds and a human feel after gen.c.
 * 74.1 gen.c's piece is v26's (a CRC over 12 styles x 10 seeds) and feel changes only sounds, onsets, lengths (the
 * end kept) and velocities; 74.2 no two pitched parts on one sound, LEAD and CHORDS in different categories; 74.3
 * kits only on kit parts, never a pitched part on a kit; 74.4 the palettes name the sounds they say; 74.5 the feel's
 * bounds on real songs; 74.6 the same on hostile pieces; 74.7 the same seed the same piece, seeds vary it.
 * US-75 75.8: SWEET pack 2 offered where it fits (GRAIN pads in PAD slots, VIBES and FLUTE in melodic ones), picked. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FEEL_NAMES
#include "synth.c"
#include "gen.c"
#include "feel.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define GEN_V26_CRC 0x03429607u                 /* gen_song's 120 pieces (t74_1), as v26's gen.c made them */

static uint8_t work[GEN_WORK], out[PIECE_MAX_BYTES], felt[PIECE_MAX_BYTES];
static const uint8_t SETS[4][8] = {               /* NEW SONG's first four; all eight; two of a role; pitched only */
    {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD}, {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC},
    {ROLE_LEAD, ROLE_LEAD, ROLE_CHORDS, ROLE_CHORDS, ROLE_BASS, ROLE_DRUMS, ROLE_PERC, ROLE_DRONE}, {ROLE_LEAD, ROLE_CHORDS, ROLE_PAD, ROLE_ARP}};
static const uint8_t NSET[4] = {4, 8, 8, 4};

static int mksong(uint32_t style, uint32_t seed, uint32_t set, uint8_t *buf)   /* gen_song as ns_generate calls it */
{
    gen_opts_t o;
    uint32_t i;
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)style; o.mood = (uint8_t)gen_style_mood(style); o.key = (uint8_t)(seed % 12u);
    o.tempo = (uint16_t)gen_style_tempo(style); o.bars = 8; o.parts = NSET[set];
    for (i = 0; i < o.parts; i++) o.role[i] = SETS[set][i];
    o.work = work; o.work_len = sizeof work;
    gen_vary(&o, seed);
    return gen_song(&o, seed, buf, PIECE_MAX_BYTES);
}
static uint32_t is_kit(uint32_t s) { return s < sound_count && sounds[s].e->oneshot; }
static uint32_t kit_role(uint32_t r) { return r == ROLE_DRUMS || r == ROLE_PERC; }

/* the feel's bounds: b before, a after (same piece), len the loop end. Returns how many notes moved */
static uint32_t groove_ok(const uint8_t *b, const uint8_t *a, uint32_t len, const char *what)
{
    uint32_t nch = b[5], i, j, moved = 0, m = pc_u16(b + 8) * 768u / 600000u;
    if (m < 1u) m = 1u;
    CHECK(piece_check(a, pc_u32(a + 40)) == PE_OK, "%s: piece_check %d", what, piece_check(a, pc_u32(a + 40)));
    CHECK(!memcmp(a, b, PIECE_HDR), "%s: header changed", what);
    for (i = 0; i < nch; i++) {
        const uint8_t *cb = b + PIECE_HDR + i * PIECE_CHREC, *ca = a + PIECE_HDR + i * PIECE_CHREC;
        const uint8_t *eb = b + pc_u32(cb + 12), *ea = a + pc_u32(ca + 12);
        uint32_t tb = 0, ta = 0, pta = 0, ptb = 0, pp = 0, peb = 0, pea = 0, any = 0, drum = kit_role(cb[0]) || cb[4] == 9u;
        CHECK(!memcmp(ca, cb, 1) && !memcmp(ca + 4, cb + 4, PIECE_CHREC - 4), "%s ch %u: the record changed past its sound, volume, pan", what, i);
        CHECK((ca[2] == cb[2] && ca[3] == cb[3]) || (ca[2] == MIX_LV[ca[0] < ROLE_COUNT ? ca[0] : ROLE_OTHER][0] && ca[3] == MIX_LV[ca[0] < ROLE_COUNT ? ca[0] : ROLE_OTHER][1]),
              "%s ch %u: (US-89) AUTO-MIX's volume %u / pan %u for its role", what, i, ca[2], ca[3]);   /* (US-89: the mix
                                                 * fields changed by AUTO-MIX; the notes as before, below) */
        for (j = 0; j < pc_u32(cb + 8); j++, eb += PIECE_EV, ea += PIECE_EV) {
            uint32_t eob, eoa, va = ea[5] & 127u, vb = eb[5] & 127u;
            tb += pc_u16(eb); ta += pc_u16(ea);
            CHECK(ea[4] == eb[4], "%s ch %u ev %u: pitch %u was %u", what, i, j, ea[4], eb[4]);
            if (eb[4] == PIECE_REST) continue;
            eob = tb + pc_u16(eb + 2); eoa = ta + pc_u16(ea + 2);
            CHECK(tb >= len ? ta == tb : ta < len, "%s ch %u ev %u: at %u (was %u), the loop ends at %u", what, i, j, ta, tb, len);
            CHECK(pc_u16(ea + 2) >= 1u && eoa == eob, "%s ch %u ev %u: end %u was %u (length %u)", what, i, j, eoa, eob, pc_u16(ea + 2));
            CHECK(ta + m >= tb && ta <= tb + m, "%s ch %u ev %u: moved %d ticks (at most %u)", what, i, j, (int)ta - (int)tb, m);
            CHECK(!(drum && tb % PIECE_PPQ == 0u) || ta == tb, "%s ch %u ev %u: a drum on the beat moved", what, i, j);
            CHECK(va >= 1u && va <= 127u && (int)va - (int)vb >= -11 && (int)va - (int)vb <= 16 && (ea[5] & 128u) == (eb[5] & 128u),
                  "%s ch %u ev %u: velocity %u was %u", what, i, j, ea[5], eb[5]);
            if (any) {                          /* order: a later tick stays later; one tick's notes stay together */
                CHECK(tb == ptb ? ta == pta && ea[4] >= pp : ta > pta, "%s ch %u ev %u: order (%u,%u) after (%u,%u)", what, i, j, ta, ea[4], pta, pp);
                CHECK(!(tb >= peb) || ta >= pea, "%s ch %u ev %u: now overlaps a note before it", what, i, j);
            }
            moved += ta != tb;
            ptb = tb; pta = ta; pp = ea[4]; any = 1;
            if (eob > peb) peb = eob;
            if (eoa > pea) pea = eoa;
        }
    }
    return moved;
}

static void t74_1_gen_unchanged_feel_changes_only_sounds_onsets_velocities(void)
{
    uint32_t st, s, crc = 0xFFFFFFFFu;
    int n;
    for (st = 0; st < gen_nstyles(); st++)
        for (s = 0; s < 10u; s++) {
            n = mksong(st, 1000u + s * 7919u, s % 2u, out);
            CHECK(n > 0, "style %u seed %u: %d", st, s, n);
            if (n <= 0) continue;
            if (st < T2M_NSTYLE_T2M) crc = piece_crc_step(crc, out, (uint32_t)n);   /* (US-79: text2midi's 12; the FM-1's own after, tested too) */
            memcpy(felt, out, (size_t)n);
            feel_apply(felt, st, 1000u + s * 7919u);
            groove_ok(out, felt, pc_u32(out + 12), gen_style_name(st));
        }
    printf("74.1 gen_song CRC %08x\n", ~crc);
    CHECK(~crc == GEN_V26_CRC, "gen.c's pieces changed: %08x, v26 %08x", ~crc, GEN_V26_CRC);
}

/* a bare piece of nch channels of these roles (sounds 255, no notes): what feel_sounds reads */
static void bare(uint8_t *b, uint32_t nch, const uint8_t *roles)
{
    uint32_t i;
    memset(b, 0, PIECE_HDR + nch * PIECE_CHREC + 4u);
    memcpy(b, "F1P1", 4);
    b[4] = 1; b[5] = (uint8_t)nch;
    fl_w16(b + 8, 1200); fl_w16(b + 10, PIECE_PPQ); fl_w32(b + 12, 384); b[16] = 'T';
    fl_w32(b + 40, PIECE_HDR + nch * PIECE_CHREC + 4u);
    for (i = 0; i < nch; i++) {
        uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
        c[0] = roles[i]; c[1] = kit_role(roles[i]) ? 0u : 135u; c[2] = 100; c[3] = 64; c[4] = (uint8_t)(kit_role(roles[i]) ? 9u : i);
        fl_w32(c + 12, PIECE_HDR + nch * PIECE_CHREC);
    }
    feel_seal(b);
}

static void t74_2_no_two_pitched_parts_share_a_sound_lead_and_chords_differ(void)
{
    uint8_t b[256];
    uint32_t st, set, s, i, j, checked = 0;
    for (st = 0; st < 12u; st++)
        for (set = 0; set < 4u; set++)
            for (s = 0; s < 2000u; s++) {
                bare(b, NSET[set], SETS[set]);
                feel_sounds(b, st, s * 2654435761u + set);
                for (i = 0; i < NSET[set]; i++) {
                    const uint8_t *ci = b + PIECE_HDR + i * PIECE_CHREC;
                    CHECK(ci[1] < sound_count, "style %u: ch %u sound %u", st, i, ci[1]);
                    for (j = 0; j < i; j++) {
                        const uint8_t *cj = b + PIECE_HDR + j * PIECE_CHREC;
                        if (!is_kit(ci[1])) CHECK(ci[1] != cj[1], "style %u set %u seed %u: ch %u and %u both %s", st, set, s, j, i, sound_name(ci[1]));
                        if ((ci[0] == ROLE_LEAD && cj[0] == ROLE_CHORDS) || (ci[0] == ROLE_CHORDS && cj[0] == ROLE_LEAD))
                            CHECK(cat_of(ci[1]) != cat_of(cj[1]), "style %s seed %u: LEAD and CHORDS both %s (%s, %s)", gen_style_name(st), s,
                                  CAT_NAME[cat_of(ci[1])], sound_name(ci[1]), sound_name(cj[1]));
                    }
                    checked++;
                }
            }
    printf("74.2 %u parts\n", checked);
}

static void t74_3_kits_only_on_kit_parts_never_a_pitched_part_on_a_kit(void)
{
    uint8_t b[256];
    static const uint8_t EIGHT_LEADS[8] = {0, 0, 0, 0, 0, 0, 0, 0}, KITS[8] = {5, 6, 5, 6, 5, 6, 5, 6};
    uint32_t st, s, i, k, set;
    for (st = 0; st < 12u; st++)
        for (s = 0; s < 500u; s++) {
            for (set = 0; set < 4u; set++) {
                bare(b, NSET[set], SETS[set]);
                feel_sounds(b, st, s);
                for (i = 0; i < NSET[set]; i++) {
                    const uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
                    CHECK(is_kit(c[1]) == kit_role(c[0]), "style %u: role %u got %s", st, c[0], sound_name(c[1]));
                }
            }
            bare(b, 8, EIGHT_LEADS);            /* (hostile) eight leads: eight pitched sounds, all different, no kit */
            feel_sounds(b, st, s);
            for (i = 0; i < 8u; i++)
                for (k = 0; k < 8u; k++) {
                    CHECK(!is_kit(b[PIECE_HDR + i * PIECE_CHREC + 1]), "eight leads: a kit");
                    CHECK(i == k || b[PIECE_HDR + i * PIECE_CHREC + 1] != b[PIECE_HDR + k * PIECE_CHREC + 1], "eight leads: %u and %u share", i, k);
                }
            bare(b, 8, KITS);                   /* eight kit parts: kits only (as many different as the palette has) */
            feel_sounds(b, st, s);
            for (i = 0; i < 8u; i++) CHECK(is_kit(b[PIECE_HDR + i * PIECE_CHREC + 1]), "eight kits: %u pitched", i);
            CHECK(b[PIECE_HDR + 1] != b[PIECE_HDR + PIECE_CHREC + 1], "two kit parts on one kit");
        }
    bare(b, 4, SETS[0]);                        /* (hostile) a style past the last: nothing changes */
    memcpy(felt, b, 256);
    feel_sounds(b, FEEL_NSTYLE, 1);             /* (US-79: the FM-1's own styles after the 12) */
    feel_sounds(b, 255, 1);
    CHECK(!memcmp(b, felt, 256), "style %u / 255 changed the piece", FEEL_NSTYLE);
}

static void t74_4_palettes_name_their_sounds(void)
{
    uint32_t st, sl, k, sweet = 0, total = 0;
    for (st = 0; st < 12u; st++)
        for (sl = 0; sl < FS_N; sl++) {
            uint32_t n = 0;
            for (k = 0; k < FEEL_PER; k++) {
                const feel_snd_t *e = &FEEL_PAL[st][sl][k];
                if (e->id == FEEL_NONE) continue;
                n++; total++;
                sweet += e->id >= 138u;
                CHECK(sound_find(e->e, e->p) == e->id, "%s slot %u: %s %s is %u, not %u", gen_style_name(st), sl, e->e, e->p, sound_find(e->e, e->p), e->id);
                CHECK(cat_of(e->id) == e->cat, "%s: %s in %s, said %u", gen_style_name(st), e->p, CAT_NAME[cat_of(e->id)], e->cat);
                CHECK(is_kit(e->id) == (sl == FS_KIT), "%s slot %u: %s a kit %u", gen_style_name(st), sl, e->p, is_kit(e->id));
            }
            CHECK(n >= 2u, "%s slot %u: %u sounds (at least 2)", gen_style_name(st), sl, n);
        }
    CHECK((uint32_t)FK_DRUMS == (uint32_t)CAT_DRUMS && (uint32_t)FK_FX == (uint32_t)CAT_FX && (uint32_t)FK_KEYS == (uint32_t)CAT_KEYS, "FK_* != CAT_*");
    printf("74.4 %u palette sounds, %u of them SWEET\n", total, sweet);
}

static void t74_5_feel_bounds_on_real_songs(void)
{
    uint32_t st, s, set, moved = 0, notes = 0;
    for (st = 0; st < 12u; st++)
        for (s = 0; s < 12u; s++)
            for (set = 0; set < 4u; set += 1u) {
                int n = mksong(st, 77u + s * 104729u + set, set, out);
                uint32_t i;
                if (n <= 0) { CHECK(set == 3u && n == GEN_EEMPTY, "style %u: %d", st, n); continue; }
                memcpy(felt, out, (size_t)n);
                feel_apply(felt, st, 77u + s);
                moved += groove_ok(out, felt, pc_u32(out + 12), gen_style_name(st));
                for (i = 0; i < out[5]; i++) notes += pc_u32(out + PIECE_HDR + i * PIECE_CHREC + 8);
            }
    printf("74.5 %u notes, %u moved\n", notes, moved);
    CHECK(moved * 5u > notes, "only %u of %u notes moved", moved, notes);   /* (it grooves: most notes move) */
}

/* a one-channel piece of these notes (tick, dur, pitch, vel), len ticks long */
static uint32_t one(uint8_t *b, uint32_t role, uint32_t tempo_x10, uint32_t len, const uint32_t (*nt)[4], uint32_t n)
{
    uint32_t i, off = PIECE_HDR + PIECE_CHREC, t = 0, total = off + n * PIECE_EV + 4u;
    memset(b, 0, total);
    memcpy(b, "F1P1", 4);
    b[4] = 1; b[5] = 1;
    fl_w16(b + 8, tempo_x10); fl_w16(b + 10, PIECE_PPQ); fl_w32(b + 12, len); b[16] = 'H';
    fl_w32(b + 40, total);
    b[PIECE_HDR] = (uint8_t)role; b[PIECE_HDR + 1] = 3; b[PIECE_HDR + 2] = 100; b[PIECE_HDR + 4] = role == ROLE_DRUMS ? 9u : 0u;
    fl_w32(b + PIECE_HDR + 8, n); fl_w32(b + PIECE_HDR + 12, off);
    for (i = 0; i < n; i++) {
        uint8_t *e = b + off + i * PIECE_EV;
        fl_w16(e, nt[i][0] - t); fl_w16(e + 2, nt[i][1]); e[4] = (uint8_t)nt[i][2]; e[5] = (uint8_t)nt[i][3];
        t = nt[i][0];
    }
    feel_seal(b);
    return total;
}

static void t74_6_hostile_never_negative_never_past_the_loop_off_never_before_on(void)
{
    static const uint32_t A[][4] = {{0, 1, 60, 1}, {0, 1, 64, 127}, {1, 1, 60, 127 | 128}, {2, 383, 62, 64}, {383, 1, 67, 1}};
    static const uint32_t B[][4] = {{0, 65535, 60, 100}, {1, 2, 61, 100}, {2, 1, 62, 100}, {3, 1, 63, 100}, {4, 1, 64, 100},
                                    {5, 380, 65, 100}, {383, 1, 66, 100}};   /* a note every tick, then the loop's last */
    static const uint32_t C[][4] = {{0, 96, 36, 120}, {48, 1, 42, 3}, {96, 96, 38, 120}, {144, 48, 42, 126}, {191, 1, 46, 70}};
    static const uint32_t D[][4] = {{0, 30, 48, 90}, {0, 30, 52, 90}, {0, 1, 55, 90}, {0, 30, 59, 90}, {30, 2, 60, 90}, {31, 1, 62, 90}};
    uint8_t b[PIECE_HDR + PIECE_CHREC + 64 * PIECE_EV + 4], a[sizeof b];
    uint32_t s, tempo, len;
    for (s = 0; s < 400u; s++)
        for (tempo = 300; tempo <= 3000; tempo += 900) {
            len = one(b, ROLE_LEAD, tempo, 384, A, 5); memcpy(a, b, len); feel_groove(a, s, 384); feel_seal(a); groove_ok(b, a, 384, "A");
            len = one(b, ROLE_CHORDS, tempo, 384, B, 7); memcpy(a, b, len); feel_groove(a, s, 384); feel_seal(a); groove_ok(b, a, 384, "B");
            len = one(b, ROLE_DRUMS, tempo, 192, C, 5); memcpy(a, b, len); feel_groove(a, s, 192); feel_seal(a); groove_ok(b, a, 192, "C");
            len = one(b, ROLE_PAD, tempo, 384, D, 6); memcpy(a, b, len); feel_groove(a, s, 384); feel_seal(a); groove_ok(b, a, 384, "D");
            len = one(b, ROLE_LEAD, tempo, 384, A, 5); memcpy(a, b, len); feel_groove(a, s, 3); feel_seal(a); groove_ok(b, a, 3, "A cut at 3");
            len = one(b, ROLE_CHORDS, tempo, 384, B, 7); memcpy(a, b, len); feel_groove(a, s, 4); feel_seal(a); groove_ok(b, a, 4, "B cut at 4");
        }
}

static void t74_7_same_seed_same_piece_seeds_vary_it(void)
{
    static uint8_t again[PIECE_MAX_BYTES];
    uint32_t st, s, leads[256] = {0}, kinds = 0, differ = 0;
    int n;
    for (st = 0; st < 12u; st++) {
        memset(leads, 0, sizeof leads);
        kinds = 0;
        for (s = 0; s < 40u; s++) {
            uint32_t seed = 5u + s * 40503u;
            n = mksong(st, seed, 0, out);
            if (n <= 0) continue;
            memcpy(felt, out, (size_t)n); feel_apply(felt, st, seed);
            memcpy(again, out, (size_t)n); feel_apply(again, st, seed);
            CHECK(!memcmp(felt, again, (size_t)n), "%s seed %u: two pieces of one seed", gen_style_name(st), seed);
            memcpy(again, out, (size_t)n); feel_apply(again, st, seed + 1u);
            differ += memcmp(felt, again, (size_t)n) != 0;
            if (!leads[felt[PIECE_HDR + 2u * PIECE_CHREC + 1]]++) kinds++;   /* (channel 2: the lead, by fit.rs' order) */
        }
        CHECK(kinds >= 3u, "%s: %u lead sounds over 40 seeds", gen_style_name(st), kinds);
    }
    CHECK(differ >= 12u * 40u - 2u, "another seed: the same feel %u times", 12u * 40u - differ);
}

/* (US-75) SWEET pack 2 in the palettes: 12 entries in slots that were free (none moved), GRAIN only on PAD (+ DRONE),
 * VIBES / FLUTE only on melodic slots; each drawn by some seed, never on a kit part, never shared by two parts */
static void t75_8_palettes_offer_sweet_pack_2_where_it_fits(void)
{
    static const uint8_t ROLES[8] = {ROLE_LEAD, ROLE_COUNTER, ROLE_CHORDS, ROLE_PAD, ROLE_BASS, ROLE_ARP, ROLE_DRONE, ROLE_DRUMS};
    uint8_t b[256], seen[SOUND_MAX] = {0};
    uint32_t st, sl, k, n = 0, s, i, j;
    for (st = 0; st < 12u; st++)
        for (sl = 0; sl < FS_N; sl++)
            for (k = 0; k < FEEL_PER; k++) {
                const feel_snd_t *e = &FEEL_PAL[st][sl][k];
                if (e->id == FEEL_NONE || e->id < 175u || e->id >= 187u) continue;   /* (US-80: the singers, t80_9) */
                n++;
                CHECK(sounds[e->id].e == &ENG_GRAIN ? sl == FS_PAD : sl == FS_LEAD || sl == FS_COUNTER || sl == FS_ARP,
                      "75.8 %s: %s in slot %u", gen_style_name(st), e->p, sl);
                CHECK(k + 1u == FEEL_PER || FEEL_PAL[st][sl][k + 1u].id == FEEL_NONE, "75.8 %s: %s appended, not inserted", gen_style_name(st), e->p);
            }
    CHECK(n == 12u, "75.8 %u SWEET 2 palette entries (want 12)", n);
    for (st = 0; st < 12u; st++)
        for (s = 0; s < 400u; s++) {
            bare(b, 8, ROLES);
            feel_sounds(b, st, s * 2654435761u + 7u);
            for (i = 0; i < 8u; i++) {
                uint32_t id = b[PIECE_HDR + i * PIECE_CHREC + 1];
                seen[id] = 1;
                if (id >= 175u && id < 187u) CHECK(!kit_role(ROLES[i]), "75.8 a kit part on %s", sound_name(id));
                for (j = 0; j < i; j++) CHECK(is_kit(id) || id != b[PIECE_HDR + j * PIECE_CHREC + 1], "75.8 %s twice", sound_name(id));
            }
        }
    for (st = 0, n = 0; st < 12u; st++)
        for (sl = 0; sl < FS_N; sl++)
            for (k = 0; k < FEEL_PER; k++)
                if (FEEL_PAL[st][sl][k].id != FEEL_NONE && FEEL_PAL[st][sl][k].id >= 175u && FEEL_PAL[st][sl][k].id < 187u)
                    CHECK(seen[FEEL_PAL[st][sl][k].id], "75.8 %s never drawn", FEEL_PAL[st][sl][k].p);
    for (k = 175u, n = 0; k < 187u; k++) n += seen[k];
    printf("75.8 SWEET 2 in the palettes: 12 entries, %u sounds drawn over 4,800 songs\n", n);
}

/* (US-80) the singing voices in the palettes: SINGER EN on POP's and RNB's LEAD, SCAT EN on RNB's COUNTER, UTA JA on
 * AMBIENT's LEAD, WORD CHOIR on CINEMA's PAD, OOH AH on POP's PAD; only there; each drawn by some seed for its slot's
 * role, never on a kit part, never shared by two parts of a song */
static void t80_9_palettes_offer_the_singers_where_they_fit(void)
{
    static const uint8_t ROLES[8] = {ROLE_LEAD, ROLE_COUNTER, ROLE_CHORDS, ROLE_PAD, ROLE_BASS, ROLE_ARP, ROLE_DRONE, ROLE_DRUMS};
    static const struct { uint8_t st, sl; uint16_t id; } WANT[6] = {
        {0, FS_LEAD, 187}, {14, FS_LEAD, 187}, {14, FS_COUNTER, 188}, {12, FS_LEAD, 189}, {11, FS_PAD, 190}, {0, FS_PAD, 191}};
    uint8_t b[256];
    uint32_t st, sl, k, n = 0, s, i, j, w, seen[6] = {0};
    for (st = 0; st < FEEL_NSTYLE; st++)
        for (sl = 0; sl < FS_N; sl++)
            for (k = 0; k < FEEL_PER; k++) {
                const feel_snd_t *e = &FEEL_PAL[st][sl][k];
                uint32_t ok = 0;
                if (e->id == FEEL_NONE || e->id < 187u) continue;
                n++;
                for (w = 0; w < 6u; w++) ok |= WANT[w].st == st && WANT[w].sl == sl && WANT[w].id == e->id;
                CHECK(ok && sounds[e->id].e == &ENG_SING && e->cat == CAT_VOICES, "80.9 %s: %s in slot %u", gen_style_name(st), e->p, sl);
            }
    CHECK(n == 6u, "80.9 %u singer palette entries (want 6)", n);
    CHECK(!strcmp(gen_style_name(0), "POP") && !strcmp(gen_style_name(11), "CINEMA") && !strcmp(gen_style_name(12), "AMBIENT") &&
          !strcmp(gen_style_name(14), "RNB"), "80.9 the styles by number");
    for (w = 0; w < 6u; w++)
        for (s = 0; s < 400u && !seen[w]; s++) {
            bare(b, 8, ROLES);
            feel_sounds(b, WANT[w].st, s * 2654435761u + 11u);
            for (i = 0; i < 8u; i++) {
                uint32_t id = b[PIECE_HDR + i * PIECE_CHREC + 1];
                if (id >= 187u) {
                    CHECK(!kit_role(ROLES[i]) && id < sound_count, "80.9 a kit part on %s", sound_name(id));
                    for (j = 0; j < i; j++) CHECK(id != b[PIECE_HDR + j * PIECE_CHREC + 1], "80.9 %s twice", sound_name(id));
                    if (id == WANT[w].id && feel_slot(ROLES[i]) == WANT[w].sl) seen[w] = 1;
                }
            }
        }
    for (w = 0; w < 6u; w++) CHECK(seen[w], "80.9 %s never drawn in %s", sound_name(WANT[w].id), gen_style_name(WANT[w].st));
    printf("80.9 the singers in the palettes: 6 entries, each drawn\n");
}

int main(void)
{
    synth_init();
    t74_1_gen_unchanged_feel_changes_only_sounds_onsets_velocities();
    t74_2_no_two_pitched_parts_share_a_sound_lead_and_chords_differ();
    t74_3_kits_only_on_kit_parts_never_a_pitched_part_on_a_kit();
    t74_4_palettes_name_their_sounds();
    t74_5_feel_bounds_on_real_songs();
    t74_6_hostile_never_negative_never_past_the_loop_off_never_before_on();
    t74_7_same_seed_same_piece_seeds_vary_it();
    t75_8_palettes_offer_sweet_pack_2_where_it_fits();
    t80_9_palettes_offer_the_singers_where_they_fit();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
