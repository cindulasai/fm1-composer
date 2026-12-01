/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
 * Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant) */
/* COMPOSER (US-80, SPEC decision 107): the FM-1 sings. JIANT's VOICE words (JIANT 0.9.x @ 99faf54: firmware/src/sing.c,
 * the WORDS part of firmware/src/eng_formant.c), as an engine of its own after COMPOSER's others: the voices of
 * eng_formant.c (SLOOP's, the same Felucca formant engine JIANT extended) are not touched, every existing sound renders
 * bit for bit as before. Included by synth.c after eng_formant.c (it reads its fres_coef, fmt_ratio, FMT_FOLOW).
 *
 * What it does (JIANT's): each note a channel starts sings the next syllable of its lyric (a held note holds the
 * vowel; the release sings the syllable's last consonants; a legato note the next syllable too). A syllable is its
 * phonemes in turn, each a target the formants F1..F3 glide to, with the source's three gains: voicing (the glottal
 * pulse), aspiration (noise into the cascade) and frication (band-passed noise into the fourth resonator, tuned to the
 * consonant); the same glottal source and cascade as VOICE render them, with a vibrato on held notes and jitter and
 * shimmer each glottal period. Words: Spanish read by rules, Japanese as romaji, English through the dictionary (a
 * subset of the CMU Pronouncing Dictionary: engines/sing_words.h) and rough letter rules for a word it lacks.
 *
 * COMPOSER's changes, each marked "COMPOSER:": the lyric is the sound's (EDIT 2, WORDS: a lyric of sing_words.h, from
 * assets/sing/lyrics.txt), not a track's typed text nor JIANT's lyric generator (its word banks, themes, templates,
 * scat dice: not ported), so no lyric text in RAM; the English dictionary a plain table of the words those lyrics sing
 * (no Huffman reader, no cache built at boot); the singer's state per channel in its engine pool block (sloop_glue.c
 * eng_claim: zeroed when the sound is picked, so a piece starts its lyrics from their first syllable; no block: the
 * voice ends silent), with each voice's jitter and the noise generator there too (VOICE's formant_nz untouched);
 * POS, THEME and LOOP not played (no sequencer pattern here); JIANT's S-curve glide (glide_sung) not ported: COMPOSER's
 * voice_t has no glide origin; the vibrato still waits while the pitch glides. The rest as JIANT has it. */
#include "sing_words.h"                 /* COMPOSER: tools/gen_sing_words.py (the lyrics, the English words) */

enum { LG_OFF, LG_ES, LG_EN, LG_JA, LG_N };
enum {                                  /* COMPOSER: JIANT's gen_lyrics.py PHONEMES order (its felucca_lyrics.h) */
    PH_SIL, PH_A, PH_E, PH_I, PH_O, PH_U, PH_UJ, PH_IH, PH_EH, PH_AE, PH_AA, PH_AO, PH_UH, PH_AH, PH_ER, PH_AX,
    PH_Y, PH_W, PH_L, PH_RT, PH_RR, PH_RA, PH_M, PH_N, PH_NY, PH_NG, PH_NM, PH_P, PH_T, PH_K, PH_B, PH_D, PH_G,
    PH_F, PH_S, PH_SH, PH_H, PH_X, PH_TH, PH_V, PH_Z, PH_ZH, PH_DH, PH_CH, PH_TS, PH_J, PH_COUNT
};
_Static_assert(PH_COUNT == 46, "sing.c PHON[]: one row a phoneme, in gen_lyrics.py's order");

/* ---- JIANT firmware/src/sing.c lines 59-339 (the phonemes, Spanish and Japanese reading), unchanged ---- */
/* ---------------------------------------------------------------------------------------------- phonemes --- */
/* ---------------------------------------------------------------------------------------------- phonemes --- */
enum { PC_SIL, PC_VOW, PC_GLI, PC_LIQ, PC_TAP, PC_TRL, PC_NAS, PC_PLO, PC_FRI, PC_ASP, PC_AFF };
/* the place of articulation (a sagittal head: the lips, the tongue's tip, blade, body, the velum, the glottis); bit 7
 * rounded lips */
enum { PL_NONE, PL_LAB, PL_LABDEN, PL_DEN, PL_ALV, PL_POST, PL_PAL, PL_VEL, PL_UVU, PL_GLO };
#define PL_RND 0x80u
typedef struct {
    uint16_t f1, f2, f3;         /* formant targets, Hz (adult male; SHIFT moves them); f1 0: the next vowel's (h) */
    uint8_t cls;                 /* PC_* */
    uint8_t av;                  /* voicing, /255 (a plosive's: its voice bar) */
    uint8_t af;                  /* frication (a plosive's: its burst; h: aspiration), /255 */
    uint8_t ff, fbw;             /* the frication's resonance and bandwidth, /50 Hz */
    uint8_t dur;                 /* ms: a consonant's steady part (a plosive's closure) */
    uint8_t bwm;                 /* the formants' bandwidths x /16 (nasals, laterals: wider) */
    uint8_t place;               /* PL_* | PL_RND */
} phon_t;
/* vowels: Spanish / Japanese (Quilis; Japanese u unrounded) and English (Peterson & Barney 1952, Hillenbrand et al.
 * 1995, adult male); consonants after Klatt (1980) and Stevens, Acoustic Phonetics (1998): the loci of F2 (labial
 * ~900, alveolar ~1750, velar ~2000 Hz), the bursts' and fricatives' spectral peaks */
