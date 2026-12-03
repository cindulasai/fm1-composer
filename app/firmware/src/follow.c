/* SPDX-License-Identifier: GPL-3.0-only */
/* follow.c (US-84, SPEC decision 113): KEYS FOLLOW's chord, the one sounding now in the piece. The notes of its
 * CHORDS and PAD channels in a window (a 16th, from where each channel plays), weighted by how long each sounds in it
 * (the piece's KEY +-, US-83, added), scored against ten chord shapes on each root: its tones in count, the others
 * against it, a shape's tone not sounding counts a little against it, the lowest note on the root a little for it;
 * the plainer shape wins a tie. A composed song's CHORDS / PAD are gen.c's chord track as played, so the chord read is
 * its chord (follow_test.c: 20 songs against gen.c's own spans). Only the tones that sound are kept: KEYS FOLLOW's
 * white keys then never play a note the chord does not have. Pure: piece.h alone (composer.c, the tests) */

#define FL_WIN 24u                              /* the window: a 16th */
enum { FL_NONE, FL_QUIET, FL_CHORD };           /* fl_infer: no CHORDS / PAD part (the scale); nothing sounding; a chord */
typedef struct { int8_t root; uint8_t shape, n, tone[4]; } fl_chord_t;   /* tones: semitones above the root, sounding */
#define FL_NSHAPE 10u
static const uint8_t FL_SHAPE[FL_NSHAPE][5] = { /* the tone count, then the tones (root, 3rd, 5th, 7th) */
    {3, 0, 4, 7}, {3, 0, 3, 7}, {4, 0, 4, 7, 10}, {4, 0, 3, 7, 10}, {4, 0, 4, 7, 11}, {3, 0, 5, 7}, {3, 0, 2, 7},
    {3, 0, 3, 6}, {4, 0, 3, 6, 10}, {3, 0, 4, 8},
};
static const char *const FL_SUFFIX[FL_NSHAPE] = {"", "m", "7", "m7", "maj7", "sus4", "sus2", "dim", "m7b5", "aug"};
static const char *const FL_ROOT[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/* the chord the CHORDS / PAD channels of v sound from at[ch] (each channel's own tick) for FL_WIN ticks, xp semitones
 * up (the KEY pad); FL_NONE / FL_QUIET leave c as it was */
static uint32_t fl_infer(const piece_view_t *v, const uint32_t *at, int32_t xp, fl_chord_t *c)
{
    uint32_t h[12] = {0}, ch, pc, tot = 0, any = 0, lowp = 255u, r, k, best_r = 0, best_s = 0;
    int64_t best = INT64_MIN;
    for (ch = 0; ch < v->nch && ch < PIECE_MAX_CH; ch++) {
        piece_cur_t cu;
        piece_note_t n;
        uint32_t a, loop = v->ch[ch].steps ? v->ch[ch].steps * (PIECE_PPQ / 4u) : 0u;
        if (v->ch[ch].role != ROLE_CHORDS && v->ch[ch].role != ROLE_PAD) continue;
        any = 1;
        a = at[ch];
        if (loop) a %= loop;
        if (v->len_ticks) a %= v->len_ticks;
        piece_cursor(&v->ch[ch], &cu);
        while (piece_next(&cu, &n)) {
            uint32_t s = n.tick, e = n.tick + n.dur, lo, hi;
            if (s >= a + FL_WIN) break;         /* (in time order: the rest start later) */
            lo = s > a ? s : a;
            hi = e < a + FL_WIN ? e : a + FL_WIN;
            if (hi <= lo) continue;
            pc = (uint32_t)(((int32_t)n.pitch + xp % 12 + 24) % 12);
            h[pc] += hi - lo;
            tot += hi - lo;
            if (n.pitch < lowp) lowp = n.pitch;
        }
    }
    if (!any) return FL_NONE;
    if (!tot) return FL_QUIET;
    lowp = (uint32_t)(((int32_t)lowp + xp % 12 + 24) % 12);
    for (r = 0; r < 12u; r++)
        for (k = 0; k < FL_NSHAPE; k++) {
            uint32_t m = 0, i, miss = 0;
            int64_t sc;
            for (i = 0; i < FL_SHAPE[k][0]; i++) {
                uint32_t p = (r + FL_SHAPE[k][1u + i]) % 12u;
                m |= 1u << p;
                if (!h[p]) miss++;
            }
            sc = 0;
            for (pc = 0; pc < 12u; pc++) sc += (m >> pc & 1u) ? 2 * (int64_t)h[pc] : -3 * (int64_t)h[pc];
            sc -= (int64_t)miss * tot / 4;
            if (lowp == r) sc += tot / 3;
            sc += h[r] / 2;
            if (sc > best) best = sc, best_r = r, best_s = k;   /* (a tie: the plainer, earlier shape) */
        }
    c->root = (int8_t)best_r;
    c->shape = (uint8_t)best_s;
    c->n = 0;
    for (k = 0; k < FL_SHAPE[best_s][0]; k++)   /* (its tones that sound: root, 3rd, 5th, 7th) */
        if (h[(best_r + FL_SHAPE[best_s][1u + k]) % 12u]) c->tone[c->n++] = FL_SHAPE[best_s][1u + k];
    return FL_CHORD;
}

static void fl_name(const fl_chord_t *c, char *b, uint32_t max)   /* "Am7" */
{
    const char *r = FL_ROOT[(uint32_t)c->root % 12u], *s = FL_SUFFIX[c->shape < FL_NSHAPE ? c->shape : 0u];
    uint32_t i = 0;
    while (*r && i + 1u < max) b[i++] = *r++;
    while (*s && i + 1u < max) b[i++] = *s++;
    b[i] = 0;
}
