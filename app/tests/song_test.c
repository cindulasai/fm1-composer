/* SPDX-License-Identifier: GPL-3.0-only */
/* US-76 (decision 103): song.c, SONG's energy arc over a composed song's sections, after gen.c and feel.c.
 * 76.1 gen.c's piece is v26's (120 pieces, one CRC) and the arc keeps the header, the parts, the sections, every kept
 * note's onset and pitch; 76.2 the rules per section on real songs; 76.3 hostile pieces never break (piece_check,
 * nothing at or past the end, 65535-tick gaps, the cap); 76.4 fills into each CHORUS from the drums' own pitches, none
 * without drums, none past the cap; 76.5 one section, no sections table: only the ending; 76.6 the same seed the same
 * piece. US-83 (decision 110) 83.7: song_lift, the last CHORUS on a semitone up, pitched parts only, by style. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "synth.c"
#include "gen.c"
#include "feel.c"
#include "song.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define GEN_V26_CRC 0x03429607u                 /* gen_song's 120 pieces, as v26's gen.c made them (feel_test 74.1) */

static uint8_t work[GEN_WORK], out[PIECE_MAX_BYTES], felt[PIECE_MAX_BYTES + 64], arced[PIECE_MAX_BYTES + 64];
static const uint8_t SETS[4][8] = {
    {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD}, {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC},
    {ROLE_LEAD, ROLE_CHORDS, ROLE_PAD, ROLE_BASS}, {ROLE_LEAD, ROLE_LEAD, ROLE_CHORDS, ROLE_CHORDS, ROLE_BASS, ROLE_DRUMS, ROLE_PERC, ROLE_DRONE}};
static const uint8_t NSET[4] = {4, 8, 4, 8};

static int mksong(uint32_t style, uint32_t seed, uint32_t set, uint32_t bars, uint8_t *buf)
{
    gen_opts_t o;
    uint32_t i;
    memset(&o, 0, sizeof o);
    o.style = (uint8_t)style; o.mood = (uint8_t)gen_style_mood(style); o.key = (uint8_t)(seed % 12u);
    o.tempo = (uint16_t)gen_style_tempo(style); o.bars = (uint16_t)bars; o.parts = NSET[set];
    for (i = 0; i < o.parts; i++) o.role[i] = SETS[set][i];
    o.work = work; o.work_len = sizeof work;
    gen_vary(&o, seed);
    return gen_song(&o, seed, buf, PIECE_MAX_BYTES);
}

typedef struct { uint32_t tick, dur, pitch, vel; } nt_t;
static nt_t NB[PIECE_MAX_CH][6000], NA[PIECE_MAX_CH][6000];
static uint32_t notes(const uint8_t *b, nt_t (*nv)[6000], uint32_t *cnt)
{
    piece_view_t v;
    uint32_t ch;
    piece_view(b, &v);
    for (ch = 0; ch < v.nch; ch++) {
        piece_cur_t c;
        piece_note_t n;
        cnt[ch] = 0;
        piece_cursor(&v.ch[ch], &c);
        while (piece_next(&c, &n) && cnt[ch] < 6000u) {
            nv[ch][cnt[ch]].tick = n.tick; nv[ch][cnt[ch]].dur = n.dur; nv[ch][cnt[ch]].pitch = n.pitch;
            nv[ch][cnt[ch]++].vel = n.vel | (uint32_t)n.slide << 7;
        }
    }
    return v.nch;
}
static uint32_t kind_at(const song_plan_t *p, uint32_t t, uint32_t *s)
{
    uint32_t k = 0;
    while (k + 1u < p->n && t >= p->start[k + 1u]) k++;
    if (s) *s = k;
    return p->kind[k];
}
static int fill_tick(const song_plan_t *p, uint32_t t, uint32_t pitch)   /* where a fill / crash may be */
{
    uint32_t s;
    for (s = 1; s < p->n; s++) {
        if (p->kind[s] != SK_CHORUS || p->kind[s - 1u] == SK_CHORUS) continue;
        if (t + PIECE_PPQ >= p->start[s] && t < p->start[s] && (p->start[s] - t) % (PIECE_PPQ / 4u) == 0u) return 1;
        if (t == p->start[s] && pitch == 49u) return 1;
    }
    return 0;
}

