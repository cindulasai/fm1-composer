/* SPDX-License-Identifier: GPL-3.0-only */
/* US-79 (decision 106): the FM-1's own styles after text2midi's 12 (tools/fm1_kb, merged into t2m_kb.h).
 * 79.1 text2midi's 12 compose what they did in v31 (gen_song, gen_vary + feel, song arc, morph: one CRC); 79.2 the
 * STYLE knob's indices keep their meaning (0..11 text2midi's, by name and id; the new ones after); 79.3 every new
 * style composes for every mood, key and length 1..64 within 32 KB, valid notes, each part of its band sounding;
 * 79.4 the palettes: named sounds, kits only on kit parts, no two pitched parts on one sound, LEAD and CHORDS of
 * different kinds; 79.5 the song arc knows every new section; 79.6 morph (DENSITY, CHORDS, GROOVE) works on them;
 * 79.7 the same seed the same piece, seeds vary it; 79.8 each style's signature (tempo, groove, chords) is there. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FEEL_NAMES
#include "synth.c"
#include "gen.c"
#include "feel.c"
#include "song.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define V31_CRC 0xfb19dd6fu                     /* text2midi's 12 styles through everything, as v31 made them (t79_1) */

static uint8_t work[GEN_WORK], out[PIECE_MAX_BYTES + 64], felt[PIECE_MAX_BYTES + 64], mo[GEN_WORK + 64];
static const uint8_t SETS[4][8] = {
    {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD}, {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC},
    {ROLE_LEAD, ROLE_CHORDS, ROLE_PAD, ROLE_BASS}, {ROLE_LEAD, ROLE_LEAD, ROLE_CHORDS, ROLE_CHORDS, ROLE_BASS, ROLE_DRUMS, ROLE_PERC, ROLE_DRONE}};
static const uint8_t NSET[4] = {4, 8, 4, 8};

static gen_opts_t mkopts(uint32_t style, uint32_t mood, uint32_t key, uint32_t tempo, uint32_t bars, uint32_t set)
{
    gen_opts_t o;
    uint32_t i;
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)style; o.mood = (uint8_t)mood; o.key = (uint8_t)key; o.tempo = (uint16_t)tempo; o.bars = (uint16_t)bars;
    o.parts = NSET[set];
    for (i = 0; i < o.parts; i++) o.role[i] = SETS[set][i];
    o.work = work; o.work_len = sizeof work;
    return o;
}

static void t79_1_first_12_styles_byte_identical(void)
{
    static const uint32_t BARS[4] = {8, 16, 24, 32};
    uint32_t st, s, crc = 0xFFFFFFFFu, n0 = 0;
    for (st = 0; st < 12u; st++)
        for (s = 0; s < 8u; s++) {
            uint32_t seed = 4242u + st * 131u + s * 7919u, bars = 0;
            gen_opts_t o = mkopts(st, s % 2u, s * 5u % 12u, gen_style_tempo(st), BARS[s % 4u], s % 4u);
            int n, m, c = (int)(s % 3u);
            gen_vary(&o, seed);
            n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
            CHECK(n > 0, "style %u seed %u: %d", st, s, n);
            if (n <= 0) continue;
            n0++;
            crc = piece_crc_step(crc, out, (uint32_t)n);
            memcpy(felt, out, (size_t)n);
            feel_apply(felt, st, seed);
            crc = piece_crc_step(crc, felt, pc_u32(felt + 40));
            song_arc(felt, felt, seed, PIECE_MAX_BYTES);
            crc = piece_crc_step(crc, felt, pc_u32(felt + 40));
            o.energy = (int8_t)((int32_t)(s % 5u) - 2);
            gen_morph_chords(&o, (uint32_t)c);
            m = gen_morph(&o, seed, bars, s % GEN_MORPH_GROOVES, "M", mo, GEN_WORK);
            crc = piece_crc_step(crc, (const uint8_t *)&m, sizeof m);
            if (m > 0) crc = piece_crc_step(crc, mo, (uint32_t)m);
        }
    printf("79.1 %u songs of text2midi's 12 styles, CRC %08x\n", n0, ~crc);
    CHECK(~crc == V31_CRC, "text2midi's styles changed: %08x, v31 %08x", ~crc, V31_CRC);
}


