/* SPDX-License-Identifier: GPL-3.0-only */
/* US-77 (decision 104): MORPH, a composed song made again while it plays (gen.c gen_morph, gen_morph_prog).
 * 77.1 gen.c's whole-song output unchanged (v26's 120 pieces, one CRC) and gen_morph with the song's own settings is
 * gen_song's piece byte for byte; 77.2 DENSITY busier / sparser, CHORDS a new progression with the drums identical,
 * GROOVE a new bass and lead with the drums identical; 77.3 hostile: bad settings refused, a song too big for one
 * 32 KB buffer GEN_EFULL (never a shorter piece), nothing past cap; 77.4 the same settings the same piece. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gen.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define GEN_V26_CRC 0x03429607u                 /* gen_song's 120 pieces, as v26's gen.c made them (song_test 76.1) */
#define CANARY 64u

static uint8_t work[GEN_WORK], out[PIECE_MAX_BYTES], mo[PIECE_MAX_BYTES + CANARY], mo2[PIECE_MAX_BYTES + CANARY];
static const uint8_t R8[8] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC};

static void opts(gen_opts_t *o, uint32_t st, uint32_t seed, uint32_t parts, uint32_t bars)
{
    uint32_t i;
    memset(o, 0, sizeof *o);
    o->style = (uint8_t)st; o->mood = (uint8_t)gen_style_mood(st); o->key = (uint8_t)(seed % 12u);
    o->tempo = (uint16_t)gen_style_tempo(st); o->bars = (uint16_t)bars; o->parts = (uint8_t)parts;
    for (i = 0; i < parts; i++) o->role[i] = R8[i];
    o->work = work; o->work_len = sizeof work;
    gen_vary(o, seed);
}
static int morph(const gen_opts_t *o, uint32_t seed, uint32_t bars, int e, uint32_t c, uint32_t g, uint8_t *buf)
{
    gen_opts_t v = *o;
    v.energy = (int8_t)e;
    gen_morph_chords(&v, c);
    v.work = 0; v.work_len = 0;
    return gen_morph(&v, seed, bars, g, "M", buf, PIECE_MAX_BYTES);
}
/* channel ch's events (count + bytes) of piece b */
static const uint8_t *chev(const uint8_t *b, uint32_t ch, uint32_t *n)
{
    const uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC;
    *n = pc_u32(c + 8);
    return b + pc_u32(c + 12);
}
static int same_ch(const uint8_t *a, const uint8_t *b, uint32_t ch)
{
    uint32_t na, nb;
    const uint8_t *ea = chev(a, ch, &na), *eb = chev(b, ch, &nb);
    return na == nb && !memcmp(ea, eb, na * PIECE_EV);
}
static uint32_t notes_of(const uint8_t *b, uint32_t role)
{
    uint32_t ch, n, t = 0;
    for (ch = 0; ch < b[5]; ch++) if (b[PIECE_HDR + ch * PIECE_CHREC] == role) { chev(b, ch, &n); t += n; }
    return t;
}

