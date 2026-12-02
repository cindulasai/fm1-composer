/* SPDX-License-Identifier: GPL-3.0-only */
/* US-82 (decision 109): compose around my idea (gen.c gen_opts_t.idea, gen_idea_key).
 * 82.1 no idea: gen.c's pieces unchanged (v26's 120, one CRC; an idea of no notes the same); 82.2 the lead states the
 * idea at the start of its first section, in order, and every part that does not follow the lead (drums, bass, chords,
 * pad, arp, percussion) is note for note the song without it; 82.3 hostile: a bad idea refused, an idea far out of the
 * range transposed in, 32 notes at once, one note; 82.4 the same idea and seed the same piece, MORPH as composed and a
 * new take of the lead keep the idea; 82.5 the key it was played in. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gen.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
#define GEN_V26_CRC 0x03429607u                 /* gen_song's 120 pieces, as v26's gen.c made them (morph_test 77.1) */

static uint8_t work[GEN_WORK], out[PIECE_MAX_BYTES], ref[PIECE_MAX_BYTES], buf[PIECE_MAX_BYTES];
static const uint8_t R8[8] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_COUNTER, ROLE_ARP, ROLE_PERC};

static void opts(gen_opts_t *o, uint32_t st, uint32_t seed, uint32_t parts, uint32_t bars, uint32_t km)
{
    uint32_t i;
    memset(o, 0, sizeof *o);
    o->style = (uint8_t)st; o->mood = (uint8_t)(km & 1u); o->key = (uint8_t)(km / 2u);
    o->tempo = (uint16_t)gen_style_tempo(st); o->bars = (uint16_t)bars; o->parts = (uint8_t)parts;
    for (i = 0; i < parts; i++) o->role[i] = R8[i];
    o->work = work; o->work_len = sizeof work;
    gen_vary(o, seed);
}
/* an idea from "P@S+L ..." in key km */
static void mk(gen_idea_t *d, uint32_t km, const char *s)
{
    memset(d, 0, sizeof *d);
    d->key = (uint8_t)(km / 2u); d->mood = (uint8_t)(km & 1u);
    while (*s && d->n < GEN_IDEA_MAX) {
        gen_inote_t *v = &d->v[d->n++];
        v->pitch = (uint8_t)strtoul(s, (char **)&s, 10);
        if (*s == '@') v->step = (uint8_t)strtoul(s + 1, (char **)&s, 10);
        if (*s == '+') v->len = (uint8_t)strtoul(s + 1, (char **)&s, 10);
        v->vel = 100;
        while (*s == ' ') s++;
    }
}
static int chan_of(const uint8_t *b, uint32_t role)
{
    uint32_t ch;
    for (ch = 0; ch < b[5]; ch++) if (b[PIECE_HDR + ch * PIECE_CHREC] == role) return (int)ch;
    return -1;
}
static int same_ch(const uint8_t *a, const uint8_t *b, uint32_t ch)
{
    const uint8_t *ca = a + PIECE_HDR + ch * PIECE_CHREC, *cb = b + PIECE_HDR + ch * PIECE_CHREC;
    uint32_t na = pc_u32(ca + 8), nb = pc_u32(cb + 8);
    return na == nb && !memcmp(a + pc_u32(ca + 12), b + pc_u32(cb + 12), na * PIECE_EV);
}
/* channel ch's first notes: those in the bar of its first note (tick order, the highest of a tick), pitch classes */
static uint32_t first_bar(const uint8_t *b, uint32_t ch, uint8_t *pc, uint32_t max, uint32_t *lo, uint32_t *hi)
{
    piece_view_t v;
    piece_cur_t c;
    piece_note_t n;
    uint32_t k = 0, bar = 0, have = 0, last = 0xFFFFFFFFu;
    piece_view(b, &v);
    piece_cursor(&v.ch[ch], &c);
    *lo = 127; *hi = 0;
    while (piece_next(&c, &n)) {
        if (n.pitch < *lo) *lo = n.pitch;
        if (n.pitch > *hi) *hi = n.pitch;
        if (!have) { bar = n.tick / (4u * PIECE_PPQ); have = 1; }
        if (n.tick / (4u * PIECE_PPQ) != bar || k >= max) continue;
        if (n.tick == last) { if (n.pitch % 12u != pc[k - 1u]) pc[k - 1u] = (uint8_t)(n.pitch % 12u); continue; }
        pc[k++] = (uint8_t)(n.pitch % 12u);
        last = n.tick;
    }
    return k;
}
/* the pitch classes of the idea's first bar as style st states it (in its own key: by degree into the style's mode) */
static uint32_t want_first(const gen_idea_t *d, uint32_t st, uint8_t *want)
{
    uint32_t i, nw = 0, sys = T2M_STYLE[st].sys[d->mood];
    for (i = 0; i < d->n && d->v[i].step < 16u; i++) {
        int32_t pc = ((int32_t)d->v[i].pitch - d->key + 120) % 12, j;
        for (j = 6; G_ISCALE[d->mood][j] > pc; j--) {}
        want[nw++] = (uint8_t)((d->key + T2M_SYS[sys].steps[j] + pc - G_ISCALE[d->mood][j]) % 12);
    }
    return nw;
}
static int in_order(const uint8_t *got, uint32_t ng, const uint8_t *want, uint32_t nw)   /* want a subsequence of got */
{
    uint32_t i = 0, j = 0;
    for (; i < ng && j < nw; i++) if (got[i] == want[j]) j++;
    return j == nw;
}