static const char *const V31_NAMES[12] = {"POP", "ROCK", "HOUSE", "TECHNO", "TRAP", "BOOMBAP", "LOFI", "FUNK", "JAZZ", "REGGAE", "BOSSA", "CINEMA"};
static const char *const V31_IDS[12] = {"pop.generic", "rock.classic", "electronic.house", "electronic.techno", "hiphop.trap",
    "hiphop.boombap", "hiphop.lofi", "funk.classic", "jazz.swing", "reggae.roots", "latin.bossa", "cinematic.orchestral"};
static const char *const NEW_NAMES[6] = {"AMBIENT", "DNB", "RNB", "AFRO", "SYNTHWV", "CHIP"};
enum { S_AMBIENT = 12, S_DNB, S_RNB, S_AFRO, S_SYNTHWV, S_CHIP };

static void t79_2_old_style_indices_keep_their_meaning(void)
{
    uint32_t i;
    CHECK(gen_nstyles() == 18u && T2M_NSTYLE_T2M == 12u && FEEL_NSTYLE == gen_nstyles(), "%u styles, %u palettes", gen_nstyles(), FEEL_NSTYLE);
    for (i = 0; i < 12u; i++)
        CHECK(!strcmp(gen_style_name(i), V31_NAMES[i]) && !strcmp(T2M_STYLE[i].id, V31_IDS[i]), "style %u is %s %s", i, gen_style_name(i), T2M_STYLE[i].id);
    for (i = 0; i < 6u; i++) {
        const char *n = gen_style_name(12u + i);
        CHECK(n && !strcmp(n, NEW_NAMES[i]) && strlen(n) <= 7u, "style %u is %s", 12u + i, n ? n : "(none)");
        CHECK(gen_style_tempo(12u + i) >= T2M_STYLE[12u + i].tmin && gen_style_tempo(12u + i) <= T2M_STYLE[12u + i].tmax, "%s tempo", n);
    }
    CHECK(gen_style_name(gen_nstyles()) == 0 && gen_style_tempo(gen_nstyles()) == 120u, "past the last: a name");
    CHECK(gen_nprogs() > T2M_NPROG_T2M && T2M_NPROG_T2M == 10u, "progressions %u", gen_nprogs());
    for (i = 0; i < 12u; i++)                   /* text2midi's styles never take an FM-1 progression */
        CHECK(T2M_STYLE[i].prog[0] < T2M_NPROG_T2M && T2M_STYLE[i].prog[1] < T2M_NPROG_T2M && T2M_STYLE[i].sys[0] < 3u && T2M_STYLE[i].sys[1] < 3u, "%s", V31_NAMES[i]);
    printf("79.2 18 styles: text2midi's 12 at 0..11 by name and id, AMBIENT .. CHIP at 12..17\n");
}

/* the band a style's palette names (piece.h roles, in COMPOSER's order), at most 8 */
static uint32_t band(uint32_t st, uint8_t *roles)
{
    static const uint8_t ORDER[8] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_ARP, ROLE_COUNTER, ROLE_PERC};
    uint32_t n = 0, i;
    for (i = 0; i < 8u; i++) {
        uint32_t r = ORDER[i];
        int named = 0;
        switch (st) {
        case S_AMBIENT: named = r != ROLE_COUNTER && r != ROLE_PERC; break;
        case S_DNB: named = r == ROLE_DRUMS || r == ROLE_BASS || r == ROLE_CHORDS || r == ROLE_LEAD || r == ROLE_PAD; break;
        case S_RNB: named = r != ROLE_ARP && r != ROLE_PERC; break;
        case S_AFRO: named = r != ROLE_PAD && r != ROLE_ARP; break;
        case S_SYNTHWV: named = r != ROLE_COUNTER && r != ROLE_PERC; break;
        default: named = r == ROLE_DRUMS || r == ROLE_BASS || r == ROLE_CHORDS || r == ROLE_LEAD || r == ROLE_ARP; break;
        }
        if (named) roles[n++] = (uint8_t)r;
    }
    return n;
}
static gen_opts_t bandopts(uint32_t st, uint32_t mood, uint32_t key, uint32_t tempo, uint32_t bars)
{
    gen_opts_t o;
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)st; o.mood = (uint8_t)mood; o.key = (uint8_t)key; o.tempo = (uint16_t)tempo; o.bars = (uint16_t)bars;
    o.parts = (uint8_t)band(st, o.role);
    o.work = work; o.work_len = sizeof work;
    return o;
}