/* the arc's bounds: b before, a after (same bytes but for events / counts / offsets / length / CRC), cap its cap.
 * Returns the notes added (fills). rules: also the rules per section (real songs) */
static uint32_t arc_ok(const uint8_t *b, const uint8_t *a, uint32_t cap, int rules, const char *what)
{
    static uint32_t cb[PIECE_MAX_CH], ca[PIECE_MAX_CH];
    song_plan_t p;
    uint32_t nch, ch, len = pc_u32(b + 12), added = 0, fdrum = PIECE_MAX_CH, la = pc_u32(a + 40), i, j, k;
    CHECK(piece_check(a, la) == PE_OK, "%s: piece_check %d", what, piece_check(a, la));
    if (piece_check(a, la)) return 0;
    CHECK(la <= cap, "%s: %u bytes, the cap %u", what, la, cap);
    CHECK(!memcmp(a, b, 40) && !memcmp(a + 44, b + 44, 4), "%s: header changed", what);
    nch = b[5];
    for (ch = 0; ch < nch; ch++) {
        CHECK(!memcmp(a + PIECE_HDR + ch * PIECE_CHREC, b + PIECE_HDR + ch * PIECE_CHREC, 8), "%s ch %u: its record changed", what, ch);
        if (fdrum == PIECE_MAX_CH && b[PIECE_HDR + ch * PIECE_CHREC] == ROLE_DRUMS) fdrum = ch;
    }
    if (b[4] == 2u) {
        uint32_t o = PIECE_HDR + nch * PIECE_CHREC;
        CHECK(!memcmp(a + o, b + o, 4u + b[o] * PIECE_SECT), "%s: sections changed", what);
    }
    song_plan(b, &p);
    notes(b, NB, cb);
    notes(a, NA, ca);
    for (ch = 0; ch < nch; ch++) {
        const uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC;
        uint32_t role = c[0], drum = c[0] == ROLE_DRUMS || c[0] == ROLE_PERC || c[4] == 9u, lastend = 0, haslast = 0;
        uint32_t kbar = 0xFFFFFFFFu, kt = 0;
        for (i = 0, k = 0; i < ca[ch]; i++) {
            const nt_t *n = &NA[ch][i];
            uint32_t s, kind = kind_at(&p, n->tick, &s);
            for (j = k; j < cb[ch] && (NB[ch][j].tick != n->tick || NB[ch][j].pitch != n->pitch); j++) {}
            CHECK(n->tick < len, "%s ch %u: a note at %u, the end %u", what, ch, n->tick, len);
            CHECK((n->vel & 127u) >= 1u, "%s ch %u: velocity 0", what, ch);
            if (j >= cb[ch]) {                  /* not one of its notes: a fill */
                CHECK(ch == fdrum && fill_tick(&p, n->tick, n->pitch), "%s ch %u: a new note at %u pitch %u", what, ch, n->tick, n->pitch);
                CHECK(n->tick + n->dur <= len, "%s ch %u: a fill past the end", what, ch);
                added++;
                continue;
            }
            k = j + 1u;
            {
                const nt_t *o = &NB[ch][j];
                uint32_t oe = o->tick + o->dur, ne = n->tick + n->dur;
                CHECK((n->vel & 128u) == (o->vel & 128u) || (ch == fdrum && fill_tick(&p, n->tick, n->pitch)), "%s ch %u: SLIDE changed", what, ch);   /* (a fill where a dropped one was) */
                CHECK(ne <= oe || ne <= len, "%s ch %u at %u: ends %u (was %u), past the end %u", what, ch, n->tick, ne, oe, len);
                if (n->tick >= len) continue;
                if (!rules) continue;
                switch (kind) {
                case SK_INTRO:
                    CHECK(role != ROLE_LEAD && role != ROLE_COUNTER && role != ROLE_ARP, "%s ch %u: a %u in the intro", what, ch, role);
                    if (drum) CHECK(n->tick % PIECE_PPQ == 0u, "%s ch %u: an intro drum off the beat at %u", what, ch, n->tick);
                    break;
                case SK_VERSE: CHECK(role != ROLE_COUNTER, "%s ch %u: the counter in a verse", what, ch); break;
                case SK_CHORUS: {
                    uint32_t w = (o->vel & 127u) * 112u / 100u;
                    CHECK((n->vel & 127u) == (w > 127u ? 127u : w), "%s ch %u: chorus velocity %u from %u", what, ch, n->vel & 127u, o->vel & 127u);
                    break;
                }
                case SK_BRIDGE:
                    if (drum) CHECK(n->tick % (2u * PIECE_PPQ) == 0u || (ch == fdrum && fill_tick(&p, n->tick, n->pitch)),   /* (US-79: */
                                    "%s ch %u: a bridge drum at %u", what, ch, n->tick);   /* a fill into a chorus on a dropped hit's tick) */
                    else if (role == ROLE_BASS) {
                        if (n->tick / SONG_BAR != kbar) { kbar = n->tick / SONG_BAR; kt = n->tick; }
                        CHECK(n->tick == kt, "%s ch %u: a second bass onset in bar %u", what, ch, kbar);
                    }
                    break;
                case SK_OUTRO:
                    CHECK((n->vel & 127u) <= (o->vel & 127u), "%s ch %u: louder in the outro", what, ch);
                    if (drum) CHECK(n->tick + SONG_BAR / 2u < (s + 1u < p.n ? p.start[s + 1u] : len), "%s ch %u: a drum at the outro's end", what, ch);
                    break;
                default: break;
                }
                if (!drum && n->tick >= p.start[p.n - 1u]) { haslast = 1; if (ne > lastend) lastend = ne; }
            }
        }
        if (rules && haslast) CHECK(lastend == len, "%s ch %u: its last chord ends at %u, not the end %u", what, ch, lastend, len);
    }
    return added;
}