static void t82_1_no_idea_gen_unchanged(void)
{
    uint32_t st, s, crc = 0xFFFFFFFFu, crc0 = 0xFFFFFFFFu;
    gen_idea_t none;
    memset(&none, 0, sizeof none);
    for (st = 0; st < T2M_NSTYLE_T2M; st++)
        for (s = 0; s < 10u; s++) {
            gen_opts_t o;
            uint32_t seed = 1000u + s * 7919u;
            int n;
            memset(&o, 0, sizeof o);
            o.style = (uint8_t)st; o.mood = (uint8_t)gen_style_mood(st); o.key = (uint8_t)(seed % 12u);
            o.tempo = (uint16_t)gen_style_tempo(st); o.bars = 8; o.parts = s % 2u ? 8u : 4u;
            memcpy(o.role, R8, o.parts);
            o.work = work; o.work_len = sizeof work;
            gen_vary(&o, seed);
            n = gen_song(&o, seed, out, PIECE_MAX_BYTES);
            if (n > 0) crc = piece_crc_step(crc, out, (uint32_t)n);
            o.idea = &none;                     /* (an idea of no notes: none) */
            n = gen_song(&o, seed, out, PIECE_MAX_BYTES);
            if (n > 0) crc0 = piece_crc_step(crc0, out, (uint32_t)n);
        }
    printf("82.1 gen_song CRC %08x, with an empty idea %08x\n", ~crc, ~crc0);
    CHECK(~crc == GEN_V26_CRC && ~crc0 == GEN_V26_CRC, "gen.c's pieces changed: %08x %08x", ~crc, ~crc0);
}

static void t82_2_the_lead_states_it_the_rest_as_before(void)
{
    static const char *const IDEAS[3] = {"60@0+2 64@2+2 67@4+2 64@6+2 62@10+2 60@12+4",            /* C MAJ */
                                         "69@0+4 72@4+2 76@6+2 74@8+4 72@12+2 71@14+2 69@16+8",   /* A MIN, 2 bars */
                                         "57@0+1 60@1+1 64@2+2 65@6+2 64@8+8"};                   /* A MIN, low */
    static const uint32_t KM[3] = {0, 19, 19};
    uint32_t st, s, k, cases = 0, exact = 0, kept = 0, rest = 0, parts = 0;
    for (st = 0; st < gen_nstyles(); st++)
        for (s = 0; s < 6u; s++)
            for (k = 0; k < 3u; k++) {
                gen_opts_t o;
                gen_idea_t d;
                uint32_t seed = 500u + s * 6151u + k, ch, lo, hi, nw = 0, i, bars = (s % 3u) * 8u + 8u;
                uint8_t got[GEN_IDEA_MAX], want[GEN_IDEA_MAX];
                int n, m, lc;
                mk(&d, KM[k], IDEAS[k]);
                opts(&o, st, seed, s % 2u ? 8u : 4u, bars, KM[k]);
                n = gen_song(&o, seed, ref, PIECE_MAX_BYTES);
                o.idea = &d;
                m = gen_song(&o, seed, out, PIECE_MAX_BYTES);
                CHECK(n > 0 && m > 0 && piece_check(out, (uint32_t)m) == PE_OK, "%s seed %u: %d %d", gen_style_name(st), seed, n, m);
                if (n <= 0 || m <= 0) continue;
                cases++;
                for (ch = 0; ch < out[5]; ch++) {
                    uint32_t r = out[PIECE_HDR + ch * PIECE_CHREC];
                    if (r == ROLE_LEAD || r == ROLE_COUNTER) continue;
                    parts++;
                    rest += same_ch(out, ref, ch);
                }
                lc = chan_of(out, ROLE_LEAD);
                CHECK(lc >= 0, "no lead");
                if (lc < 0) continue;
                nw = want_first(&d, st, want);
                n = (int)first_bar(out, (uint32_t)lc, got, GEN_IDEA_MAX, &lo, &hi);
                exact += in_order(got, (uint32_t)n, want, nw);
                if (getenv("IDEA_DEBUG") && !in_order(got, (uint32_t)n, want, nw)) {
                    printf("%s seed %u idea %u:", gen_style_name(st), seed, k);
                    for (i = 0; i < (uint32_t)n; i++) printf(" %u", got[i]);
                    printf("  want");
                    for (i = 0; i < nw; i++) printf(" %u", want[i]);
                    printf("\n");
                }
                kept += lo >= 24u && hi <= 108u;
            }
    printf("82.2 %u songs: the idea's first bar in order in the lead's first bar %u, in range %u; other parts as before %u / %u\n",
           cases, exact, kept, rest, parts);
    CHECK(cases == gen_nstyles() * 18u, "songs %u", cases);
    CHECK(rest == parts, "a part not following the lead changed: %u / %u", rest, parts);
    CHECK(exact * 10u >= cases * 9u, "the idea stated in too few songs: %u / %u", exact, cases);
    CHECK(kept == cases, "lead out of range");
}