static const phon_t PHON[PH_COUNT] = {
    [PH_SIL] = {0, 0, 0, PC_SIL, 0, 0, 0, 0, 50, 16, PL_NONE},
    [PH_A] = {750, 1300, 2500, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_E] = {480, 1850, 2580, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_I] = {300, 2250, 3000, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_O] = {500, 900, 2450, PC_VOW, 255, 0, 0, 0, 0, 16, PL_RND},
    [PH_U] = {330, 800, 2300, PC_VOW, 255, 0, 0, 0, 0, 16, PL_RND},
    [PH_UJ] = {350, 1250, 2350, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_IH] = {420, 2000, 2600, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_EH] = {580, 1800, 2600, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_AE] = {660, 1720, 2450, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_AA] = {730, 1100, 2450, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_AO] = {580, 860, 2450, PC_VOW, 255, 0, 0, 0, 0, 16, PL_RND},
    [PH_UH] = {450, 1050, 2250, PC_VOW, 255, 0, 0, 0, 0, 16, PL_RND},
    [PH_AH] = {640, 1200, 2450, PC_VOW, 255, 0, 0, 0, 0, 16, PL_NONE},
    [PH_ER] = {480, 1350, 1650, PC_VOW, 255, 0, 0, 0, 0, 16, PL_RND},
    [PH_AX] = {500, 1450, 2450, PC_VOW, 240, 0, 0, 0, 0, 16, PL_NONE},
    [PH_Y] = {270, 2200, 3000, PC_GLI, 230, 0, 0, 0, 40, 16, PL_PAL},
    [PH_W] = {300, 650, 2250, PC_GLI, 230, 0, 0, 0, 40, 16, PL_LAB | PL_RND},
    [PH_L] = {360, 1100, 2700, PC_LIQ, 190, 0, 0, 0, 55, 24, PL_ALV},
    [PH_RT] = {450, 1500, 2450, PC_TAP, 255, 0, 0, 0, 22, 16, PL_ALV},
    [PH_RR] = {450, 1500, 2450, PC_TRL, 255, 0, 0, 0, 80, 16, PL_ALV},
    [PH_RA] = {400, 1100, 1550, PC_LIQ, 220, 0, 0, 0, 60, 20, PL_POST | PL_RND},
    [PH_M] = {260, 1100, 2200, PC_NAS, 150, 0, 0, 0, 65, 40, PL_LAB},
    [PH_N] = {260, 1650, 2600, PC_NAS, 150, 0, 0, 0, 60, 40, PL_ALV},
    [PH_NY] = {260, 2050, 2900, PC_NAS, 150, 0, 0, 0, 65, 40, PL_PAL},
    [PH_NG] = {270, 2200, 2700, PC_NAS, 150, 0, 0, 0, 60, 40, PL_VEL},
    [PH_NM] = {280, 1400, 2500, PC_NAS, 160, 0, 0, 0, 60, 40, PL_UVU},
    [PH_P] = {250, 900, 2200, PC_PLO, 0, 150, 30, 60, 55, 16, PL_LAB},
    [PH_T] = {250, 1750, 2700, PC_PLO, 0, 230, 86, 32, 50, 16, PL_ALV},
    [PH_K] = {250, 1950, 2500, PC_PLO, 0, 230, 46, 16, 55, 16, PL_VEL},
    [PH_B] = {250, 900, 2200, PC_PLO, 50, 80, 30, 60, 40, 16, PL_LAB},
    [PH_D] = {250, 1750, 2700, PC_PLO, 50, 140, 86, 32, 35, 16, PL_ALV},
    [PH_G] = {250, 1950, 2500, PC_PLO, 50, 140, 46, 16, 40, 16, PL_VEL},
    [PH_F] = {300, 1000, 2300, PC_FRI, 0, 50, 140, 80, 80, 16, PL_LABDEN},
    [PH_S] = {300, 1650, 2700, PC_FRI, 0, 78, 116, 32, 85, 16, PL_ALV},
    [PH_SH] = {300, 1900, 2500, PC_FRI, 0, 217, 54, 12, 90, 16, PL_POST | PL_RND},
    [PH_H] = {0, 0, 0, PC_ASP, 0, 150, 0, 0, 60, 16, PL_GLO},
    [PH_X] = {300, 1300, 2400, PC_FRI, 0, 84, 32, 16, 75, 16, PL_VEL},
    [PH_TH] = {300, 1400, 2600, PC_FRI, 0, 34, 130, 90, 70, 16, PL_DEN},
    [PH_V] = {300, 1000, 2300, PC_FRI, 140, 34, 140, 80, 60, 16, PL_LABDEN},
    [PH_Z] = {300, 1650, 2700, PC_FRI, 140, 60, 116, 32, 70, 16, PL_ALV},
    [PH_ZH] = {300, 1900, 2500, PC_FRI, 140, 170, 54, 12, 70, 16, PL_POST | PL_RND},
    [PH_DH] = {300, 1400, 2600, PC_FRI, 160, 20, 130, 90, 50, 16, PL_DEN},
    [PH_CH] = {250, 1900, 2500, PC_AFF, 0, 0, 0, 0, 45, 16, PL_POST | PL_RND},
    [PH_TS] = {250, 1750, 2700, PC_AFF, 0, 0, 0, 0, 40, 16, PL_ALV},
    [PH_J] = {250, 1900, 2500, PC_AFF, 50, 0, 0, 0, 35, 16, PL_POST | PL_RND},
};
/* (0.9.8) the fricatives' noise band-passed (formant_word_render: 1 - z^-2 into F4, ~+5 dB at their peaks) and their gains
 * halved (sy_tick), then af set for softer, more natural sibilants: s z ~5 dB under 0.9.7's (s ~-16 .. -20 dB of the vowel, ~6
 * kHz), sh zh ~2 dB; f th v dh and the jota as before against s (f, th weak: ~5 dB under s) */
static int ph_vowel(uint32_t c) { return c < PH_COUNT && PHON[c].cls == PC_VOW; }
/* an affricate's fricative */
static uint32_t ph_fric(uint32_t c) { return c == PH_CH ? PH_SH : c == PH_TS ? PH_S : PH_ZH; }
static int ph_sonorant(uint32_t c)
{
    uint32_t k = c < PH_COUNT ? PHON[c].cls : PC_SIL;
    return k == PC_VOW || k == PC_GLI || k == PC_LIQ || k == PC_NAS;
}
#define SYB 0x40u                /* a phoneme byte: the first of a syllable */

