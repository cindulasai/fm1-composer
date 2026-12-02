/* SPDX-License-Identifier: GPL-3.0-only */
/* song.c (US-76, decision 103): SONG on NEW SONG. A song composed on the FM-1 that plays through once gets an energy
 * arc over its sections, after gen.c made it and feel.c felt it (gen.c's piece stays text2midi's, byte for byte; LOOP
 * pieces are not touched). gen.c already thins by section (its forms: roles per section, a velocity scale, a drum
 * pattern band, fills / crashes / risers at some edges); this layers what it does not do, by the section's name:
 *   INTRO  (INTRO): lead, counter and arp out; drums on the beats only, softer (x0.8); the rest x0.85
 *   VERSE  (VERSE*, HEAD*, BUILD, RISE, LOOP1, LOOP2; US-79 DRIFT*, CALL*): the counter out (the lead carries it)
 *   CHORUS (CHORUS*, HOOK*, DROP*, CLIMAX, SOLO*, LOOP3; US-79 BLOOM*, ANSWER*): every part x1.12 (a lift)
 *   BRIDGE (BRIDGE, BREAK): drums half time (beats 1 and 3 only, x0.85); the bass held (a bar's first note, to the bar end)
 *   OUTRO  (OUTRO, FADE): every part fades from x1.0 to x0.55; drums out in its last bar (half a bar when 1 bar long)
 *   the end: each pitched part's last chord in the last section rings to the piece's end (the player then lets go
 *   without a hush: player.c pl_ring)
 *   a fill into each CHORUS (one after another section) on the first drums part: four 16ths on the last beat before
 *   it (crescendo 72..114), on a pitch that part plays in that bar (not its lowest, the kick, when it has two; drawn
 *   from the seed), and a crash on the CHORUS's first beat when the kit's crash (49) is played in the song; never a
 *   pitch twice on one tick, only while it fits cap.
 * Removing, shortening, lengthening a last chord to the end and scaling velocities (1..127, SLIDE kept) never break a
 * piece: every onset stays where it was (< the end), every end <= the end, time order kept, gaps over 65535 ticks kept
 * as rests. Pure: the piece's bytes only, RAM 0 (a plan of the sections on the stack).
 * song_lift (US-83, decision 110): the classic pop key change: from the last CHORUS (not the song's first section) to
 * the end, every pitched part one semitone up (kits never; pitches over 127 kept); only for the styles that sing a
 * song form (POP, ROCK, CINEMA, RNB, SYNTHWV, CHIP), not the loop / groove / modal ones (HOUSE, TECHNO, TRAP,
 * BOOMBAP, LOFI, FUNK, JAZZ, REGGAE, BOSSA, AMBIENT, DNB, AFRO). Pitches only: the bytes' layout is unchanged. */
#include <stdint.h>
#include "piece.h"

enum { SK_INTRO, SK_VERSE, SK_CHORUS, SK_BRIDGE, SK_OUTRO, SK_OTHER };
#define SONG_BAR (4u * PIECE_PPQ)
typedef struct { uint32_t n, len, start[PIECE_MAX_SECT + 1]; uint8_t kind[PIECE_MAX_SECT]; } song_plan_t;