static void t82_3_hostile(void)
{
    gen_opts_t o;
    gen_idea_t d;
    uint32_t i, lo, hi, st;
    uint8_t got[GEN_IDEA_MAX];
    int n, lc;
    static const char *const BAD[] = {"60@32+1", "60@0+0", "60@0+33", "128@0+1", "60@4+1 62@2+1"};
    for (i = 0; i < 5u; i++) {
        mk(&d, 0, BAD[i]);
        opts(&o, 0, 7, 4, 8, 0);
        o.idea = &d;
        CHECK(gen_song(&o, 7, out, PIECE_MAX_BYTES) == GEN_EARG, "bad idea %u accepted", i);
    }
    mk(&d, 0, "60@0+1"); d.key = 12;
    opts(&o, 0, 7, 4, 8, 0); o.idea = &d;
    CHECK(gen_song(&o, 7, out, PIECE_MAX_BYTES) == GEN_EARG, "key 12 accepted");
    mk(&d, 0, "60@0+1"); d.mood = 2; o.idea = &d;
    CHECK(gen_song(&o, 7, out, PIECE_MAX_BYTES) == GEN_EARG, "mood 2 accepted");
    mk(&d, 0, "60@0+1"); d.n = GEN_IDEA_MAX + 1u; o.idea = &d;
    CHECK(gen_song(&o, 7, out, PIECE_MAX_BYTES) == GEN_EARG, "33 notes accepted");
    for (st = 0; st < gen_nstyles(); st++) {    /* far out of range (0 .. 11, 116 .. 127): transposed in; 32 notes; one */
        static const char *const FAR[3] = {"0@0+2 2@2+2 4@4+2 7@6+2 11@8+2", "127@0+2 125@4+2 116@8+8", "69@31+1"};
        uint32_t k, base;
        for (k = 0; k < 4u; k++) {
            if (k < 3u) mk(&d, 0, FAR[k]);
            else {                              /* 32 notes, a 16th each, a jumble of pitches */
                memset(&d, 0, sizeof d);
                for (i = 0; i < GEN_IDEA_MAX; i++) d.v[d.n++] = (gen_inote_t){(uint8_t)(40 + i * 7 % 50), (uint8_t)i, 1, 100};
            }
            opts(&o, st, 99u + k, 4, 16, 0);
            n = gen_song(&o, 99u + k, ref, PIECE_MAX_BYTES);
            o.idea = &d;
            n = gen_song(&o, 99u + k, out, PIECE_MAX_BYTES);
            CHECK(n > 0 && piece_check(out, (uint32_t)n) == PE_OK, "%s far idea %u: %d", gen_style_name(st), k, n);
            if (n <= 0) continue;
            lc = chan_of(out, ROLE_LEAD);
            first_bar(out, (uint32_t)lc, got, GEN_IDEA_MAX, &lo, &hi);
            base = 12u + o.key;
            lo -= base; hi -= base;
            first_bar(ref, (uint32_t)lc, got, GEN_IDEA_MAX, &i, &base);   /* (the lead's range: the song's own notes in it) */
            for (i = 0; i < P.ntr && P.tr[i].role != ROLE_LEAD; i++) {}
            CHECK((int32_t)lo * 100 >= P.tr[i].low && (int32_t)hi * 100 <= P.tr[i].high, "%s idea %u: lead %u..%u outside %d..%d",
                  gen_style_name(st), k, lo, hi, P.tr[i].low, P.tr[i].high);
        }
    }
    printf("82.3 hostile done\n");
}