/* ----------------------------------------------------------------------------------- reading the words --- */
#define SW_MAX 32u               /* a word's phonemes, at most */
enum { TK_C, TK_S, TK_W };       /* a token: a consonant, a strong vowel (a e o), a weak one (i u) */
static int sy_isv(int c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u'; }

/* Spanish letters -> tokens (tools/gen_lyrics.py es_tokens: the same) */
static uint32_t sy_es_tok(const char *w, uint32_t n, uint8_t *tc, uint8_t *tk)
{
    uint32_t i, m = 0;
    for (i = 0; i < n && m + 2u <= SW_MAX; i++) {
        int c = w[i], nx = i + 1u < n ? w[i + 1u] : 0, nx2 = i + 2u < n ? w[i + 2u] : 0;
        uint32_t code = 0xFFu, kind = TK_C;
        switch (c) {
        case 'a': code = PH_A; kind = TK_S; break;
        case 'e': code = PH_E; kind = TK_S; break;
        case 'o': code = PH_O; kind = TK_S; break;
        case 'i': code = PH_I; kind = TK_W; break;
        case 'u': code = PH_U; kind = TK_W; break;
        case 'y':
            if (sy_isv(nx)) code = PH_Y;
            else { code = PH_I; kind = TK_W; }
            break;
        case 'c':
            if (nx == 'h') { code = PH_CH; i++; }
            else code = nx == 'e' || nx == 'i' ? PH_S : PH_K;
            break;
        case 'q': code = PH_K; if (nx == 'u') i++; break;
        case 'g':
            if (nx == 'e' || nx == 'i') code = PH_X;
            else { code = PH_G; if (nx == 'u' && (nx2 == 'e' || nx2 == 'i')) i++; }
            break;
        case 'j': code = PH_X; break;
        case 'x': tc[m] = PH_K; tk[m++] = TK_C; code = PH_S; break;
        case 'z': case 's': code = PH_S; break;
        case 'v': case 'b': code = PH_B; break;
        case 'd': code = PH_D; break;
        case 'f': code = PH_F; break;
        case 'k': code = PH_K; break;
        case 'p': code = PH_P; break;
        case 't': code = PH_T; break;
        case 'm': code = PH_M; break;
        case 'w': code = PH_W; break;
        case 'l':
            if (nx == 'l') { code = PH_Y; i++; }
            else code = PH_L;
            break;
        case 'n':
            if (nx == 'y' && sy_isv(nx2)) { code = PH_NY; i++; }
            else code = PH_N;
            break;
        case 'r':
            if (nx == 'r') { code = PH_RR; i++; }
            else code = !m || tc[m - 1u] == PH_N || tc[m - 1u] == PH_L || tc[m - 1u] == PH_S ? PH_RR : PH_RT;
            break;
        default: break;                                  /* h, the rest: silent */
        }
        if (code != 0xFFu) {
            tc[m] = (uint8_t)code;
            tk[m++] = (uint8_t)kind;
        }
    }
    return m;
}
static int sy_es_cl(uint32_t a, uint32_t b)              /* an onset cluster: p b f k g t d + l r (not dl) */
{
    return (a == PH_P || a == PH_B || a == PH_F || a == PH_K || a == PH_G || a == PH_T || a == PH_D) &&
           (b == PH_L || b == PH_RT) && !(a == PH_D && b == PH_L);
}
/* tokens -> the word's phonemes with their syllables (gen_lyrics.py syllabify): the vowel groups (split between two
 * strong vowels) are the syllables; a group's nucleus its first strong vowel, else its last; the weak ones before it
 * glides (y w), after it offglides; between two groups one consonant goes to the next, two too when a cluster, else
 * they split (more: the last two or one to the next). Returns the phonemes, *ns the syllables (0: no vowel) */
static uint32_t sy_syl(uint8_t *tc, const uint8_t *tk, uint32_t m, uint8_t *out, uint32_t *ns)
{
    uint8_t st[SW_MAX];
    uint32_t i = 0, g = 0, pa = 0, k;
    for (k = 0; k < m; k++)
        st[k] = 0;
    while (i < m) {
        uint32_t j, nu;
        if (tk[i] == TK_C) {
            i++;
            continue;
        }
        for (j = i + 1u; j < m && tk[j] != TK_C && !(tk[j] == TK_S && tk[j - 1u] == TK_S); j++)
            ;
        for (nu = i; nu < j && tk[nu] != TK_S; nu++)
            ;
        if (nu == j)
            nu = j - 1u;
        for (k = i; k < nu; k++)
            tc[k] = tc[k] == PH_I ? PH_Y : PH_W;
        if (g) {
            uint32_t c = i - pa;
            if (!c) st[i] = 1;
            else if (c == 1u) st[pa] = 1;
            else if (c == 2u) st[sy_es_cl(tc[pa], tc[pa + 1u]) ? pa : pa + 1u] = 1;
            else st[sy_es_cl(tc[i - 2u], tc[i - 1u]) ? i - 2u : i - 1u] = 1;
        }
        g++;
        pa = j;
        i = j;
    }
    *ns = g;
    if (!g)
        return 0;
    st[0] = 1;
    for (k = 0; k < m; k++)
        out[k] = (uint8_t)(tc[k] | (st[k] ? SYB : 0u));
    return m;
}

/* Japanese romaji -> morae (gen_lyrics.py ja_nmora counts the same) */
static uint32_t sy_ja(const char *w, uint32_t n, uint8_t *out, uint32_t *ns)
{
    uint32_t i = 0, m = 0, k = 0, gem = 0, lastv = PH_A;
    static const uint8_t JV[5] = {PH_A, PH_I, PH_UJ, PH_E, PH_O};   /* a i u e o */
#define JA_V(c) ((c) == 'a' ? 0 : (c) == 'i' ? 1 : (c) == 'u' ? 2 : (c) == 'e' ? 3 : (c) == 'o' ? 4 : -1)
#define JA_PUT(c, s) do { if (m < SW_MAX) out[m++] = (uint8_t)((c) | ((s) ? SYB : 0u)); } while (0)
    while (i < n) {
        int c = w[i], nx = i + 1u < n ? w[i + 1u] : 0, nx2 = i + 2u < n ? w[i + 2u] : 0;
        if (JA_V(c) >= 0) {                                /* a vowel */
            if (gem) JA_PUT(PH_SIL, 1);
            lastv = c == 'u' && lastv == PH_O && k ? PH_O : JV[JA_V(c)];   /* (ou: a long o, sung o-o) */
            JA_PUT(lastv, !gem);
            gem = 0;
            k++;
            i++;
        } else if (c == '-') {                             /* the vowel again */
            JA_PUT(lastv, 1);
            k++;
            i++;
        } else if (c == 'n' && JA_V(nx) < 0 && nx != 'y') {   /* the moraic n */
            JA_PUT(PH_NM, 1);
            k++;
            i += (nx == 'n' || nx == '\'') && JA_V(nx2) < 0 ? 2u : 1u;
        } else if ((c == nx && c >= 'a' && c <= 'z') || (c == 't' && nx == 'c')) {   /* a doubled consonant */
            gem = 1;
            i++;
        } else if (c < 'a' || c > 'z') {                   /* (an apostrophe, ..) */
            i++;
        } else {                                           /* a consonant (+ y) + a vowel */
            uint32_t j = i, on = 0xFFu, pal = 0, v;
            int vv;
            switch (c) {
            case 's': on = nx == 'h' ? PH_SH : PH_S; break;
            case 'c': on = nx == 'h' ? PH_CH : PH_K; break;
            case 't': on = nx == 's' ? PH_TS : PH_T; break;
            case 'k': on = PH_K; break;
            case 'n': on = PH_N; break;
            case 'h': on = PH_H; break;
            case 'f': on = PH_F; break;
            case 'm': on = PH_M; break;
            case 'y': on = PH_Y; break;
            case 'r': case 'l': on = PH_RT; break;
            case 'w': on = PH_W; break;
            case 'g': on = PH_G; break;
            case 'z': on = PH_Z; break;
            case 'j': on = PH_J; break;
            case 'd': on = PH_D; break;
            case 'b': on = PH_B; break;
            case 'p': on = PH_P; break;
            case 'v': on = PH_V; break;
            default: on = PH_K; break;
            }
            while (j < n && JA_V(w[j]) < 0 && w[j] != '-') {
                if (j > i && w[j] == 'y')
                    pal = 1;
                j++;
            }
            vv = j < n ? JA_V(w[j]) : -1;
            v = vv >= 0 ? JV[vv] : PH_UJ;                  /* (a consonant alone: sung with u) */
            if (on == PH_S && vv == 1) on = PH_SH;         /* si -> shi, ti -> chi, tu -> tsu, hu -> fu, zi di -> ji, */
            else if (on == PH_T && vv == 1) on = PH_CH;    /* du -> zu */
            else if (on == PH_T && vv == 2) on = PH_TS;
            else if (on == PH_H && vv == 2) on = PH_F;
            else if ((on == PH_Z || on == PH_D) && vv == 1) on = PH_J;
            else if (on == PH_D && vv == 2) on = PH_Z;
            if (on == PH_SH || on == PH_CH || on == PH_J)
                pal = 0;                                   /* (sha cha ja: palatal already) */
            {
                uint8_t mo[4];
                uint32_t nm = 0, q;
                if (gem) mo[nm++] = PH_SIL;
                if (!(on == PH_W && vv == 4))              /* (wo: o) */
                    mo[nm++] = (uint8_t)on;
                if (pal) mo[nm++] = PH_Y;
                mo[nm++] = (uint8_t)(lastv = v);
                for (q = 0; q < nm; q++)
                    JA_PUT(mo[q], !q);
            }
            gem = 0;
            k++;
            i = vv >= 0 ? j + 1u : j;
        }
    }
#undef JA_V
#undef JA_PUT
    *ns = k;
    return m;
}
/* ---- end of JIANT's lines 59-339 ---- */

/* COMPOSER: English through sing_words.h's table (the words the lyrics sing), not JIANT's Huffman-coded dictionary:
 * key's phonemes (SYB | code) into out (SW_MAX): how many, 0 = not there (as JIANT's sy_en_find) */
static uint32_t sy_en_find(const char *key, uint32_t kn, uint8_t *out)
{
    uint32_t k, i;
    for (k = 0; k < SING_EN_N; k++) {
        const char *w = SING_EN[k].w;
        for (i = 0; i < kn && w[i] == key[i]; i++)
            ;
        if (i == kn && !w[i]) {
            for (i = 0; i < SING_EN[k].n && i < SW_MAX; i++)
                out[i] = SING_EN[k].ph[i];
            return i;
        }
    }
    return 0;
}

/* ---- JIANT firmware/src/sing.c lines 433-525 (English letter rules, a word's phonemes), unchanged ---- */
/* a word the dictionary lacks: rough letter rules, then the syllables as Spanish's (vowel groups) */
static uint32_t sy_en_rules(const char *w, uint32_t n, uint8_t *tc, uint8_t *tk)
{
    uint32_t i, m = 0, magic = 0xFFu;
#define EN_T(c, k) do { if (m < SW_MAX) { tc[m] = (uint8_t)(c); tk[m++] = (uint8_t)(k); } } while (0)
    if (n >= 3u && w[n - 1u] == 'e' && !sy_isv(w[n - 2u]) && sy_isv(w[n - 3u]))
        magic = n - 3u;                                  /* a silent e: the vowel before says its name */
    for (i = 0; i < n; i++) {
        int c = w[i], nx = i + 1u < n ? w[i + 1u] : 0, nx2 = i + 2u < n ? w[i + 2u] : 0;
        if (i == n - 1u && c == 'e' && n > 2u) break;    /* (a final e: silent) */
        if (sy_isv(c) || c == 'y') {
            if (c == 'y' && (i == 0u || sy_isv(nx))) { EN_T(PH_Y, TK_C); continue; }
            if (c == 'y') { EN_T(i == n - 1u ? PH_I : PH_IH, TK_S); continue; }
            if (i == magic) {
                if (c == 'a') { EN_T(PH_E, TK_S); EN_T(PH_IH, TK_W); }
                else if (c == 'i') { EN_T(PH_AA, TK_S); EN_T(PH_IH, TK_W); }
                else if (c == 'o') { EN_T(PH_O, TK_S); EN_T(PH_UH, TK_W); }
                else if (c == 'u') EN_T(PH_U, TK_S);
                else EN_T(PH_I, TK_S);
                continue;
            }
            if ((c == 'e' && (nx == 'e' || nx == 'a')) ) { EN_T(PH_I, TK_S); i++; continue; }
            if (c == 'o' && nx == 'o') { EN_T(PH_U, TK_S); i++; continue; }
            if (c == 'o' && (nx == 'u' || nx == 'w')) { EN_T(PH_AA, TK_S); EN_T(PH_UH, TK_W); i++; continue; }
            if (c == 'a' && (nx == 'i' || nx == 'y')) { EN_T(PH_E, TK_S); EN_T(PH_IH, TK_W); i++; continue; }
            if (c == 'o' && nx == 'a') { EN_T(PH_O, TK_S); EN_T(PH_UH, TK_W); i++; continue; }
            if (c == 'o' && (nx == 'i' || nx == 'y')) { EN_T(PH_AO, TK_S); EN_T(PH_IH, TK_W); i++; continue; }
            if (c == 'a' && (nx == 'u' || nx == 'w')) { EN_T(PH_AO, TK_S); i++; continue; }
            if (c == 'i' && nx == 'g' && nx2 == 'h') { EN_T(PH_AA, TK_S); EN_T(PH_IH, TK_W); i += 2u; continue; }
            EN_T(c == 'a' ? PH_AE : c == 'e' ? PH_EH : c == 'i' ? PH_IH : c == 'o' ? PH_AA : PH_AH, TK_S);
            continue;
        }
        if (c == 't' && nx == 'h') { EN_T(PH_TH, TK_C); i++; continue; }
        if (c == 's' && nx == 'h') { EN_T(PH_SH, TK_C); i++; continue; }
        if (c == 'c' && nx == 'h') { EN_T(PH_CH, TK_C); i++; continue; }
        if (c == 'p' && nx == 'h') { EN_T(PH_F, TK_C); i++; continue; }
        if (c == 'w' && nx == 'h') { EN_T(PH_W, TK_C); i++; continue; }
        if (c == 'c' && nx == 'k') { EN_T(PH_K, TK_C); i++; continue; }
        if (c == 'q' && nx == 'u') { EN_T(PH_K, TK_C); EN_T(PH_W, TK_C); i++; continue; }
        if (c == 'k' && nx == 'n' && !i) continue;
        if (c == 'w' && nx == 'r') continue;
        if (c == 'g' && nx == 'h') { i++; continue; }
        if (c == 'n' && nx == 'g' && !sy_isv(nx2)) { EN_T(PH_NG, TK_C); i++; continue; }
        switch (c) {
        case 'b': EN_T(PH_B, TK_C); break;
        case 'c': EN_T(nx == 'e' || nx == 'i' || nx == 'y' ? PH_S : PH_K, TK_C); break;
        case 'd': EN_T(PH_D, TK_C); break;
        case 'f': EN_T(PH_F, TK_C); break;
        case 'g': EN_T(PH_G, TK_C); break;
        case 'h': if (sy_isv(nx)) EN_T(PH_H, TK_C); break;
        case 'j': EN_T(PH_J, TK_C); break;
        case 'k': EN_T(PH_K, TK_C); break;
        case 'l': if (nx != 'l') EN_T(PH_L, TK_C); break;
        case 'm': EN_T(PH_M, TK_C); break;
        case 'n': EN_T(PH_N, TK_C); break;
        case 'p': EN_T(PH_P, TK_C); break;
        case 'r': EN_T(PH_RA, TK_C); break;
        case 's': EN_T(i && sy_isv(w[i - 1u]) && sy_isv(nx) ? PH_Z : PH_S, TK_C); break;
        case 't': EN_T(PH_T, TK_C); break;
        case 'v': EN_T(PH_V, TK_C); break;
        case 'w': EN_T(PH_W, TK_C); break;
        case 'x': EN_T(PH_K, TK_C); EN_T(PH_S, TK_C); break;
        case 'z': EN_T(PH_Z, TK_C); break;
        default: break;
        }
    }
#undef EN_T
    return m;
}

/* word w (lower case letters, n) in lang -> out (SW_MAX), its phonemes; *ns its syllables (0: none, a word to skip) */
static uint32_t sy_word(uint32_t lang, const char *w, uint32_t n, uint8_t *out, uint32_t *ns)
{
    uint8_t tc[SW_MAX], tk[SW_MAX];
    uint32_t m;
    *ns = 0;
    if (!n)
        return 0;
    if (lang == LG_JA)
        return sy_ja(w, n, out, ns);
    if (lang == LG_EN) {
        uint32_t len = sy_en_find(w, n, out), i;
        if (len) {
            for (i = 0; i < len; i++)
                *ns += (out[i] & SYB) != 0u;
            return len;
        }
        m = sy_en_rules(w, n, tc, tk);
    } else {
        m = sy_es_tok(w, n, tc, tk);
    }
    return sy_syl(tc, tk, m, out, ns);
}

/* ---- end of JIANT's lines 433-525 ---- */

/* the word w (text) to lower case letters for sy_word: '_' and apostrophes dropped (JIANT sing.c sy_norm, unchanged) */
static uint32_t sy_norm(const char *s, uint32_t n, char *d, uint32_t max)
{
    uint32_t i, m = 0;
    for (i = 0; i < n && s[i] && m + 1u < max; i++) {
        int c = s[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c >= 'a' && c <= 'z') d[m++] = (char)c;
    }
    d[m] = 0;
    return m;
}

/* ------------------------------------------------------------------------------------- the singer state --- */
/* (JIANT sing.c's sing_t, sing_x_t, sw_t; COMPOSER: the generator's, POS's, LOOP's and the UI's fields dropped; all
 * of a channel's in its pool block, sg_part_t) */
#define SY_N 16u                 /* a syllable's phonemes with the last one's coda carried */
typedef struct {
    uint8_t lyr, on, pend, gated, mono;   /* COMPOSER: the lyric (WORDS), started; a note began; a key held; the mono note */
    uint8_t to, tl;              /* the word's place and length in the lyric */
    uint8_t wsy, wns, mel;       /* the word's next syllable, its syllables; a "-" (hold the vowel) */
    uint16_t nsy;                /* syllables sung since the start */
    uint8_t ph[SY_N], np, nu, cd;   /* the syllable: [the last one's coda] onset, its nucleus, its coda */
    uint8_t i, st, cdon, fast;   /* the phoneme sounding, its stage; the coda asked (released); the carried coda's end */
    uint16_t tb;                 /* blocks left of the phoneme (0: held) */
    int16_t f[3], ff, fb, bm;    /* as it sounds: F1 F2 F3, the frication's resonance and bandwidth (Hz), bandwidths x/16 */
    int16_t gv, ga, gf;          /* voicing, aspiration, frication, Q15: the block's end .. */
    int16_t pv, pa, pf;          /* .. its start (sing_render ramps across) */
    uint8_t live;                /* the articulation has started (from rest: the formants at the first target) */
    char w[20];                  /* the word */
} sing_t;
typedef struct {                 /* the formants' first smoothing stage, blocks since the syllable began, the vibrato */
    int16_t fq[3];
    uint16_t vb, vph;
} sing_x_t;
typedef struct {                 /* the word's phonemes as sy_word_next read them: n, ns, then them */
    uint8_t wok, wlang, wn, wnsy;
    uint8_t wph[SW_MAX];
} sw_t;
typedef struct {                 /* COMPOSER: a channel's singer, its pool block */
    sing_t s;
    sing_x_t x;
    sw_t w;
    int8_t vjit[NVOICE];         /* each voice's glottal period under way: its jitter (JIANT: voice_t vjit) */
    int32_t nz;                  /* the noise (JIANT: VOICE's formant_nz) */
} sg_part_t;

static uint32_t sing_phon(const sing_t *s) { return s->i < s->np ? s->ph[s->i] : PH_SIL; }
static uint32_t sy_ms(uint32_t ms) { return (ms * 1411u + 512u) >> 10; }   /* ms -> blocks (32 samples) */

/* the next lyric token at or after p in txt: its start (*a, *b its end, *mel "-"), 0 = none at or after p (JIANT's
 * sy_tok; COMPOSER: the lyric's length SING_LYR_LEN) */
static int sy_tok(const char *txt, uint32_t p, uint32_t *a, uint32_t *b, uint32_t *mel)
{
    uint32_t q;
    while (p < SING_LYR_LEN && txt[p] && !(txt[p] == '-' || txt[p] == '_' || txt[p] == '\'' ||
                                          (txt[p] >= 'a' && txt[p] <= 'z') || (txt[p] >= 'A' && txt[p] <= 'Z')))
        p++;
    if (!(p < SING_LYR_LEN && txt[p]))
        return 0;
    q = p;
    *mel = txt[p] == '-';
    if (*mel)
        q = p + 1u;
    else
        while (q < SING_LYR_LEN && (txt[q] == '_' || txt[q] == '\'' || (txt[q] >= 'a' && txt[q] <= 'z') ||
                                    (txt[q] >= 'A' && txt[q] <= 'Z')))
            q++;
    *a = p;
    *b = q;
    return 1;
}

/* the next word (or "-") of the lyric into s: its text, its syllables; 0 = none (JIANT's sy_word_next, its TEXT path;
 * COMPOSER: the sound's lyric, read here at the word's first syllable: no cache built beforehand) */
static int sy_word_next(sg_part_t *P, uint32_t lang, const char *txt)
{
    sing_t *s = &P->s;
    sw_t *sw = &P->w;
    uint32_t ns = 0, n, tries;
    char nw[24];
    sw->wok = 0;
    for (tries = 0; tries < 48u; tries++) {
        uint32_t p = 0, q = 0, mel = 0;
        s->mel = 0;
        if (!sy_tok(txt, (uint32_t)s->to + s->tl, &p, &q, &mel) && !sy_tok(txt, 0, &p, &q, &mel))
            return 0;                                    /* (no word in the whole text) */
        s->mel = (uint8_t)mel;
        s->to = (uint8_t)p;
        s->tl = (uint8_t)(q - p);
        if (s->mel) {
            s->wns = 1;
            s->wsy = 0;
            s->w[0] = '-';
            s->w[1] = 0;
            return 1;
        }
        {
            uint32_t i, m = 0;
            for (i = p; i < q && m + 1u < sizeof s->w; i++)
                s->w[m++] = txt[i];
            s->w[m] = 0;
        }
        n = sy_word(lang, nw, sy_norm(s->w, sizeof s->w, nw, sizeof nw), sw->wph, &ns);
        sw->wn = (uint8_t)n;
        sw->wnsy = (uint8_t)ns;
        sw->wlang = (uint8_t)lang;
        sw->wok = 1;
        if (ns) {
            s->wns = (uint8_t)ns;
            s->wsy = 0;
            return 1;
        }
    }
    return 0;
}

/* syllable k of word s->w -> ph (its phonemes), *nu its nucleus, *cd its coda's start; the count (JIANT's sy_take) */
static uint32_t sy_take(uint32_t lang, const sing_t *s, const sw_t *sw, uint32_t k, uint8_t *ph, uint32_t *nu, uint32_t *cd)
{
    uint8_t buf[SW_MAX];
    char nw[24];
    uint32_t ns, n, i = 0, a, m = 0, v;
    if (sw->wok && sw->wlang == lang)                    /* (the word's, as sy_word_next read it) */
        for (n = sw->wn, ns = sw->wnsy, i = 0; i < n && i < SW_MAX; i++)
            buf[i] = sw->wph[i];
    else
        n = sy_word(lang, nw, sy_norm(s->w, sizeof s->w, nw, sizeof nw), buf, &ns);
    (void)ns;
    for (a = 0; a < n; a++)                              /* the k-th syllable's first phoneme */
        if ((buf[a] & SYB) && !k--)
            break;
    for (i = a; i < n && m < 10u; i++) {
        if (i > a && (buf[i] & SYB))
            break;
        ph[m++] = buf[i] & 0x3Fu;
    }
    for (v = 0; v < m && !ph_vowel(ph[v]); v++)          /* the nucleus: its vowel, else a sonorant (the moraic n) */
        ;
    if (v == m)
        for (v = 0; v < m && !ph_sonorant(ph[v]); v++)
            ;
    if (v == m)
        v = m ? m - 1u : 0u;
    *nu = v;
    *cd = v + 1u;
    return m;
}

static void sy_reset(sing_t *s)
{
    s->to = s->tl = 0;
    s->wsy = s->wns = s->mel = 0;
    s->nsy = 0;
}

/* ---- JIANT firmware/src/sing.c sy_enter, sy_adv (lines 976-1033), unchanged ---- */
/* the phoneme i begins (its stage st): its time */
static void sy_enter(sing_t *s, uint32_t lang)
{
    uint32_t c, ms;
    const phon_t *P;
    if (s->i >= s->np) {
        s->tb = 0;
        return;
    }
    c = s->ph[s->i];
    P = &PHON[c];
    if (s->i == s->nu) {                                 /* the nucleus: held while the note is (the coda waits) */
        s->tb = (uint16_t)(s->cdon && s->cd < s->np ? sy_ms(70) : 0u);
        return;
    }
    if (P->cls == PC_PLO)
        ms = s->st == 0u ? P->dur : s->st == 1u ? 8u : lang == LG_EN ? 45u : lang == LG_JA ? 20u : 6u;
    else if (P->cls == PC_AFF)
        ms = s->st == 0u ? P->dur : PHON[ph_fric(c)].dur * 3u / 4u;
    else if (P->cls == PC_VOW)
        ms = 70u;                                        /* an offglide */
    else
        ms = P->dur;
    if (lang != LG_EN)
        ms = ms * 7u / 8u;                               /* (Spanish, Japanese: a little quicker) */
    if (s->i < s->fast)
        ms = ms * 5u / 8u;                               /* the last syllable's coda, carried: quick */
    if (s->i + 1u == s->np && s->i > s->nu && ph_sonorant(c))
        ms = 0;                                          /* the last of a coda, voiced: held */
    s->tb = (uint16_t)(ms ? sy_ms(ms) | 1u : 0u);
}

/* the next stage or phoneme */
static void sy_adv(sing_t *s, uint32_t lang)
{
    uint32_t c = s->i < s->np ? s->ph[s->i] : PH_SIL, k = PHON[c].cls;
    if (k == PC_PLO && s->st < 2u) {
        s->st++;
        if (s->st == 2u && (PHON[c].av || lang == LG_ES)) /* voiced (and Spanish p t k): no aspiration */
            s->st = 3;
        if (s->st < 3u) {
            sy_enter(s, lang);
            return;
        }
    } else if (k == PC_AFF && s->st < 1u) {
        s->st = 1;
        sy_enter(s, lang);
        return;
    }
    s->i++;
    s->st = 0;
    if (s->i > s->nu && !s->cdon && s->i >= s->cd) {     /* (not released: the nucleus holds) */
        s->i = s->nu;
        s->tb = 0;
        return;
    }
    sy_enter(s, lang);
}
/* ---- end of JIANT's sy_enter, sy_adv ---- */

/* a note: the next syllable (the coda not sung yet first, quickly) (JIANT's sy_next; COMPOSER: the part's lyric) */
static void sy_next(sg_part_t *P, uint32_t lang, const char *txt)
{
    sing_t *s = &P->s;
    uint8_t ph[SY_N];
    uint32_t nc = 0, k, n, nu, cd;
    if (s->i <= s->nu && s->cd < s->np)                  /* the coda not begun (a legato / quick next note) */
        for (k = s->cd; k < s->np && nc < 4u; k++)
            ph[nc++] = s->ph[k];
    if (s->wsy >= s->wns && !sy_word_next(P, lang, txt)) {
        s->np = s->nu = s->cd = s->i = 0;
        return;
    }
    if (s->mel) {                                        /* "-": the vowel on (re-sung, the coda kept for later) */
        s->wsy++;
        s->nsy++;
        s->cdon = 0;
        if (s->np) {
            s->i = s->nu;
            s->st = 0;
            s->tb = 0;
        }
        return;
    }
    n = sy_take(lang, s, &P->w, s->wsy, ph + nc, &nu, &cd);
    s->wsy++;
    s->nsy++;
    for (k = 0; k < nc + n && k < SY_N; k++)
        s->ph[k] = ph[k];
    s->np = (uint8_t)k;
    s->nu = (uint8_t)(nc + nu);
    s->cd = (uint8_t)(nc + cd);
    s->fast = (uint8_t)nc;
    s->i = 0;
    s->st = 0;
    s->cdon = 0;
    sy_enter(s, lang);
}

/* the targets of the phoneme sounding, and the articulation one block on (JIANT's sy_tick, unchanged but for where
 * its state is: COMPOSER: the part's) */
static void sy_tick(const track_t *t, sg_part_t *Pt, uint32_t lang)
{
    sing_t *s = &Pt->s;
    sing_x_t *x = &Pt->x;
    uint32_t c, k, j, nxt = PH_A, sh = 4u;
    int32_t a15 = (127 - clamp(t->p[P_E2], 0, 127)) * 258, tv = 0, ta = 0, tf = 0, tff = 3300, tfb = 250, tbm;
    int32_t tF[3];
    const phon_t *P, *Q;
    if (s->tb && !--s->tb)
        sy_adv(s, lang);
    c = sing_phon(s);
    P = &PHON[c];
    k = P->cls;
    for (j = s->i; j < s->np && !ph_vowel(s->ph[j]); j++)  /* the vowel ahead (h, a release glides to it) */
        ;
    if (j < s->np)
        nxt = s->ph[j];
    else if (s->nu < s->np)
        nxt = s->ph[s->nu];
    Q = &PHON[nxt];
    tF[0] = P->f1 ? P->f1 : Q->f1;
    tF[1] = P->f1 ? P->f2 : Q->f2;
    tF[2] = P->f1 ? P->f3 : Q->f3;
    tbm = P->bwm;
    switch (k) {
    case PC_SIL:
        tF[0] = s->f[0];
        tF[1] = s->f[1];
        tF[2] = s->f[2];
        break;
    case PC_PLO:
        if (s->st == 0u) {                               /* closure: silent (a voice bar), F1 down, the locus */
            tv = P->av << 7;
            tv += ((32767 - tv) * (32767 - a15)) >> 16;  /* (ARTIC: less, the closure only half shut) */
        } else {                                         /* burst, aspiration: towards the vowel */
            tF[0] = Q->f1;
            tF[1] = (P->f2 + Q->f2) / 2;
            tF[2] = Q->f3;
            sh = 3;
            if (s->st == 1u) {
                tf = (P->af << 6) * a15 >> 15;
                tff = P->ff * 50;
                tfb = P->fbw * 50;
                tv = P->av ? 16000 : 0;
            } else {
                ta = (14000 * a15) >> 15;
                tf = (P->af << 4) * a15 >> 15;
                tff = P->ff * 50;
                tfb = P->fbw * 50;
            }
        }
        break;
    case PC_AFF:
        if (s->st == 0u) {
            tv = P->av << 7;
            tv += ((32767 - tv) * (32767 - a15)) >> 16;
        } else {
            const phon_t *F = &PHON[ph_fric(c)];
            tv = F->av << 7;
            tf = (F->af << 6) * a15 >> 15;
            tff = F->ff * 50;
            tfb = F->fbw * 50;
            sh = 3;
        }
        break;
    case PC_FRI:
        tv = P->av << 7;
        tf = (P->af << 6) * a15 >> 15;               /* (0.9.8: x 1/2, the band-pass's gain) */
        tff = P->ff * 50;
        tfb = P->fbw * 50;
        if (c == PH_X)
            ta = (6000 * a15) >> 15;
        if (!P->av)
            tv = ((32767 - a15) * 3) >> 3;               /* (ARTIC down: some voice through it) */
        break;
    case PC_ASP:
        ta = (P->af << 7) * a15 >> 15;
        tv = ((32767 - a15) * 3) >> 3;
        break;
    case PC_TAP:
        tv = 32767 - ((24000 * a15) >> 15);
        sh = 3;
        break;
    case PC_TRL:
        tv = (s->tb / sy_ms(20)) & 1u ? 32767 - ((24000 * a15) >> 15) : 32767;
        sh = 3;
        break;
    default:                                             /* vowels, glides, liquids, nasals */
        tv = P->av << 7;
        if (k == PC_VOW && s->i > 0u && s->i <= s->np && ph_vowel(s->ph[s->i - 1u]))
            sh = 5;                                      /* a diphthong's glide: slower */
        break;
    }
    if (!s->live) {                                      /* from rest: at the first target at once */
        x->fq[0] = s->f[0] = (int16_t)(k == PC_SIL ? Q->f1 : tF[0]);
        x->fq[1] = s->f[1] = (int16_t)(k == PC_SIL ? Q->f2 : tF[1]);
        x->fq[2] = s->f[2] = (int16_t)(k == PC_SIL ? Q->f3 : tF[2]);
        x->vph = 0;                                      /* (the vibrato from its start: a phrase renders the same) */
        tF[0] = s->f[0];
        tF[1] = s->f[1];
        tF[2] = s->f[2];
        s->ff = (int16_t)tff;
        s->fb = (int16_t)tfb;
        s->bm = (int16_t)tbm;
        s->live = 1;
    }
    /* (0.9.8) coarticulation: two one-poles in a row (each twice as quick: about the time one took), so the formants
     * ease out of a target and into the next, an S-curve with no corner at the phoneme's change */
    sh--;
    for (j = 0; j < 6u; j++) {
        int16_t *a = j < 3u ? &x->fq[j] : &s->f[j - 3u];
        int32_t d = (j < 3u ? tF[j] : x->fq[j - 3u]) - *a;
        *a = (int16_t)(*a + (d >> sh) + (d > 0 && (d >> sh) == 0));
    }
    s->ff = (int16_t)(s->ff + ((tff - s->ff) >> 1));
    s->fb = (int16_t)(s->fb + ((tfb - s->fb) >> 1));
    s->bm = (int16_t)(s->bm + ((tbm - s->bm) >> 2));
    s->pv = s->gv;
    s->pa = s->ga;
    s->pf = s->gf;
    /* (0.9.8) the gains: the voicing fades over ~6 ms into a fricative (the vowel's tail under the hiss), ~3 ms into a
     * closure (a tap's, a trill's dips: at once), comes in over ~3 ms; the frication comes in over ~10 ms (a plosive's
     * burst, an affricate's release: at once) and goes over ~5 ms: no hiss switched on and off */
    s->gv = (int16_t)(s->gv + ((tv - s->gv) >> (tv >= s->gv ? 2 : k == PC_FRI ? 3 : k == PC_TAP || k == PC_TRL ? 1 : 2)));
    s->ga = (int16_t)(s->ga + ((ta - s->ga) >> 1));
    s->gf = (int16_t)(tf > s->gf && k != PC_FRI ? tf : s->gf + ((tf - s->gf) >> (tf > s->gf ? 3 : 2)));
}

/* the engine's block hook: the lyric, the syllable, the articulation (JIANT's sing_block; COMPOSER: the lyric is the
 * sound's WORDS (EDIT 2), started over when it changes or the sound is picked again; no PLAY / LOOP / POS) */
static void sing_block(track_t *t)
{
    sg_part_t *P = (sg_part_t *)eng_arena_of(t, ENGI_SING);
    uint32_t lyr, lang, i, gated = 0;
    sing_t *s;
    if (!P)                                              /* COMPOSER: no block, nothing to do */
        return;
    s = &P->s;
    lyr = (uint32_t)clamp(t->p[P_E1], 0, (int32_t)SING_NLYR - 1);
    lang = SING_LYR_LANG[lyr];
    if (!P->nz)
        P->nz = 0x2545F491;
    if (!s->on || lyr != s->lyr) {                       /* a lyric from its start */
        sy_reset(s);
        s->lyr = (uint8_t)lyr;
        s->on = 1;
    }
    for (i = 0; i < NVOICE; i++)
        gated |= t->v[i].gate & t->v[i].active;
    if (gated && s->gated && t->mono_note && t->mono_note != s->mono && t->p[P_VOICE] != V_POLY)
        s->pend = 1;                                     /* a legato note: the next syllable too */
    s->mono = t->mono_note;
    if (s->pend) {
        s->pend = 0;
        P->x.vb = 0;                                     /* (a syllable: the vibrato waits again) */
        sy_next(P, lang, SING_LYR_TXT[lyr]);
    }
    if (!gated && s->gated && !s->cdon) {                /* released: the coda */
        s->cdon = 1;
        if (s->i == s->nu && s->cd < s->np)
            s->tb = 1;
    }
    s->gated = (uint8_t)gated;
    sy_tick(t, P, lang);
    P->x.vb = (uint16_t)(P->x.vb + (P->x.vb < 0xFFFFu));   /* (0.9.8) the vibrato (sing_render): ~5.5 Hz */
    P->x.vph = (uint16_t)(P->x.vph + 262u);
}

static void sing_note_on(track_t *t, voice_t *v)
{
    sg_part_t *P = (sg_part_t *)eng_arena_of(t, ENGI_SING);
    if (!P)                                              /* COMPOSER: no block: sing_render ends the voice */
        return;
    P->s.pend = 1;                                       /* the next syllable (sing_block) */
    if (!v->env && !v->env_out) {                        /* a fresh voice from rest */
        uint32_t k;
        v->ph[0] = v->ph[1] = v->ph[2] = 0;
        for (k = 0; k < 8u; k++)
            v->s[k] = 0;
        P->vjit[(uint32_t)(v - t->v) % NVOICE] = 0;
    }
}

/* ---- JIANT firmware/src/eng_formant.c formant_word_render (WORDS: the articulation's formants and gains through
 * VOICE's source and cascade; aspiration noise into F1, frication, band-passed, into F4 tuned to the consonant) ----
 * COMPOSER: the state the part's (vjit, the noise); the S-curve glide (fmt_sung) left out: the pitch as voice.c's */
static void sing_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    static const uint8_t BW0[3] = {80, 100, 160};      /* the bandwidths of F1 F2 F3 at x1 (Hz) */
    sg_part_t *P = (sg_part_t *)eng_arena_of(t, ENGI_SING);
    const int16_t *p = t->p;
    const sing_t *sg;
    sing_x_t *sx;
    fres_t r1, r2, r3, r4;
    int32_t fa[3], ba[3], j, buzz, oq, tilt, gvb, gn, og, ogk, gv, dgv, ga, dga, gf, dgf, fw, hum, jd, jr, shim, bm, bw[3];
    uint32_t inc = m->inc, incj, i, te, tp, rp, rn, ratio, bws, f0, r4r, vi = (uint32_t)(v - t->v) % NVOICE;
    uint32_t ph = v->ph[0];
    int32_t y1 = v->s[0], y2 = v->s[1], y3 = v->s[2], y4 = v->s[3], y5 = v->s[4], y6 = v->s[5];
    int32_t y7 = (int32_t)v->ph[1], y8 = (int32_t)v->ph[2], lp = v->s[6], nst, nzp = 0, nzq = 0;
    int32_t p16 = m->pitch16, incq;
    if (!P) {                                            /* COMPOSER: no block: the voice ends, silent */
        v->active = 0;
        return;
    }
    sg = &P->s;
    sx = &P->x;
    nst = P->nz;
    /* (0.9.8) the singer: a vibrato on a held note (~5.5 Hz, +-~20 ct, after ~0.3 s, in over ~0.4 s; none while the
     * pitch glides, then it waits again), each voice of a choir at its own phase; each glottal period its own length
     * (jitter, ~0.3 %) and level (shimmer, ~0.4 dB). BUZZ at its top (the last ~12 %) steadies them away: a machine */
    hum = clamp((127 - p[P_E4]) * 4, 0, 64);
    if (v->pitch_cur != v->pitch16)                     /* gliding: no vibrato */
        sx->vb = 0;
    {
        int32_t vd = (clamp((int32_t)sx->vb - 400, 0, 512) * hum) >> 9;   /* 0 .. 64 */
        int32_t vib = (sine_i((uint32_t)(sx->vph + (uint32_t)(v - t->v) * 0x3A00u) << 16) * vd * 3) >> 17;
        inc += (uint32_t)((int32_t)(inc >> 12) * vib);   /* (+-48 / 4096: +-20 ct) */
    }
    jd = (hum * 3) >> 4;                                 /* +-12 / 4096 at the most */
    jr = P->vjit[vi];                                    /* (the period under way: as it began) */
    incq = (int32_t)(inc >> 12);
    incj = inc + (uint32_t)(incq * jr);
    shim = 32768 + (jr << 7);
    ratio = fmt_ratio(p[P_E3] * 16 + ((FMT_FOLOW * (p16 - 60 * 16) * 516) >> 16));
    bws = fmt_ratio((64 - p[P_E6]) * 4);
    f0 = (uint32_t)(((uint64_t)inc * 705600u) >> 32);
    bm = clamp(sg->bm, 8, 64);
    bw[0] = BW0[0] * (bm < 24 ? bm : 24);               /* (0.9.8) a nasal's, a lateral's F1 less widened than F2 F3: */
    bw[1] = BW0[1] * bm;                                /* the murmur low and round, the mouth's formants damped */
    bw[2] = BW0[2] * bm;
    for (j = 0; j < 3; j++) {
        int32_t f = (int32_t)(((int64_t)(sg->f[j] << 4) * ratio) >> 16);
        int32_t b = (int32_t)(((((int64_t)bw[j] * ratio) >> 16) * bws) >> 16);
        if (j == 0 && (uint32_t)f < f0 + (f0 >> 4) && f > 0) {
            b = (int32_t)(((int64_t)b * (int32_t)(f0 + (f0 >> 4))) / f);
            f = (int32_t)(f0 + (f0 >> 4));
        }
        fa[j] = clamp(f, 60 * 16, 7000 * 16);
        ba[j] = clamp(b, 20 * 16, 1500 * 16);
    }
    fres_coef(&r1, (uint32_t)fa[0], (uint32_t)ba[0]);
    fres_coef(&r2, (uint32_t)fa[1], (uint32_t)ba[1]);
    fres_coef(&r3, (uint32_t)fa[2], (uint32_t)ba[2]);
    fw = clamp(sg->gf * 16, 0, 32767);                  /* frication's weight: F4 its resonance (SHIFT not on it), */
    r4r = ratio + (uint32_t)((((int32_t)65536 - (int32_t)ratio) * fw) >> 15);   /* no presence on the noise */
    fres_coef(&r4, (uint32_t)clamp((int32_t)(((uint32_t)clamp(sg->ff, 200, 7600) * 16u * (uint64_t)r4r) >> 16),
                                   60 * 16, 7600 * 16),
              (uint32_t)clamp((int32_t)(((uint32_t)clamp(sg->fb, 50, 5000) * 16u * (uint64_t)r4r) >> 16), 20 * 16,
                              5000 * 16));
    buzz = clamp((p[P_E4] << 8) + m->shape - (64 << 8) + (v->vel - 96) * 40, 0, 127 << 8);
    oq = 58982 - ((buzz * 284) >> 8);
    tilt = 1900 + ((buzz * 96) >> 8);                   /* (0.9.8) a softer source than the vowels' (~6 kHz at 80 %) */
    te = (uint32_t)oq << 16;
    tp = (te >> 8) * 166u;
    rp = (1u << 30) / ((tp >> 16) | 1u);
    rn = (1u << 30) / (((te - tp) >> 16) | 1u);
    gvb = 32767 - p[P_E5] * p[P_E5] * 2;                /* BREATH: voicing fades at the top, noise comes in */
    gn = p[P_E5] * 258;
    gv = (sg->pv * gvb) >> 15;                          /* the articulation's gains, ramped over the block */
    dgv = (((sg->gv * gvb) >> 15) - gv) >> CTL_LOG2;
    ga = sg->pa;
    dga = (sg->ga - ga) >> CTL_LOG2;
    gf = sg->pf;
    dgf = (sg->gf - gf) >> CTL_LOG2;
    og = 13000 - ((p[P_E6] - 64) * 50);
    og = (int32_t)(((int64_t)og * fmt_ratio((60 * 16 - p16) / 4)) >> 16);
    ogk = (int32_t)(((int64_t)((og >> 2) * (6 + (buzz >> 11))) * (32767 - fw)) >> 15);   /* (0.9.8: less presence) */
    for (i = 0; i < n; i++) {
        int32_t e, x, a, s, nz, fz;
        if (ph < tp)
            e = (sine_i(((ph >> 16) * rp) << 1) * 17644) >> 15;
        else if (ph < te)
            e = -sine_i(((ph - tp) >> 16) * rn);
        else
            e = 0;
        e += blep(ph - te, incj) >> 1;
        e = (e * shim) >> 15;
        lp += ((e - lp) * tilt) >> 14;
        x = (lp * gv) >> 15;
        gv += dgv;
        nz = (int32_t)(noise32(&nst) >> 16) - 32768;
        if (gn)
            x += ph < te ? (nz * gn) >> 15 : (nz * gn) >> 16;   /* breath: with the glottis open */
        x += (nz * ga) >> 15;                           /* aspiration: h, after p t k */
        ga += dga;
        fz = ((nz - nzq) * gf) >> 15;                   /* frication: noise, (0.9.8) band-passed (1 - z^-2: none at DC */
        nzq = nzp;                                      /* nor at the top, no fizz past ~12 kHz), into F4 */
        nzp = nz;
        gf += dgf;
        a = (int32_t)(((int64_t)r1.a * (x << 6) + (int64_t)r1.b * y1 + (int64_t)r1.c * y2 + (1 << 29)) >> 30);
        y2 = y1;
        y1 = a;
        a = (int32_t)(((int64_t)r2.a * a + (int64_t)r2.b * y3 + (int64_t)r2.c * y4 + (1 << 29)) >> 30);
        y4 = y3;
        y3 = a;
        a = (int32_t)(((int64_t)r3.a * a + (int64_t)r3.b * y5 + (int64_t)r3.c * y6 + (1 << 29)) >> 30);
        y6 = y5;
        y5 = a;
        a = (int32_t)(((int64_t)r4.a * (a + (fz << 6)) + (int64_t)r4.b * y7 + (int64_t)r4.c * y8 + (1 << 29)) >> 30);
        y8 = y7;
        y7 = clamp(a, -(1 << 28), 1 << 28);
        s = soft_knee(clamp((int32_t)(((int64_t)y7 * og + (int64_t)(y7 - y8) * ogk) >> 21), -200000, 200000), 24000);
        ph += incj;
        if (ph < incj) {                                /* a glottal period begins (the glottis shut: no step) */
            jr = (nz * jd) >> 15;
            incj = inc + (uint32_t)(incq * jr);
            shim = 32768 + (jr << 7);
        }
        out[i] += voice_amp(s, m, i) << 1;
    }
    v->ph[0] = ph;
    v->ph[1] = (uint32_t)y7;
    v->ph[2] = (uint32_t)y8;
    P->vjit[vi] = (int8_t)jr;
    P->nz = nst;
    v->s[0] = y1;
    v->s[1] = y2;
    v->s[2] = y3;
    v->s[3] = y4;
    v->s[4] = y5;
    v->s[5] = y6;
    v->s[6] = lp;
}
/* ---- end of JIANT's formant_word_render ---- */