static uint32_t sg_u16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t sg_u32(const uint8_t *p) { return sg_u16(p) | sg_u16(p + 2) << 16; }
static void sg_w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void sg_w32(uint8_t *p, uint32_t v) { sg_w16(p, v & 0xFFFFu); sg_w16(p + 2, v >> 16); }
static uint32_t sg_mix(uint32_t h) { h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16; return h; }
static int sg_pre(const uint8_t *nm, const char *p)   /* the name starts with p */
{
    uint32_t k;
    for (k = 0; p[k]; k++) if (k >= PIECE_SNAME || nm[k] != (uint8_t)p[k]) return 0;
    return 1;
}
static uint32_t song_kind(const uint8_t *nm)
{
    if (sg_pre(nm, "INTRO")) return SK_INTRO;
    if (sg_pre(nm, "VERSE") || sg_pre(nm, "HEAD") || sg_pre(nm, "BUILD") || sg_pre(nm, "RISE") || sg_pre(nm, "LOOP1") || sg_pre(nm, "LOOP2")
        || sg_pre(nm, "DRIFT") || sg_pre(nm, "CALL"))   /* (US-79: AMBIENT's, AFRO's) */
        return SK_VERSE;
    if (sg_pre(nm, "CHORUS") || sg_pre(nm, "HOOK") || sg_pre(nm, "DROP") || sg_pre(nm, "CLIMAX") || sg_pre(nm, "SOLO") || sg_pre(nm, "LOOP3")
        || sg_pre(nm, "BLOOM") || sg_pre(nm, "ANSWER"))
        return SK_CHORUS;
    if (sg_pre(nm, "BRIDGE") || sg_pre(nm, "BREAK")) return SK_BRIDGE;
    if (sg_pre(nm, "OUTRO") || sg_pre(nm, "FADE")) return SK_OUTRO;
    return SK_OTHER;
}
/* the sections of s (a piece piece_check passed): no table, one section, no kind (the end still rings) */
static void song_plan(const uint8_t *s, song_plan_t *p)
{
    uint32_t nch = s[5], i;
    const uint8_t *t = s + PIECE_HDR + nch * PIECE_CHREC;
    p->len = sg_u32(s + 12);
    p->n = 1; p->start[0] = 0; p->kind[0] = SK_OTHER;
    if (s[4] == 2u && t[0] >= 1u && t[0] <= PIECE_MAX_SECT) {
        p->n = t[0];
        for (i = 0; i < p->n; i++) { p->start[i] = sg_u32(t + 4 + i * PIECE_SECT); p->kind[i] = (uint8_t)song_kind(t + 8 + i * PIECE_SECT); }
    }
    p->start[p->n] = p->len;
}
static uint32_t sg_drum(const uint8_t *c) { return c[0] == ROLE_DRUMS || c[0] == ROLE_PERC || c[4] == 9u; }

/* b's bytes from..total moved by d (+ grows, - shrinks), the channel table and the length kept right */
static void sg_shift(uint8_t *b, uint32_t ch, uint32_t from, int32_t d)
{
    uint32_t total = sg_u32(b + 40), j, nch = b[5];
    if (d < 0) for (j = from; j < total; j++) b[j + (uint32_t)d] = b[j];
    else for (j = total; j-- > from;) b[j + (uint32_t)d] = b[j];
    for (j = ch + 1u; j < nch; j++) { uint8_t *o = b + PIECE_HDR + j * PIECE_CHREC + 12; sg_w32(o, sg_u32(o) + (uint32_t)d); }
    sg_w32(b + 40, total + (uint32_t)d);
}

/* channel ch by the plan: kept or dropped, velocity, length (above); its last chord in the last section to the end */
static void song_channel(uint8_t *b, uint32_t ch, const song_plan_t *p)
{
    uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC, *ev = b + sg_u32(c + 12);
    uint32_t nev = sg_u32(c + 8), len = p->len < sg_u32(b + 12) ? p->len : sg_u32(b + 12), drum = sg_drum(c), role = c[0];
    uint32_t j, w = 0, t = 0, lastw = 0, s = 0, kbar = 0xFFFFFFFFu, ktick = 0, last = 0xFFFFFFFFu, lastt = 0;
    for (j = 0; j < nev; j++) {
        const uint8_t *e = ev + j * PIECE_EV;
        uint8_t n[PIECE_EV];
        uint32_t keep = 1, sc = 100, dur = sg_u16(e + 2), k, s0, s1, v;
        t += sg_u16(e);
        for (k = 0; k < PIECE_EV; k++) n[k] = e[k];
        while (s + 1u < p->n && t >= p->start[s + 1u]) s++;
        s0 = p->start[s]; s1 = p->start[s + 1u] < len ? p->start[s + 1u] : len;
        if (e[4] == PIECE_REST) keep = 0;
        else if (t < len) {
            switch (p->kind[s]) {
            case SK_INTRO:
                if (role == ROLE_LEAD || role == ROLE_COUNTER || role == ROLE_ARP) keep = 0;
                else if (drum) { keep = t % PIECE_PPQ == 0u; sc = 80; }
                else sc = 85;
                break;
            case SK_VERSE:
                if (role == ROLE_COUNTER) keep = 0;
                break;
            case SK_CHORUS:
                sc = 112;
                break;
            case SK_BRIDGE:
                if (drum) { keep = t % (2u * PIECE_PPQ) == 0u; sc = 85; }
                else if (role == ROLE_BASS) {
                    uint32_t bar = t / SONG_BAR, be = (bar + 1u) * SONG_BAR;
                    if (bar != kbar) { kbar = bar; ktick = t; }
                    keep = t == ktick;
                    if (be > s1) be = s1;
                    if (keep && be > t + dur && be - t <= 65535u) dur = be - t;
                }
                break;
            case SK_OUTRO:
                sc = 100u - 45u * (t - s0) / (s1 > s0 ? s1 - s0 : 1u);
                if (drum && t + (s1 - s0 >= 2u * SONG_BAR ? SONG_BAR : SONG_BAR / 2u) >= s1) keep = 0;
                break;
            default:
                break;
            }
        }
        if (!keep) {                            /* dropped: its time goes to the next, or (that gap would not fit) a rest */
            if (j + 1u >= nev || t - lastw + sg_u16(e + PIECE_EV) <= 65535u) continue;
            n[4] = PIECE_REST; sg_w16(n + 2, 1u); n[5] = 1u;
            keep = 2;
        }
        if (keep == 1) {
            v = (n[5] & 127u) * sc / 100u;
            v = v < 1u ? 1u : v > 127u ? 127u : v;
            n[5] = (uint8_t)(v | (n[5] & PIECE_SLIDE));
            sg_w16(n + 2, dur);
            if (t < len && !drum) { if (t != lastt || last == 0xFFFFFFFFu) last = w; lastt = t; }
        }
        sg_w16(n, t - lastw);
        lastw = t;
        for (k = 0; k < PIECE_EV; k++) ev[w * PIECE_EV + k] = n[k];
        w++;
    }
    if (last != 0xFFFFFFFFu && lastt >= p->start[p->n - 1u] && len - lastt <= 65535u)   /* the last chord rings to the end */
        for (j = last; j < w && (j == last || !sg_u16(ev + j * PIECE_EV)); j++)
            if (ev[j * PIECE_EV + 4] != PIECE_REST && sg_u16(ev + j * PIECE_EV + 2) < len - lastt) sg_w16(ev + j * PIECE_EV + 2, len - lastt);
    if (w < nev) {
        sg_shift(b, ch, sg_u32(c + 12) + nev * PIECE_EV, -(int32_t)((nev - w) * PIECE_EV));
        sg_w32(c + 8, w);
    }
}