static void t76_1_gen_unchanged_arc_keeps_the_piece(void)
{
    uint32_t st, s, crc = 0xFFFFFFFFu;
    int n;
    for (st = 0; st < gen_nstyles(); st++)
        for (s = 0; s < 10u; s++) {
            gen_opts_t o;
            uint32_t i;
            memset(&o, 0, sizeof o);           /* (feel_test 74.1's 120: 8 bars, NEW SONG's four or all eight) */
            o.style = (uint8_t)st; o.mood = (uint8_t)gen_style_mood(st); o.key = (uint8_t)((1000u + s * 7919u) % 12u);
            o.tempo = (uint16_t)gen_style_tempo(st); o.bars = 8; o.parts = s % 2u ? 8u : 4u;
            {
                static const uint8_t R8[8] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC};
                for (i = 0; i < o.parts; i++) o.role[i] = R8[i];
            }
            o.work = work; o.work_len = sizeof work;
            gen_vary(&o, 1000u + s * 7919u);
            n = gen_song(&o, 1000u + s * 7919u, out, PIECE_MAX_BYTES);
            CHECK(n > 0, "style %u seed %u: %d", st, s, n);
            if (n <= 0) continue;
            if (st < T2M_NSTYLE_T2M) crc = piece_crc_step(crc, out, (uint32_t)n);   /* (US-79: text2midi's 12; the FM-1's own after, tested too) */
            memcpy(arced, out, (size_t)n);
            song_arc(arced, arced, 1000u + s * 7919u, PIECE_MAX_BYTES);
            arc_ok(out, arced, PIECE_MAX_BYTES, 1, gen_style_name(st));
        }
    printf("76.1 gen_song CRC %08x\n", ~crc);
    CHECK(~crc == GEN_V26_CRC, "gen.c's pieces changed: %08x, v26 %08x", ~crc, GEN_V26_CRC);
}