/* the release sings the coda (the last consonants) at the level the note had, not faded with the release: the level
 * at the release (s[7]) held while a timed coda phoneme sounds (JIANT eng_formant.c formant_amp, its WORDS part) */
static int32_t sing_amp(struct track *t, voice_t *v, int32_t adsr)
{
    sg_part_t *P = (sg_part_t *)eng_arena_of(t, ENGI_SING);
    const sing_t *s;
    if (!P)
        return adsr;
    if (v->gate) {
        v->s[7] = adsr;
        return adsr;
    }
    s = &P->s;
    return s->cdon && s->i > s->nu && s->i < s->np && s->tb && v->s[7] > adsr ? v->s[7] : adsr;
}

/* COMPOSER's engine entry: JIANT's VOICE in WORDS mode, its EDIT values as JIANT labels them there (POS THEME ARTIC
 * SHIFT | BUZZ BREATH Q LOOP), THEME now WORDS (the lyric); POS and LOOP kept for the record, not played. Its sounds are
 * sweet.c's SW_SING rows (ids 187 on) */
static const engine_t ENG_SING = {
    .name = "VOICE", .page_title = {"WORD", "TONE"},
    .edit = {
        {"POS", F_INT, 0, 127, 0, 0, 0},
        {"WORDS", F_ENUM, 0, (int16_t)(SING_NLYR - 1u), 0, SING_LYR_NAME, 0},
        {"ARTIC", F_PCT, 0, 127, 0, 0, 0},
        {"SHIFT", F_SEMI, -12, 12, 0, 0, 0},
        {"BUZZ", F_PCT, 0, 127, 64, 0, 0},
        {"BRTH", F_PCT, 0, 127, 10, 0, 0},
        {"Q", F_PCT, 0, 127, 64, 0, 0},
        {"LOOP", F_INT, 0, 127, 0, 0, 0},
    },
    .presets = 0, .npresets = 0,                /* (its sounds: sweet.c SW_SING, not in ENGINES[]) */
    .knob = {P_E4, P_E5, P_E2, P_E6}, .poly = 4,
    .note_on = sing_note_on, .render = sing_render, .amp = sing_amp, .block = sing_block,
    .mem = sizeof(sg_part_t),
};