/* one note into channel ch at tick t (in pitch order among that tick's), unless one of that pitch starts there or
 * it does not fit cap: 1 added */
static uint32_t song_insert(uint8_t *b, uint32_t ch, uint32_t t, uint32_t pitch, uint32_t dur, uint32_t vel, uint32_t cap)
{
    uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC, *ev = b + sg_u32(c + 12), *e;
    uint32_t nev = sg_u32(c + 8), j, tk = 0, prev = 0;
    if (sg_u32(b + 40) + PIECE_EV > cap) return 0;
    for (j = 0; j < nev; j++) {
        uint32_t at = tk + sg_u16(ev + j * PIECE_EV), pc = ev[j * PIECE_EV + 4];
        if (at == t && pc == pitch) return 0;
        if (at > t || (at == t && pc != PIECE_REST && pc > pitch)) break;
        tk = prev = at;
    }
    for (; j < nev; j++) {                      /* (one of that pitch later on this tick) */
        uint32_t at = tk + sg_u16(ev + j * PIECE_EV);
        if (at != t) break;
        if (ev[j * PIECE_EV + 4] == pitch) return 0;
        tk = at;
    }
    for (j = 0, tk = 0; j < nev; j++) {         /* the place again: before the first later one */
        uint32_t at = tk + sg_u16(ev + j * PIECE_EV), pc = ev[j * PIECE_EV + 4];
        if (at > t || (at == t && pc != PIECE_REST && pc > pitch)) break;
        tk = at;
    }
    prev = tk;
    if (t - prev > 65535u) return 0;
    sg_shift(b, ch, sg_u32(c + 12) + j * PIECE_EV, (int32_t)PIECE_EV);
    e = ev + j * PIECE_EV;
    if (j < nev) sg_w16(e + PIECE_EV, sg_u16(e + PIECE_EV) - (t - prev));
    sg_w16(e, t - prev); sg_w16(e + 2, dur); e[4] = (uint8_t)pitch; e[5] = (uint8_t)vel;
    sg_w32(c + 8, nev + 1u);
    return 1;
}