static void t76_2_rules_per_section_on_real_songs(void)
{
    static const uint8_t BARS[4] = {8, 24, 32, 48};
    uint32_t st, s, set, nb, songs = 0, fills = 0, drops = 0;
    for (st = 0; st < gen_nstyles(); st++)
        for (set = 0; set < 4u; set++)
            for (nb = 0; nb < 4u; nb++)
                for (s = 0; s < 3u; s++) {
                    uint32_t seed = 77u + s * 104729u + st * 13u, la;
                    char what[48];
                    int n = mksong(st, seed, set, BARS[nb], out);
                    if (n <= 0) { CHECK(0, "style %u: %d", st, n); continue; }
                    memcpy(felt, out, (size_t)n);
                    feel_apply(felt, st, seed);
                    memcpy(arced, felt, (size_t)n);
                    song_arc(arced, arced, seed, PIECE_MAX_BYTES);
                    la = pc_u32(arced + 40);
                    snprintf(what, sizeof what, "%s set %u %u bars seed %u", gen_style_name(st), set, BARS[nb], seed);
                    fills += arc_ok(felt, arced, PIECE_MAX_BYTES, 1, what);
                    drops += la < (uint32_t)n;
                    songs++;
                }
    printf("76.2 %u songs, %u fill notes, %u thinner\n", songs, fills, drops);
    CHECK(fills > songs, "fills: %u in %u songs", fills, songs);
    CHECK(drops > songs / 2u, "the arc thinned only %u of %u", drops, songs);
}

/* a hand-made piece: nch channels (roles, src), sections (names, starts), notes from a pattern */
static uint32_t mk(uint8_t *b, uint32_t nch, const uint8_t *roles, uint32_t ns, const char *const *names, const uint32_t *starts,
                   uint32_t len, uint32_t pat, uint32_t seed)
{
    uint32_t o = PIECE_HDR + nch * PIECE_CHREC, ch, k;
    memset(b, 0, PIECE_HDR + PIECE_MAX_CH * PIECE_CHREC);
    memcpy(b, "F1P1", 4); b[4] = ns ? 2 : 1; b[5] = (uint8_t)nch;
    fl_w16(b + 8, 1200); fl_w16(b + 10, PIECE_PPQ); fl_w32(b + 12, len); memcpy(b + 16, "HOSTILE", 7);
    if (ns) {
        b[o] = (uint8_t)ns; b[o + 1] = 1; b[o + 2] = 0; b[o + 3] = 0;
        for (k = 0; k < ns; k++) {
            uint8_t *e = b + o + 4 + k * PIECE_SECT;
            fl_w32(e, starts[k]); memset(e + 4, 0, PIECE_SNAME); memcpy(e + 4, names[k], strlen(names[k]));
        }
        o += 4u + ns * PIECE_SECT;
    }
    for (ch = 0; ch < nch; ch++) {
        uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC;
        uint32_t t = 0, last = 0, n = 0, h = seed * 2654435761u + ch;
        c[0] = roles[ch]; c[1] = 255; c[2] = 100; c[3] = 64; c[4] = roles[ch] == ROLE_DRUMS ? 9 : (uint8_t)ch;
        fl_w32(c + 12, o);
        for (;;) {
            uint32_t d, dur, p;
            h = feel_mix(h + 0x9E3779B9u);
            switch (pat) {
            case 0: d = h % 3u ? 1u : 0u; break;                       /* a note every tick, chords */
            case 1: d = n ? 65535u : 0u; break;                         /* the longest gaps (as rests between) */
            case 2: d = (h >> 8) % 97u; break;                          /* anything */
            default: d = PIECE_PPQ / 4u; break;                         /* 16ths */
            }
            t = last + d;
            if (t >= len) break;
            if (o + PIECE_EV + 4u > PIECE_MAX_BYTES - 64u) break;
            dur = pat == 1 ? 65535u : (h >> 4) % 400u + 1u;
            p = roles[ch] == ROLE_DRUMS ? 36u + (h >> 16) % 14u : 40u + (h >> 16) % 40u;
            if (h % 23u == 0u && pat == 2) { p = PIECE_REST; dur = 1; }
            fl_w16(b + o, t - last); fl_w16(b + o + 2, dur); b[o + 4] = (uint8_t)p;
            b[o + 5] = (uint8_t)((h >> 24) % 127u + 1u) | (h % 5u == 0u ? PIECE_SLIDE : 0u);
            if (p == PIECE_REST) b[o + 5] = 1;
            o += PIECE_EV; n++; last = t;
        }
        fl_w32(c + 8, n);
    }
    fl_w32(b + 40, o + 4u);
    feel_seal(b);
    return o + 4u;
}