/* every note of b sane, each channel sounding; the channels' count */
static uint32_t sane(const uint8_t *b, int n, const char *what, uint32_t want_ch)
{
    piece_view_t v;
    uint32_t ch, bad = 0;
    CHECK(n > 0 && (uint32_t)n <= PIECE_MAX_BYTES, "%s: %d", what, n);
    if (n <= 0) return 0;
    CHECK(piece_check(b, (uint32_t)n) == PE_OK, "%s: piece_check %d", what, piece_check(b, (uint32_t)n));
    if (piece_check(b, (uint32_t)n)) return 0;
    piece_view(b, &v);
    CHECK(v.nch == want_ch, "%s: %u channels of %u parts", what, v.nch, want_ch);
    for (ch = 0; ch < v.nch; ch++) {
        piece_cur_t c;
        piece_note_t nt;
        uint32_t cnt = 0;
        piece_cursor(&v.ch[ch], &c);
        while (piece_next(&c, &nt)) {
            cnt++;
            bad += nt.pitch > 127u || nt.dur < 1u || (nt.vel & 127u) < 1u || nt.tick >= v.len_ticks;
        }
        CHECK(cnt >= 1u, "%s ch %u (role %u): no notes", what, ch, v.ch[ch].role);
    }
    CHECK(!bad, "%s: %u bad notes", what, bad);
    return v.nch;
}

static void t79_3_every_mood_key_length(void)
{
    uint32_t st, m, k, b, songs = 0;
    char what[64];
    for (st = T2M_NSTYLE_T2M; st < gen_nstyles(); st++)
        for (m = 0; m < 2u; m++) {
            for (b = 1; b <= GEN_MAX_BARS; b++) {   /* every length (fewer bars than sections: one a section) */
                gen_opts_t o = bandopts(st, m, b % 12u, gen_style_tempo(st), b);
                uint32_t used = 0;
                int n = gen_song_bars(&o, 7u + b * 131u + st, out, PIECE_MAX_BYTES, &used);
                snprintf(what, sizeof what, "%s mood %u %u bars", gen_style_name(st), m, b);
                sane(out, n, what, o.parts);
                CHECK(used >= gen_style_sections(st) && used <= (b < gen_style_sections(st) ? gen_style_sections(st) : b), "%s: %u bars", what, used);
                songs++;
            }
            for (k = 0; k < 12u; k++) {         /* every key, the style's tempo span's ends, gen_vary's choices */
                uint32_t tempo = k % 3u == 0 ? T2M_STYLE[st].tmin : k % 3u == 1 ? T2M_STYLE[st].tmax : (k % 2u ? GEN_MIN_TEMPO : GEN_MAX_TEMPO);
                gen_opts_t o = bandopts(st, m, k, tempo, 16);
                int n;
                gen_vary(&o, k * 977u + m);
                n = gen_song(&o, k * 977u + m, out, PIECE_MAX_BYTES);
                snprintf(what, sizeof what, "%s mood %u key %u %u BPM", gen_style_name(st), m, k, tempo);
                sane(out, n, what, o.parts);
                songs++;
            }
            {                                   /* (hostile) the densest: 64 bars, 8 parts, then busier: whole, fewer bars */
                gen_opts_t o = mkopts(st, m, 3, gen_style_tempo(st), 64, 1);
                uint32_t used = 0;
                int n = gen_song_bars(&o, 99u + st, out, PIECE_MAX_BYTES, &used);
                snprintf(what, sizeof what, "%s 64 bars 8 parts", gen_style_name(st));
                CHECK(n > 0 && (uint32_t)n <= PIECE_MAX_BYTES && piece_check(out, (uint32_t)n) == PE_OK, "%s: %d", what, n);
                songs++;
            }
        }
    printf("79.3 %u songs of the FM-1's 6 styles, all valid, every part sounding\n", songs);
}

/* a bare piece of nch channels of these roles (sounds 255, no notes): what feel_sounds reads (feel_test's) */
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
        uint32_t kit = roles[i] == ROLE_DRUMS || roles[i] == ROLE_PERC;
        c[0] = roles[i]; c[1] = kit ? 0u : 135u; c[2] = 100; c[3] = 64; c[4] = (uint8_t)(kit ? 9u : i);
        fl_w32(c + 12, PIECE_HDR + nch * PIECE_CHREC);
    }
    feel_seal(b);
}
static uint32_t is_kit_snd(uint32_t s) { return s < sound_count && sounds[s].e->oneshot; }