/* the fill into each CHORUS (above) on the first drums part */
static void song_fills(uint8_t *b, const song_plan_t *p, uint32_t seed, uint32_t cap)
{
    uint32_t nch = b[5], ch, s, k, len = p->len < sg_u32(b + 12) ? p->len : sg_u32(b + 12), crash = 0;
    for (ch = 0; ch < nch; ch++) if (b[PIECE_HDR + ch * PIECE_CHREC] == ROLE_DRUMS) break;
    if (ch >= nch) return;
    {
        const uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC, *ev = b + sg_u32(c + 12);
        for (k = 0; k < sg_u32(c + 8); k++) crash |= ev[k * PIECE_EV + 4] == 49u;
    }
    for (s = 1; s < p->n; s++) {
        const uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC, *ev = b + sg_u32(c + 12);
        uint32_t T = p->start[s], from, tk = 0, lo = 255, np = 0, j, pick, h;
        uint8_t pit[16];
        if (p->kind[s] != SK_CHORUS || p->kind[s - 1u] == SK_CHORUS || T >= len || T < PIECE_PPQ) continue;
        from = T >= SONG_BAR ? T - SONG_BAR : 0u;
        if (from < p->start[s - 1u]) from = p->start[s - 1u];
        for (j = 0; j < sg_u32(c + 8); j++) {   /* the pitches it plays in the bar before */
            uint32_t pc = ev[j * PIECE_EV + 4], q;
            tk += sg_u16(ev + j * PIECE_EV);
            if (tk < from || tk >= T || pc == PIECE_REST) continue;
            for (q = 0; q < np && pit[q] != pc; q++) {}
            if (q == np && np < 16u) pit[np++] = (uint8_t)pc;
            if (pc < lo) lo = pc;
        }
        if (!np) continue;
        h = sg_mix(seed ^ T * 0x9E3779B9u ^ 0xF111u);
        for (j = 0, pick = 255; j < np && pick == 255; j++) {
            uint32_t pc = pit[(h + j) % np];
            if (np == 1u || pc != lo) pick = pc;
        }
        for (k = 0; k < 4u; k++)
            if (T - PIECE_PPQ + k * (PIECE_PPQ / 4u) >= p->start[s - 1u])
                song_insert(b, ch, T - PIECE_PPQ + k * (PIECE_PPQ / 4u), pick, PIECE_PPQ / 8u, 72u + 14u * k, cap);
        if (crash) song_insert(b, ch, T, 49u, len - T < PIECE_PPQ ? len - T : PIECE_PPQ, 110u, cap);
    }
}

#define SONG_LIFTS (1u << 0 | 1u << 1 | 1u << 11 | 1u << 14 | 1u << 16 | 1u << 17)   /* gen.c's styles: POP ROCK CINEMA RNB SYNTHWV CHIP */
/* (after song_arc) the last CHORUS of s on, a semitone up in b, by style; sealed */
static void song_lift(uint8_t *b, const uint8_t *s, uint32_t style)
{
    song_plan_t p;
    uint32_t ch, j, at = 0, len;
    song_plan(s, &p);
    for (j = 1; j < p.n; j++) if (p.kind[j] == SK_CHORUS) at = p.start[j];
    if (style >= 32u || !(SONG_LIFTS >> style & 1u) || !at) return;
    for (ch = 0; ch < b[5] && ch < PIECE_MAX_CH; ch++) {
        uint8_t *c = b + PIECE_HDR + ch * PIECE_CHREC, *ev = b + sg_u32(c + 12);
        uint32_t t = 0;
        if (sg_drum(c)) continue;
        for (j = 0; j < sg_u32(c + 8); j++) {
            uint8_t *e = ev + j * PIECE_EV;
            t += sg_u16(e);
            if (t >= at && e[4] != PIECE_REST && e[4] < 127u) e[4]++;
        }
    }
    len = sg_u32(b + 40);
    sg_w32(b + len - 4u, piece_crc32(b, len - 4u));
}

/* (composer.c: a SONG just composed, or a new take of one of its parts; gen_host "song") the arc on b by the sections
 * of s (b itself, or the song a take is for), sealed; cap: the most b may grow to (fills only) */
static void song_arc(uint8_t *b, const uint8_t *s, uint32_t seed, uint32_t cap)
{
    song_plan_t p;
    uint32_t ch, len;
    if (cap > PIECE_MAX_BYTES) cap = PIECE_MAX_BYTES;
    song_plan(s, &p);
    for (ch = 0; ch < b[5] && ch < PIECE_MAX_CH; ch++) song_channel(b, ch, &p);
    song_fills(b, &p, seed, cap);
    len = sg_u32(b + 40);
    sg_w32(b + len - 4u, piece_crc32(b, len - 4u));
}