static void t76_3_hostile_never_breaks(void)
{
    static const uint8_t R[8] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC};
    static const char *const NM[6] = {"INTRO", "VERSE1", "CHORUS1", "BRIDGE", "CHORUS2", "OUTRO"};
    static const char *const ALL[6] = {"CHORUS1", "CHORUS2", "CHORUS3", "CHORUS4", "CHORUS5", "CHORUS6"};
    uint32_t seed, pat, runs = 0;
    for (seed = 0; seed < 60u; seed++)
        for (pat = 0; pat < 4u; pat++) {
            uint32_t len = pat == 1 ? 5u * 65536u : (seed % 7u + 1u) * 6u * SONG_BAR, st[6], k, n, cap;
            for (k = 0; k < 6u; k++) st[k] = len / 6u * k;
            n = mk(out, seed % 8u + 1u, R, seed % 3u ? 6u : 0u, seed % 5u == 4u ? ALL : NM, st, len, pat, seed);
            CHECK(piece_check(out, n) == PE_OK, "hostile %u/%u: the test piece %d", seed, pat, piece_check(out, n));
            cap = seed % 4u == 0u ? n : seed % 4u == 1u ? n + 6u : PIECE_MAX_BYTES;   /* full; room for one; room */
            memcpy(arced, out, n);
            song_arc(arced, arced, seed, cap);
            arc_ok(out, arced, cap, 0, "hostile");
            runs++;
        }
    printf("76.3 %u hostile pieces\n", runs);
}

static void t76_4_fills_from_the_drums_none_without(void)
{
    static const char *const NM[4] = {"VERSE1", "CHORUS1", "VERSE2", "CHORUS2"};
    uint32_t st[4] = {0, 4u * SONG_BAR, 8u * SONG_BAR, 12u * SONG_BAR}, seed, k, picked[128] = {0}, np = 0;
    uint8_t drums[1] = {ROLE_DRUMS}, pitched[3] = {ROLE_BASS, ROLE_PERC, ROLE_LEAD};
    for (seed = 0; seed < 40u; seed++) {
        uint32_t n = mk(out, 1, drums, 4, NM, st, 16u * SONG_BAR, 3, seed), a, c0, j;
        nt_t *v;
        static uint32_t cnt[PIECE_MAX_CH];
        memcpy(arced, out, n);
        song_arc(arced, arced, seed, PIECE_MAX_BYTES);
        a = arc_ok(out, arced, PIECE_MAX_BYTES, 0, "fills");
        notes(out, NB, cnt); c0 = cnt[0];
        notes(arced, NA, cnt);
        CHECK(cnt[0] >= c0 && a == cnt[0] - c0, "fills: %u added, %u more", a, cnt[0] - c0);
        v = NA[0];
        for (k = 1; k < 4u; k += 2u) {          /* into each CHORUS: 16ths on the beat before, one pitch, crescendo */
            uint32_t p = 255, vel = 0, hits = 0;
            for (j = 0; j < cnt[0]; j++)
                if (v[j].tick >= st[k] - PIECE_PPQ && v[j].tick < st[k] && (v[j].vel & 127u) >= 72u && (v[j].tick - st[k] + PIECE_PPQ) % 24u == 0u) {
                    uint32_t want = 72u + 14u * ((v[j].tick - st[k] + PIECE_PPQ) / 24u);
                    if ((v[j].vel & 127u) == want && (p == 255u || v[j].pitch == p)) { p = v[j].pitch; hits++; if (want > vel) vel = want; }
                }
            CHECK(hits >= 1u, "seed %u: no fill into chorus %u", seed, k);
            if (p != 255u) {                    /* a pitch it played in that bar */
                uint32_t had = 0;
                for (j = 0; j < c0; j++) had |= NB[0][j].pitch == p && NB[0][j].tick >= st[k] - SONG_BAR && NB[0][j].tick < st[k];
                CHECK(had, "seed %u: fill pitch %u not played before", seed, p);
                if (np < 128u) picked[np++] = p;
            }
        }
        n = mk(out, 3, pitched, 4, NM, st, 16u * SONG_BAR, 3, seed);   /* no drums part (PERC is not one): no fill */
        memcpy(arced, out, n);
        song_arc(arced, arced, seed, PIECE_MAX_BYTES);
        CHECK(arc_ok(out, arced, PIECE_MAX_BYTES, 0, "no drums") == 0 && pc_u32(arced + 40) <= n, "a fill without drums");
        n = mk(out, 1, drums, 4, NM, st, 16u * SONG_BAR, 3, seed);   /* full: none */
        memcpy(arced, out, n);
        song_arc(arced, arced, seed, n);
        CHECK(pc_u32(arced + 40) <= n, "grew past its cap");
    }
    {
        uint32_t diff = 0;
        for (k = 1; k < np; k++) diff += picked[k] != picked[0];
        CHECK(diff > 0, "the seed never picks another fill pitch");
    }
    printf("76.4 fills ok\n");
}