static void t79_4_palettes_contrast_kits(void)
{
    uint8_t b[256];
    uint32_t st, sl, k, set, s, i, j, total = 0, checked = 0;
    for (st = T2M_NSTYLE_T2M; st < gen_nstyles(); st++) {
        for (sl = 0; sl < FS_N; sl++) {
            uint32_t n = 0;
            for (k = 0; k < FEEL_PER; k++) {
                const feel_snd_t *e = &FEEL_PAL[st][sl][k];
                if (e->id == FEEL_NONE) continue;
                n++; total++;
                CHECK(sound_find(e->e, e->p) == e->id, "%s slot %u: %s %s is %u, not %u", gen_style_name(st), sl, e->e, e->p, sound_find(e->e, e->p), e->id);
                CHECK(cat_of(e->id) == e->cat, "%s: %s in %s, said %u", gen_style_name(st), e->p, CAT_NAME[cat_of(e->id)], e->cat);
                CHECK(is_kit_snd(e->id) == (sl == FS_KIT), "%s slot %u: %s a kit %u", gen_style_name(st), sl, e->p, is_kit_snd(e->id));
            }
            CHECK(n >= 2u, "%s slot %u: %u sounds (at least 2)", gen_style_name(st), sl, n);
        }
        for (set = 0; set < 4u; set++)
            for (s = 0; s < 1500u; s++) {
                bare(b, NSET[set], SETS[set]);
                feel_sounds(b, st, s * 2654435761u + set);
                for (i = 0; i < NSET[set]; i++) {
                    const uint8_t *ci = b + PIECE_HDR + i * PIECE_CHREC;
                    uint32_t kitp = ci[0] == ROLE_DRUMS || ci[0] == ROLE_PERC;
                    CHECK(ci[1] < sound_count && is_kit_snd(ci[1]) == kitp, "%s: ch %u role %u sound %u", gen_style_name(st), i, ci[0], ci[1]);
                    for (j = 0; j < i; j++) {
                        const uint8_t *cj = b + PIECE_HDR + j * PIECE_CHREC;
                        CHECK(ci[1] != cj[1], "%s set %u seed %u: ch %u and %u both %s", gen_style_name(st), set, s, j, i, sound_name(ci[1]));
                        if ((ci[0] == ROLE_LEAD && cj[0] == ROLE_CHORDS) || (ci[0] == ROLE_CHORDS && cj[0] == ROLE_LEAD))
                            CHECK(cat_of(ci[1]) != cat_of(cj[1]), "%s seed %u: LEAD and CHORDS both %s", gen_style_name(st), s, CAT_NAME[cat_of(ci[1])]);
                    }
                    checked++;
                }
            }
    }
    printf("79.4 %u palette sounds of the FM-1's styles, %u parts given sounds, no clash\n", total, checked);
}