static void t77_1_gen_unchanged_morph_as_composed_is_the_song(void)
{
    uint32_t st, s, crc = 0xFFFFFFFFu, same = 0, tried = 0;
    int n, m;
    for (st = 0; st < gen_nstyles(); st++)
        for (s = 0; s < 10u; s++) {
            gen_opts_t o;
            uint32_t seed = 1000u + s * 7919u, bars = 0;
            memset(&o, 0, sizeof o);           /* (76.1's 120: 8 bars, NEW SONG's four or all eight) */
            o.style = (uint8_t)st; o.mood = (uint8_t)gen_style_mood(st); o.key = (uint8_t)(seed % 12u);
            o.tempo = (uint16_t)gen_style_tempo(st); o.bars = 8; o.parts = s % 2u ? 8u : 4u;
            memcpy(o.role, R8, o.parts);
            o.work = work; o.work_len = sizeof work;
            gen_vary(&o, seed);
            n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
            CHECK(n > 0, "style %u seed %u: %d", st, s, n);
            if (n <= 0) continue;
            if (st < T2M_NSTYLE_T2M) crc = piece_crc_step(crc, out, (uint32_t)n);   /* (US-79: text2midi's 12; the FM-1's own after, tested too) */
            memset(mo, 0xA5, sizeof mo);
            o.name = 0;
            {
                char nm[PIECE_NAME + 1];
                memcpy(nm, out + 16, PIECE_NAME); nm[PIECE_NAME] = 0;
                o.work = 0; o.work_len = 0;
                m = gen_morph(&o, seed, bars, 0, nm, mo, PIECE_MAX_BYTES);
            }
            tried++;
            CHECK(m == n && !memcmp(mo, out, (size_t)n), "%s seed %u: as composed %d, not the song (%d)", gen_style_name(st), seed, m, n);
            same += m == n && !memcmp(mo, out, (size_t)n);
        }
    for (st = 0; st < gen_nstyles(); st++)     /* longer songs: 24 and 32 bars, 8 parts: the song, or GEN_EFULL */
        for (s = 0; s < 4u; s++) {
            gen_opts_t o;
            uint32_t seed = 77u + s * 104729u, bars = 0;
            opts(&o, st, seed, 8, s % 2u ? 32u : 24u);
            n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
            if (n <= 0) continue;
            o.work = 0; o.work_len = 0;
            {
                char nm[PIECE_NAME + 1];
                memcpy(nm, out + 16, PIECE_NAME); nm[PIECE_NAME] = 0;
                m = gen_morph(&o, seed, bars, 0, nm, mo, PIECE_MAX_BYTES);
            }
            tried++;
            CHECK(m == GEN_EFULL || (m == n && !memcmp(mo, out, (size_t)n)), "%s %u bars: %d", gen_style_name(st), bars, m);
            same += m == n && !memcmp(mo, out, (size_t)n);
        }
    printf("77.1 gen_song CRC %08x, morph as composed = the song %u / %u\n", ~crc, same, tried);
    CHECK(~crc == GEN_V26_CRC, "gen.c's pieces changed: %08x, v26 %08x", ~crc, GEN_V26_CRC);
    CHECK(same >= 120u + 40u, "too few songs morph: %u", same);
}