static void t82_4_same_idea_same_song_morph_and_take_keep_it(void)
{
    uint32_t st, same = 0, morphs = 0, mtried = 0, takes = 0, tstated = 0;
    gen_idea_t d, e;
    mk(&d, 19, "69@0+4 72@4+2 76@6+2 74@8+4 72@12+4");
    mk(&e, 19, "69@0+2 71@2+2 72@4+4 76@8+8");
    for (st = 0; st < gen_nstyles(); st++) {
        gen_opts_t o;
        uint32_t seed = 4242u + st, bars = 0, lo, hi, ng;
        uint8_t got[GEN_IDEA_MAX], want[GEN_IDEA_MAX];
        int a, b, c, lc;
        opts(&o, st, seed, 4, 8, 19);
        o.idea = &d;
        a = gen_song_bars(&o, seed, out, PIECE_MAX_BYTES, &bars);
        o.idea = &e;
        gen_song(&o, seed, buf, PIECE_MAX_BYTES);   /* (another idea between: nothing carried) */
        o.idea = &d;
        b = gen_song(&o, seed, ref, PIECE_MAX_BYTES);
        CHECK(a > 0 && a == b && !memcmp(out, ref, (size_t)a), "%s: one idea, two songs", gen_style_name(st));
        same += a > 0 && a == b && !memcmp(out, ref, (size_t)a);
        {                                       /* MORPH as composed: the song, idea and all */
            gen_opts_t v = o;
            char nm[PIECE_NAME + 1];
            memcpy(nm, out + 16, PIECE_NAME); nm[PIECE_NAME] = 0;
            v.work = 0; v.work_len = 0;
            c = gen_morph(&v, seed, bars, 0, nm, buf, PIECE_MAX_BYTES);
            mtried++;
            morphs += c == a && !memcmp(buf, out, (size_t)a);
        }
        lc = chan_of(out, ROLE_LEAD);           /* a new take of the lead: the idea again, other notes */
        if (lc >= 0) {
            uint32_t nw = want_first(&d, st, want);
            c = gen_part(&o, seed, bars, out + PIECE_HDR + (uint32_t)lc * PIECE_CHREC, 2, buf, PIECE_MAX_BYTES);
            CHECK(c > 0, "%s: take %d", gen_style_name(st), c);
            if (c > 0) {
                ng = first_bar(buf, 0, got, GEN_IDEA_MAX, &lo, &hi);
                takes++;
                tstated += in_order(got, ng, want, nw);
            }
        }
    }
    printf("82.4 same %u / %u, morph as composed %u / %u, takes stating it %u / %u\n", same, gen_nstyles(), morphs, mtried, tstated, takes);
    CHECK(same == gen_nstyles(), "same idea, other song");
    CHECK(morphs == mtried, "morph as composed lost the idea");
    CHECK(tstated * 10u >= takes * 8u, "takes lost the idea: %u / %u", tstated, takes);
}

static void t82_5_the_key_it_was_played_in(void)
{
    gen_idea_t d;
    mk(&d, 0, "60@0+2 62@2+2 64@4+2 67@6+2 64@8+2 60@12+4");
    CHECK(gen_idea_key(&d, 0, 7) == 0, "C D E G E C: %u", gen_idea_key(&d, 0, 7));
    mk(&d, 0, "57@0+2 60@2+2 64@4+2 69@8+4");
    CHECK(gen_idea_key(&d, 0, 0) == 19, "A C E A: %u", gen_idea_key(&d, 0, 0));
    mk(&d, 0, "64@0+2 68@2+2 71@4+4 64@8+4");
    CHECK(gen_idea_key(&d, 0, 0) == 8, "E G# B E: %u", gen_idea_key(&d, 0, 0));
    mk(&d, 0, "62@0+4 65@4+2 69@6+2 70@8+2 69@10+2 62@12+4");   /* D F A Bb A D: D minor */
    CHECK(gen_idea_key(&d, 0, 0) == 5, "D minor line: %u", gen_idea_key(&d, 0, 0));
    mk(&d, 0, "69@0+4");                         /* one A: A major and A minor tie, the key set kept */
    CHECK(gen_idea_key(&d, 0, 19) == 19 && gen_idea_key(&d, 0, 18) == 18, "a tie: %u %u", gen_idea_key(&d, 0, 19), gen_idea_key(&d, 0, 18));
    d.n = 0;
    CHECK(gen_idea_key(&d, 0, 13) == 13 && gen_idea_key(0, 0, 13) == 13, "no notes: the key kept");
    printf("82.5 keys ok\n");
}

int main(void)
{
    t82_1_no_idea_gen_unchanged();
    t82_2_the_lead_states_it_the_rest_as_before();
    t82_3_hostile();
    t82_4_same_idea_same_song_morph_and_take_keep_it();
    t82_5_the_key_it_was_played_in();
    printf("%s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