static void t79_5_song_arc_knows_their_sections(void)
{
    uint32_t st, i, fills = 0, mine;
    char what[64];
    for (st = T2M_NSTYLE_T2M; st < gen_nstyles(); st++) {
        song_plan_t p;
        piece_view_t v;
        uint32_t ch;
        gen_opts_t o = bandopts(st, gen_style_mood(st), 2, gen_style_tempo(st), 32);
        int n = gen_song(&o, 555u + st, out, PIECE_MAX_BYTES);
        snprintf(what, sizeof what, "%s SONG", gen_style_name(st));
        CHECK(n > 0, "%s: %d", what, n);
        if (n <= 0) continue;
        for (i = 0; i < T2M_STYLE[st].nform; i++) {   /* each section's name, as the piece keeps it (upper case) */
            uint8_t nm[PIECE_SNAME] = {0};
            const char *id = T2M_FORM[T2M_STYLE[st].form0 + i].id;
            uint32_t k;
            for (k = 0; k < PIECE_SNAME && id[k]; k++) nm[k] = (uint8_t)(id[k] >= 'a' && id[k] <= 'z' ? id[k] - 32 : id[k]);
            CHECK(song_kind(nm) != SK_OTHER, "%s: section %s has no kind", gen_style_name(st), id);
        }
        song_plan(out, &p);
        CHECK(p.n == T2M_STYLE[st].nform, "%s: %u sections", what, p.n);
        memcpy(felt, out, (size_t)n);
        feel_apply(felt, st, 555u + st);
        song_arc(felt, felt, 555u + st, PIECE_MAX_BYTES);
        n = (int)pc_u32(felt + 40);
        CHECK(n > 0 && (uint32_t)n <= PIECE_MAX_BYTES && piece_check(felt, (uint32_t)n) == PE_OK, "%s: arced %d", what, n);
        if (piece_check(felt, (uint32_t)n)) continue;
        piece_view(felt, &v);
        for (ch = 0; ch < v.nch; ch++) {        /* the intro: no lead, counter or arp */
            piece_cur_t c;
            piece_note_t nt;
            uint32_t r = v.ch[ch].role;
            piece_cursor(&v.ch[ch], &c);
            while (piece_next(&c, &nt)) {
                uint32_t s = 0;
                while (s + 1u < p.n && nt.tick >= p.start[s + 1u]) s++;
                if (p.kind[s] == SK_INTRO) CHECK(r != ROLE_LEAD && r != ROLE_COUNTER && r != ROLE_ARP, "%s: role %u in the intro", what, r);
            }
        }
        mine = 0;
        for (ch = 0; ch < v.nch && v.ch[ch].role != ROLE_DRUMS; ch++) {}
        for (i = 1; ch < v.nch && i < p.n; i++) {   /* a fill into a chorus: four 16ths, 72 .. 114, on its last beat */
            piece_cur_t c;
            piece_note_t nt;
            uint32_t got = 0;
            if (p.kind[i] != SK_CHORUS || p.kind[i - 1u] == SK_CHORUS) continue;
            piece_cursor(&v.ch[ch], &c);
            while (piece_next(&c, &nt))
                if (nt.tick + PIECE_PPQ >= p.start[i] && nt.tick < p.start[i] && (p.start[i] - nt.tick) % 24u == 0u
                    && (nt.vel & 127u) == 72u + 14u * ((nt.tick + PIECE_PPQ - p.start[i]) / 24u)) got++;
            fills += got >= 3u;                 /* (a 16th on a tick that pitch already plays is not added) */
            mine += got >= 3u;
        }
        CHECK(mine >= 1u || st == S_AMBIENT, "%s: no fill into a chorus", what);   /* (AMBIENT's blooms follow drumless drifts) */
    }
    CHECK(fills >= 5u, "fills into a chorus: %u", fills);
    printf("79.5 the arc knows every section of the FM-1's styles; %u fills into a chorus over 6 SONGs\n", fills);
}

static uint32_t notes_of(const uint8_t *b, uint32_t role)
{
    uint32_t ch, t = 0;
    for (ch = 0; ch < b[5]; ch++) if (b[PIECE_HDR + ch * PIECE_CHREC] == role) t += pc_u32(b + PIECE_HDR + ch * PIECE_CHREC + 8);
    return t;
}
static int same_ch(const uint8_t *a, const uint8_t *b, uint32_t ch)
{
    const uint8_t *ca = a + PIECE_HDR + ch * PIECE_CHREC, *cb = b + PIECE_HDR + ch * PIECE_CHREC;
    uint32_t na = pc_u32(ca + 8), nb = pc_u32(cb + 8);
    return na == nb && !memcmp(a + pc_u32(ca + 12), b + pc_u32(cb + 12), na * PIECE_EV);
}
static int morph_of(const gen_opts_t *o, uint32_t seed, uint32_t bars, int e, uint32_t c, uint32_t g)
{
    gen_opts_t v = *o;
    v.energy = (int8_t)e;
    gen_morph_chords(&v, c);
    v.work = 0; v.work_len = 0;
    return gen_morph(&v, seed, bars, g, "M", mo, GEN_WORK);
}