static void t76_5_one_section_and_none(void)
{
    static const char *const ONE[1] = {"VERSE1"};
    static const uint8_t R[3] = {ROLE_DRUMS, ROLE_CHORDS, ROLE_LEAD};
    uint32_t st[1] = {0}, tbl, n, len = 2u * SONG_BAR, ch;
    for (tbl = 0; tbl < 2u; tbl++) {
        static uint32_t cnt[PIECE_MAX_CH];
        n = mk(out, 3, R, tbl, ONE, st, len, 3, 5u + tbl);
        memcpy(arced, out, n);
        song_arc(arced, arced, 9, PIECE_MAX_BYTES);
        CHECK(arc_ok(out, arced, PIECE_MAX_BYTES, 0, "one section") == 0, "a fill with no chorus");
        notes(arced, NA, cnt);
        for (ch = 1; ch < 3u; ch++) {           /* its last chord to the end (or past it, as it was) */
            uint32_t j, e = 0xFFFFFFFFu, lt = cnt[ch] ? NA[ch][cnt[ch] - 1u].tick : 0u;
            for (j = 0; j < cnt[ch]; j++) if (NA[ch][j].tick == lt && NA[ch][j].tick + NA[ch][j].dur < e) e = NA[ch][j].tick + NA[ch][j].dur;
            CHECK(cnt[ch] && e >= len, "%s ch %u: its last chord ends %u, before %u", tbl ? "one section" : "no table", ch, e, len);
        }
    }
    printf("76.5 ok\n");
}

static void t76_6_same_seed_same_piece(void)
{
    uint32_t st, same = 0, k;
    for (st = 0; st < gen_nstyles(); st++)
        for (k = 0; k < 4u; k++) {
            int n = mksong(st, 4242u + k, 1, 32, out);
            uint32_t a, b2;
            if (n <= 0) continue;
            memcpy(felt, out, (size_t)n); memcpy(arced, out, (size_t)n);
            song_arc(felt, felt, 4242u + k, PIECE_MAX_BYTES);
            song_arc(arced, arced, 4242u + k, PIECE_MAX_BYTES);
            a = pc_u32(felt + 40); b2 = pc_u32(arced + 40);
            CHECK(a == b2 && !memcmp(felt, arced, a), "%s: two arcs of one seed differ", gen_style_name(st));
            same++;
        }
    printf("76.6 %u same\n", same);
}

/* 83.7 song_lift on real SONGs (18 styles x 2 role sets x 2 seeds, 32 bars): POP ROCK CINEMA RNB SYNTHWV CHIP: every
 * pitched note from the last CHORUS on is one semitone up (127 stays), every other byte as song_arc made it (onsets,
 * lengths, velocities, kits); the other styles, a song with no CHORUS after its first section and a piece with no
 * sections table: byte for byte unchanged; the CRC sealed */