static void t77_2_density_chords_groove(void)
{
    uint32_t st, s, drums[5] = {0}, pitched[5] = {0}, differ = 0, pieces = 0, ch_same = 0, ch_new = 0, gr_new = 0, gr_dr = 0;
    uint32_t nprog = 0;
    for (st = 0; st < gen_nstyles(); st++)
        for (s = 0; s < 6u; s++) {
            gen_opts_t o;
            uint32_t seed = 31u + s * 7907u, bars = 0, ch, e;
            int n, m;
            opts(&o, st, seed, s % 2u ? 8u : 4u, 8);
            n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
            if (n <= 0) continue;
            pieces++;
            for (e = 0; e < 5u; e++) {          /* DENSITY 1..5 (energy -2..+2) */
                m = morph(&o, seed, bars, (int)e - 2, 0, 0, mo);
                CHECK(m > 0 && piece_check(mo, (uint32_t)m) == PE_OK, "%s energy %d: %d", gen_style_name(st), (int)e - 2, m);
                if (m <= 0) continue;
                drums[e] += notes_of(mo, ROLE_DRUMS);
                pitched[e] += notes_of(mo, ROLE_CHORDS) + notes_of(mo, ROLE_ARP) + notes_of(mo, ROLE_LEAD);
                if (e != 2u) differ += m != n || memcmp(mo, out, (size_t)n);
            }
            nprog += gen_morph_nchords(&o) > 1u;
            if (gen_morph_nchords(&o) > 1u) {  /* CHORDS 2: another progression, the drums note for note */
                m = morph(&o, seed, bars, 0, 1, 0, mo);
                CHECK(m > 0 && piece_check(mo, (uint32_t)m) == PE_OK, "%s chords: %d", gen_style_name(st), m);
                if (m > 0 && mo[5] == out[5]) {
                    uint32_t pd = 0;
                    for (ch = 0; ch < out[5]; ch++) {
                        uint32_t r = out[PIECE_HDR + ch * PIECE_CHREC];
                        if (r == ROLE_DRUMS || r == ROLE_PERC) ch_same += same_ch(mo, out, ch) ? 0 : 1000;
                        else if (r == ROLE_CHORDS || r == ROLE_BASS) pd += !same_ch(mo, out, ch);
                    }
                    ch_new += pd > 0;
                }
            }
            m = morph(&o, seed, bars, 0, 0, 3, mo);   /* GROOVE 4: a new bass and lead, the drums note for note */
            CHECK(m > 0 && piece_check(mo, (uint32_t)m) == PE_OK, "%s groove: %d", gen_style_name(st), m);
            if (m > 0 && mo[5] == out[5]) {
                uint32_t nb = 0, nl = 0;
                for (ch = 0; ch < out[5]; ch++) {
                    uint32_t r = out[PIECE_HDR + ch * PIECE_CHREC];
                    if (r == ROLE_DRUMS || r == ROLE_PERC) gr_dr += !same_ch(mo, out, ch);
                    if (r == ROLE_BASS) nb += !same_ch(mo, out, ch);
                    if (r == ROLE_LEAD) nl += !same_ch(mo, out, ch);
                }
                gr_new += nb && nl;
            }
        }
    printf("77.2 drums by density %u %u %u %u %u, chords+arp+lead %u %u %u %u %u; %u / %u differ; chords new %u / %u, "
           "drums changed %u; groove new %u / %u, drums changed %u\n", drums[0], drums[1], drums[2], drums[3], drums[4],
           pitched[0], pitched[1], pitched[2], pitched[3], pitched[4], differ, 4u * pieces, ch_new, nprog, ch_same, gr_new, pieces, gr_dr);
    CHECK(drums[0] < drums[1] && drums[1] < drums[2] && drums[2] < drums[3] && drums[3] < drums[4], "drums not busier with density");
    CHECK(pitched[0] < pitched[1] && pitched[1] < pitched[2] && pitched[2] < pitched[3] && pitched[3] < pitched[4], "parts not busier with density");
    CHECK(differ * 10u >= 4u * pieces * 9u, "density changes too few songs: %u", differ);
    CHECK(nprog == pieces && ch_new * 10u >= nprog * 9u && !ch_same, "chords: %u new of %u, drums %u", ch_new, nprog, ch_same);
    CHECK(gr_new * 10u >= pieces * 9u && !gr_dr, "groove: %u new of %u, drums changed %u", gr_new, pieces, gr_dr);
}