static void t79_6_morph_works_on_them(void)
{
    uint32_t st, s, k, same = 0, tried = 0, sparse = 0, busy = 0, steps = 0, chd = 0, grn = 0, grd = 0, grt = 0;
    for (st = T2M_NSTYLE_T2M; st < gen_nstyles(); st++)
        for (s = 0; s < 6u; s++) {
            uint32_t seed = 31u + s * 7907u + st, bars = 0, np, ch;
            gen_opts_t o = mkopts(st, gen_style_mood(st), seed % 12u, gen_style_tempo(st), 8, s % 2u);
            int n, m;
            gen_vary(&o, seed);
            n = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
            CHECK(n > 0, "%s: %d", gen_style_name(st), n);
            if (n <= 0) continue;
            memcpy(felt, out, (size_t)n);
            m = morph_of(&o, seed, bars, 0, 0, 0);   /* as composed: the song's very bytes */
            {
                char nm[PIECE_NAME + 1];
                gen_opts_t v = o;
                memcpy(nm, out + 16, PIECE_NAME); nm[PIECE_NAME] = 0;
                v.work = 0; v.work_len = 0;
                m = gen_morph(&v, seed, bars, 0, nm, mo, GEN_WORK);
            }
            tried++;
            same += m == n && !memcmp(mo, felt, (size_t)n);
            m = morph_of(&o, seed, bars, -2, 0, 0);
            CHECK(m > 0 && piece_check(mo, (uint32_t)m) == PE_OK, "%s DENSITY 1: %d", gen_style_name(st), m);
            if (m > 0) sparse += notes_of(mo, ROLE_DRUMS) + notes_of(mo, ROLE_CHORDS) + notes_of(mo, ROLE_LEAD);
            m = morph_of(&o, seed, bars, 2, 0, 0);
            CHECK(m > 0 && piece_check(mo, (uint32_t)m) == PE_OK, "%s DENSITY 5: %d", gen_style_name(st), m);
            if (m > 0) busy += notes_of(mo, ROLE_DRUMS) + notes_of(mo, ROLE_CHORDS) + notes_of(mo, ROLE_LEAD);
            np = gen_morph_nchords(&o);
            CHECK(np >= 3u && np <= 16u, "%s: %u CHORDS steps", gen_style_name(st), np);
            for (k = 1; k < np; k++) {          /* every CHORDS step: valid, the drums note for note */
                m = morph_of(&o, seed, bars, 0, k, 0);
                CHECK(m > 0 && piece_check(mo, (uint32_t)m) == PE_OK && mo[5] == felt[5], "%s CHORDS %u: %d", gen_style_name(st), k + 1u, m);
                if (m <= 0 || mo[5] != felt[5]) continue;
                steps++;
                for (ch = 0; ch < felt[5]; ch++) {
                    uint32_t r = felt[PIECE_HDR + ch * PIECE_CHREC];
                    if (r == ROLE_DRUMS || r == ROLE_PERC) chd += !same_ch(mo, felt, ch);
                }
            }
            for (k = 1; k < GEN_MORPH_GROOVES; k++) {   /* GROOVE 2..8: a new bass, the drums note for note */
                uint32_t nb = 0, dr = 0;
                m = morph_of(&o, seed, bars, 0, 0, k);
                CHECK(m > 0 && piece_check(mo, (uint32_t)m) == PE_OK && mo[5] == felt[5], "%s GROOVE %u: %d", gen_style_name(st), k + 1u, m);
                if (m <= 0 || mo[5] != felt[5]) continue;
                for (ch = 0; ch < felt[5]; ch++) {
                    uint32_t r = felt[PIECE_HDR + ch * PIECE_CHREC];
                    if (r == ROLE_DRUMS || r == ROLE_PERC) dr += !same_ch(mo, felt, ch);
                    if (r == ROLE_BASS) nb += !same_ch(mo, felt, ch);
                }
                grt++; grn += nb > 0; grd += dr;
            }
        }
    printf("79.6 morph: as composed %u / %u; DENSITY 1 / 5 notes %u / %u; %u CHORDS steps, drums changed %u; GROOVE new bass %u / %u, drums changed %u\n",
           same, tried, sparse, busy, steps, chd, grn, grt, grd);
    CHECK(same == tried && tried == 36u, "as composed: %u of %u", same, tried);
    CHECK(sparse < busy, "DENSITY: %u not under %u", sparse, busy);
    CHECK(!chd && !grd, "the drums moved: %u %u", chd, grd);
    CHECK(grn * 10u >= grt * 9u, "GROOVE: a new bass in %u of %u", grn, grt);
}