static void t83_7_last_chorus_lifts_a_semitone_by_style(void)
{
    static uint8_t lifted[PIECE_MAX_BYTES + 64];
    static const uint8_t SETS2[2] = {0, 1};
    uint32_t st, k, q, up = 0, same = 0;
    for (st = 0; st < gen_nstyles(); st++)
        for (q = 0; q < 2u; q++)
            for (k = 0; k < 2u; k++) {
                int n = mksong(st, 777u + k * 31u, SETS2[q], 32, out);
                uint32_t len, ch, j, at = 0, lifts = (SONG_LIFTS >> st & 1u) != 0, moved = 0;
                song_plan_t p;
                piece_view_t v;
                if (n <= 0) continue;
                memcpy(arced, out, (size_t)n);
                song_arc(arced, arced, 777u + k, PIECE_MAX_BYTES);
                len = pc_u32(arced + 40);
                memcpy(lifted, arced, len);
                song_lift(lifted, lifted, st);
                CHECK(pc_u32(lifted + 40) == len && piece_check(lifted, len) == PE_OK, "%s: lifted piece broken", gen_style_name(st));
                song_plan(arced, &p);
                for (j = 1; j < p.n; j++) if (p.kind[j] == SK_CHORUS) at = p.start[j];
                piece_view(arced, &v);
                for (ch = 0; ch < v.nch; ch++) {
                    const uint8_t *c = arced + PIECE_HDR + ch * PIECE_CHREC, *a = arced + pc_u32(c + 12), *b = lifted + pc_u32(c + 12);
                    uint32_t t = 0, kit = c[0] == ROLE_DRUMS || c[0] == ROLE_PERC;
                    for (j = 0; j < pc_u32(c + 8); j++) {
                        const uint8_t *ea = a + j * PIECE_EV, *eb = b + j * PIECE_EV;
                        uint32_t want = ea[4];
                        t += pc_u16(ea);
                        if (lifts && at && !kit && t >= at && ea[4] != PIECE_REST && ea[4] < 127u) want = ea[4] + 1u;
                        CHECK(!memcmp(ea, eb, 4) && ea[5] == eb[5] && eb[4] == want, "%s ch %u note %u: %u -> %u, want %u",
                              gen_style_name(st), ch, j, ea[4], eb[4], want);
                        moved += eb[4] != ea[4];
                        if (kit) CHECK(eb[4] == ea[4], "%s: a kit moved", gen_style_name(st));
                    }
                }
                CHECK(!memcmp(arced, lifted, PIECE_HDR + v.nch * PIECE_CHREC), "%s: the header changed", gen_style_name(st));
                if (lifts && at) { CHECK(moved > 0, "%s: nothing lifted", gen_style_name(st)); up++; }
                else { CHECK(!memcmp(arced, lifted, len), "%s: changed but should not lift", gen_style_name(st)); same++; }
            }
    {   /* POP by a plan with no sections table (s a v1 piece): unchanged */
        static uint8_t v1[PIECE_MAX_BYTES + 64];
        int n = mksong(0, 777u, 0, 32, out);
        uint32_t len;
        CHECK(n > 0, "POP song");
        song_arc(out, out, 777u, PIECE_MAX_BYTES);
        len = pc_u32(out + 40);
        memcpy(v1, out, len); v1[4] = 1u;
        memcpy(lifted, out, len);
        song_lift(lifted, v1, 0);
        CHECK(!memcmp(lifted, out, len), "no sections table: lifted");
        song_lift(lifted, out, 99u);
        CHECK(!memcmp(lifted, out, len), "style 99: lifted");
    }
    printf("83.7 %u lifted, %u unchanged\n", up, same);
    CHECK(up >= 20u && same >= 40u, "coverage: %u lifted, %u unchanged", up, same);
}

int main(void)
{
    synth_init();
    t76_1_gen_unchanged_arc_keeps_the_piece();
    t76_2_rules_per_section_on_real_songs();
    t76_3_hostile_never_breaks();
    t76_4_fills_from_the_drums_none_without();
    t76_5_one_section_and_none();
    t76_6_same_seed_same_piece();
    t83_7_last_chorus_lifts_a_semitone_by_style();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