static void t77_3_hostile(void)
{
    gen_opts_t o, v;
    uint32_t seed = 4242u, bars = 0, k, st, big = 0;
    int n, m;
    opts(&o, 0, seed, 4, 8);
    n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
    CHECK(n > 0, "song %d", n);
    v = o; v.energy = 3; CHECK(gen_morph(&v, seed, bars, 0, "M", mo, PIECE_MAX_BYTES) == GEN_EARG, "energy 3");
    v = o; v.energy = -3; CHECK(gen_morph(&v, seed, bars, 0, "M", mo, PIECE_MAX_BYTES) == GEN_EARG, "energy -3");
    CHECK(gen_morph(&o, seed, bars, GEN_MORPH_GROOVES, "M", mo, PIECE_MAX_BYTES) == GEN_EARG, "groove 8");
    CHECK(gen_morph(&o, seed, 0, 0, "M", mo, PIECE_MAX_BYTES) == GEN_EARG, "bars 0");
    CHECK(gen_morph(&o, seed, 65, 0, "M", mo, PIECE_MAX_BYTES) == GEN_EARG, "bars 65");
    CHECK(gen_morph(&o, seed, bars, 0, "M", mo, GEN_MIN_CAP - 1u) == GEN_ESPACE, "cap under 32 KB");
    CHECK(gen_morph(0, seed, bars, 0, "M", mo, PIECE_MAX_BYTES) == GEN_EARG && gen_morph(&o, seed, bars, 0, "M", 0, PIECE_MAX_BYTES) == GEN_EARG, "null");
    v = o; v.prog = (uint8_t)(gen_nprogs() + 1u); CHECK(gen_morph(&v, seed, bars, 0, "M", mo, PIECE_MAX_BYTES) == GEN_EARG, "prog");
    v = o; v.energy = 2; v.energy = 0; CHECK(gen_morph(&v, seed, bars, 0, "M", mo, PIECE_MAX_BYTES) > 0, "fine");
    v = o; v.flow = 2; CHECK(gen_morph(&v, seed, bars, 0, "M", mo, PIECE_MAX_BYTES) == GEN_EARG, "flow 2");
    for (st = 0; st < gen_nstyles(); st++) {   /* CHORDS: as composed, the mood's others each once, o's own last, flowing */
        uint32_t np, own;
        uint8_t seen[32] = {0};
        opts(&o, st, seed + st, 4, 8);
        own = o.prog ? o.prog : T2M_STYLE[st].prog[o.mood] + 1u;
        np = gen_morph_nchords(&o);
        CHECK(np >= 3u && np <= 16u, "%s: %u steps", gen_style_name(st), np);
        v = o; gen_morph_chords(&v, 0); CHECK(!memcmp(&v, &o, sizeof o), "%s: step 0 not as composed", gen_style_name(st));
        v = o; gen_morph_chords(&v, np); CHECK(!memcmp(&v, &o, sizeof o), "%s: past the last changed it", gen_style_name(st));
        for (k = 1; k < np; k++) {
            v = o;
            gen_morph_chords(&v, k);
            CHECK(v.flow == 1u && v.prog >= 1u && v.prog <= gen_nprogs() && (k + 1u == np) == (v.prog == own) && !seen[v.prog],
                  "%s step %u: prog %u flow %u", gen_style_name(st), k, v.prog, v.flow);
            seen[v.prog] = 1;
        }
    }
    for (st = 0; st < gen_nstyles(); st++) {   /* the densest: 64 bars, 8 parts, busiest: GEN_EFULL or a whole piece */
        int e;
        opts(&o, st, seed, 8, 64);
        o.tempo = 240;
        n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
        if (n <= 0) continue;
        for (e = 0; e <= 2; e += 2) {
            memset(mo, 0xA5, sizeof mo);
            m = morph(&o, seed, bars, e, 0, 0, mo);
            for (k = PIECE_MAX_BYTES; k < sizeof mo; k++) CHECK(mo[k] == 0xA5, "%s: written past cap", gen_style_name(st));
            CHECK(m == GEN_EFULL || (m > 0 && piece_check(mo, (uint32_t)m) == PE_OK && pc_u32(mo + 12) == pc_u32(out + 12)),
                  "%s 64 bars energy %d: %d", gen_style_name(st), e, m);
            big += m == GEN_EFULL;
        }
    }
    printf("77.3 hostile ok, %u of the densest GEN_EFULL\n", big);
    CHECK(big > 0, "no song too big to morph");
}

static void t77_4_same_settings_same_piece(void)
{
    uint32_t st, same = 0;
    for (st = 0; st < gen_nstyles(); st++) {
        gen_opts_t o;
        uint32_t seed = 9000u + st, bars = 0;
        int a, b;
        opts(&o, st, seed, 8, 8);
        if (gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars) <= 0) continue;
        a = morph(&o, seed, bars, 1, 2, 5, mo);
        morph(&o, seed, bars, -2, 1, 1, mo2);   /* (another between: no state carried) */
        b = morph(&o, seed, bars, 1, 2, 5, mo2);
        CHECK(a > 0 && a == b && !memcmp(mo, mo2, (size_t)a), "%s: two morphs of one setting differ", gen_style_name(st));
        same += a > 0 && a == b && !memcmp(mo, mo2, (size_t)a);
    }
    printf("77.4 %u same\n", same);
}

int main(void)
{
    t77_1_gen_unchanged_morph_as_composed_is_the_song();
    t77_2_density_chords_groove();
    t77_3_hostile();
    t77_4_same_settings_same_piece();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