static void t79_7_same_seed_same_piece_seeds_vary(void)
{
    uint32_t st, s, i, j, distinct = 0, total = 0;
    static uint32_t h[30];
    for (st = T2M_NSTYLE_T2M; st < gen_nstyles(); st++) {
        uint32_t d = 0;
        for (s = 0; s < 30u; s++) {
            gen_opts_t o = mkopts(st, gen_style_mood(st), 5, gen_style_tempo(st), 8, 0);
            int a, b;
            gen_vary(&o, s * 2654435761u);
            memset(work, 0, sizeof work);
            a = gen_song(&o, s * 2654435761u, out, PIECE_MAX_BYTES);
            if (a > 0) memcpy(felt, out, (size_t)a);
            for (i = 0; i < sizeof work; i++) work[i] = (uint8_t)(i * 37u + s);
            memset(out, 0xA5, PIECE_MAX_BYTES);
            b = gen_song(&o, s * 2654435761u, out, PIECE_MAX_BYTES);
            CHECK(a > 0 && a == b && !memcmp(felt, out, (size_t)a), "%s seed %u: %d then %d", gen_style_name(st), s, a, b);
            h[s] = a > 0 ? piece_crc32(out + 48, (uint32_t)a - 52u) : 0;   /* (past the name: "<STYLE> <seed>") */
            for (j = 0; j < s && h[j] != h[s]; j++) {}
            d += j == s;
        }
        CHECK(d >= 27u, "%s: %u of 30 seeds different", gen_style_name(st), d);
        distinct += d; total += 30u;
    }
    printf("79.7 the same seed the same piece; %u of %u seeds different\n", distinct, total);
}

/* the notes of the first channel of a role: tick, pitch (at most cap) */
static uint32_t role_notes(const uint8_t *b, uint32_t role, uint32_t *tick, uint8_t *pitch, uint32_t cap)
{
    piece_view_t v;
    uint32_t ch, n = 0;
    piece_view(b, &v);
    for (ch = 0; ch < v.nch; ch++)
        if (v.ch[ch].role == role) {
            piece_cur_t c;
            piece_note_t nt;
            piece_cursor(&v.ch[ch], &c);
            while (piece_next(&c, &nt) && n < cap) { tick[n] = nt.tick; pitch[n++] = nt.pitch; }
            break;
        }
    return n;
}
static uint32_t TK[8000];
static uint8_t PT[8000];

static void t79_8_each_style_sounds_like_itself(void)
{
    uint32_t s, i, n;
    uint32_t amb = 0, pop = 0, dnb_bars = 0, dnb_back = 0, rnb_on = 0, rnb_rich = 0, afro_bars = 0, afro_bell = 0;
    uint32_t sw_pairs = 0, sw_eighth = 0, chip_pairs = 0, chip_oct = 0;
    CHECK(gen_style_tempo(S_DNB) >= 165u && gen_style_tempo(S_AMBIENT) <= 80u && gen_style_tempo(S_CHIP) >= 140u && gen_style_tempo(S_RNB) <= 95u,
          "tempi %u %u %u %u", gen_style_tempo(S_DNB), gen_style_tempo(S_AMBIENT), gen_style_tempo(S_CHIP), gen_style_tempo(S_RNB));
    CHECK(T2M_STYLE[S_AMBIENT].sys[0] == 3u && T2M_STYLE[S_AFRO].sys[0] == 4u, "AMBIENT lydian, AFRO mixolydian");
    for (s = 0; s < 8u; s++) {
        uint32_t seed = 900u + s * 7919u;
        gen_opts_t o;
        int len;
        /* AMBIENT's drums: far sparser than POP's, the same band, 32 bars */
        o = mkopts(S_AMBIENT, s % 2u, s, gen_style_tempo(S_AMBIENT), 32, 0);
        if ((len = gen_song(&o, seed, out, PIECE_MAX_BYTES)) > 0) amb += role_notes(out, ROLE_DRUMS, TK, PT, 8000);
        o = mkopts(0, s % 2u, s, gen_style_tempo(0), 32, 0);
        if ((len = gen_song(&o, seed, out, PIECE_MAX_BYTES)) > 0) pop += role_notes(out, ROLE_DRUMS, TK, PT, 8000);
        /* DNB: the snare on beats 2 and 4 of the bars it plays */
        o = mkopts(S_DNB, 1, s, gen_style_tempo(S_DNB), 32, 0);
        if ((len = gen_song(&o, seed, out, PIECE_MAX_BYTES)) > 0) {
            uint32_t bar, last = 0xFFFFFFFFu, b2 = 0, b4 = 0;
            n = role_notes(out, ROLE_DRUMS, TK, PT, 8000);
            for (i = 0; i <= n; i++) {
                bar = i < n ? TK[i] / 384u : 0xFFFFFFFEu;
                if (bar != last) { if (last != 0xFFFFFFFFu) { dnb_bars++; dnb_back += b2 && b4; } last = bar; b2 = b4 = 0; }
                if (i < n && PT[i] == 38u) { uint32_t at = TK[i] % 384u; b2 |= at >= 90u && at <= 110u; b4 |= at >= 282u && at <= 302u; }
            }
        }
        /* RNB: chords of four notes or more (sevenths and ninths) */
        o = mkopts(S_RNB, s % 2u, s, gen_style_tempo(S_RNB), 16, 0);
        if ((len = gen_song(&o, seed, out, PIECE_MAX_BYTES)) > 0) {
            n = role_notes(out, ROLE_CHORDS, TK, PT, 8000);
            for (i = 0; i < n; ) {           /* (a chord's notes humanized apart by a tick or two) */
                uint32_t j = i;
                while (j < n && TK[j] <= TK[i] + 3u) j++;
                rnb_on++; rnb_rich += j - i >= 4u;
                i = j;
            }
        }
        /* AFRO: the cowbell's bell pattern in the bars the drums play */
        o = mkopts(S_AFRO, 1, s, gen_style_tempo(S_AFRO), 16, 0);
        if ((len = gen_song(&o, seed, out, PIECE_MAX_BYTES)) > 0) {
            uint32_t bar, last = 0xFFFFFFFFu, bell = 0;
            n = role_notes(out, ROLE_DRUMS, TK, PT, 8000);
            for (i = 0; i <= n; i++) {
                bar = i < n ? TK[i] / 384u : 0xFFFFFFFEu;
                if (bar != last) { if (last != 0xFFFFFFFFu) { afro_bars++; afro_bell += bell >= 3u; } last = bar; bell = 0; }
                if (i < n) bell += PT[i] == 56u;
            }
        }
        /* SYNTHWV: the bass drives in eighths */
        o = mkopts(S_SYNTHWV, 1, s, gen_style_tempo(S_SYNTHWV), 16, 0);
        if ((len = gen_song(&o, seed, out, PIECE_MAX_BYTES)) > 0) {
            n = role_notes(out, ROLE_BASS, TK, PT, 8000);
            for (i = 1; i < n; i++) { sw_pairs++; sw_eighth += TK[i] - TK[i - 1] == 48u; }
        }
        /* CHIP: the bass's dotted eighths (on eighths 0, 3, 6 of the bar) */
        o = mkopts(S_CHIP, 0, s, gen_style_tempo(S_CHIP), 16, 0);
        if ((len = gen_song(&o, seed, out, PIECE_MAX_BYTES)) > 0) {
            n = role_notes(out, ROLE_BASS, TK, PT, 8000);
            for (i = 0; i < n; i++) { uint32_t at = TK[i] % 384u; chip_pairs++; chip_oct += at <= 2u || (at >= 142u && at <= 146u) || (at >= 286u && at <= 290u); }
        }
    }
    printf("79.8 drums AMBIENT %u vs POP %u; DNB backbeat %u / %u bars; RNB 4+ note chords %u / %u; AFRO bell %u / %u bars; "
           "SYNTHWV bass eighths %u / %u; CHIP dotted bass %u / %u\n", amb, pop, dnb_back, dnb_bars, rnb_rich, rnb_on, afro_bell, afro_bars,
           sw_eighth, sw_pairs, chip_oct, chip_pairs);
    CHECK(amb * 3u < pop, "AMBIENT drums not sparse: %u vs %u", amb, pop);
    CHECK(dnb_back * 10u >= dnb_bars * 8u, "DNB backbeat in %u of %u bars", dnb_back, dnb_bars);
    CHECK(rnb_rich * 10u >= rnb_on * 6u, "RNB rich chords %u of %u", rnb_rich, rnb_on);
    CHECK(afro_bell * 10u >= afro_bars * 8u, "AFRO bell in %u of %u bars", afro_bell, afro_bars);
    CHECK(sw_eighth * 10u >= sw_pairs * 7u, "SYNTHWV bass eighths %u of %u", sw_eighth, sw_pairs);
    CHECK(chip_oct * 10u >= chip_pairs * 8u, "CHIP dotted bass %u of %u", chip_oct, chip_pairs);
}

int main(void)
{
    synth_init();
    t79_1_first_12_styles_byte_identical();
    t79_2_old_style_indices_keep_their_meaning();
    t79_3_every_mood_key_length();
    t79_4_palettes_contrast_kits();
    t79_5_song_arc_knows_their_sections();
    t79_6_morph_works_on_them();
    t79_7_same_seed_same_piece_seeds_vary();
    t79_8_each_style_sounds_like_itself();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
