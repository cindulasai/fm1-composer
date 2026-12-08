/* SPDX-License-Identifier: GPL-3.0-only */
/* ui.c: COMPOSER's screens (240 x 240), drawn only where something changed. One look throughout (US-55):
 *   a header: the screen's name in a chip (PLAY amber while playing, REC red), what is open, a figure on the right;
 *   the body: rounded cards, the picked one lifted and its name amber, each part in its role's colour;
 *   the knob bar: what KNOB 1..4 set here and their values (LIBRARY: what its buttons do);
 *   the status line at the foot.
 * Each piece is drawn into the canvas (gfx.c), text anti-aliased (ui_font.h, from Inter), then blitted at once.
 *   LIBRARY  the pieces, newest first, four cards (each name, LONG / MADE HERE beside it) and a scroll bar; under them the
 *            picked one at a glance (US-68): its parts, bars, BPM and length, where it is in the list, its size; SELECT
 *            moves, ALGORITHM a page, PLAY opens one, playing it; the free space as a bar and in KB at the foot
 *   PLAYER   the piece: bar:beat (in a section: its name and the bar:beat in it), its sections as pills (playing amber,
 *            queued outlined), then a row per channel (role colour, role, sound, M / S); turning a sound (US-72), its
 *            category and place in amber over its name, large, where the knob bar and the footer are
 *   FX       (US-89) one channel's MIX: pages of four knobs (MIX, EFFECTS, FILTER), each a name, a value, a bar
 *   EDIT     one channel as a piano roll: 16 grid steps across, the 27 note keys' pitches down, the cursor's step lit
 *   STEPS    the 8 channels x 16 steps of a page (a note starts in its role's colour, sounds on dimmer, the playing step
 *            blue, the cursor framed white), then the cursor's step: its notes, SLIDE (US-30), the loop and swing */
#define C_BG RGB(0, 0, 0)                      /* (US-107) pure black: the most contrast an LCD gives */
#define C_CARD RGB(24, 26, 32)
#define C_LIFT RGB(40, 43, 52)                  /* the picked card */
#define C_LINE2 RGB(46, 50, 60)
#define C_TXT RGB(255, 255, 255)                /* (US-107, the user: "more bright ... no grey") white, 21:1 */
#define C_SUB RGB(240, 244, 255)                /* (US-107) a cool white, 19:1: secondary by size, not by grey */
#define C_DIM2 RGB(86, 92, 104)                 /* marks only, never text (2.9:1) */
#define C_LAB RGB(160, 215, 255)                /* (US-107) labels: a bright sky blue, 13.7:1 (was a grey, 7.7:1) */
#define C_ACC RGB(255, 176, 32)                 /* amber: where you are */
#define C_INK RGB(28, 20, 4)                    /* text on amber */
#define C_REC RGB(255, 72, 72)                  /* REC's red: fills (dark text on it, 5.6:1) */
#define C_RECT RGB(255, 120, 110)               /* (US-103) REC's red as text: 7.7:1 (C_REC 5.9) */
#define C_PLAY RGB(90, 170, 255)                /* the playing step */
enum { D_ALL = 1, D_LIST = 2, D_HEAD = 4, D_POS = 8, D_FOOT = 16, D_STRIPS = 32, D_ROLL = 64, D_SECT = 128, D_ACT = 256, D_LANE = 512 };
/* the layout (tools/tests/conftest.py UI mirrors it) */
#define UI_HEAD_H 30u                           /* (US-107: the larger type) */
#define UI_KB_Y 188u                            /* the knob bar */
#define UI_FOOT_Y 222u                          /* the status line */
#define LIB_ROWS 4u                             /* (also ALGORITHM's page) */
#define LIB_Y 28u
#define LIB_H 24u
#define LIB_INFO_Y 124u                         /* (US-68) the picked piece's card: from the rows to the knob bar */
#define LIB_INFO_H 62u
#define PL_POS_Y 30u
#define PL_HEAD_H 22u                           /* (US-109) the PLAYER's slim header: the parts get the room */
#define PL_SECT_Y 25u                           /* (US-109) the section pills, slim, right under the header */
#define UI_EVO_H 22u                            /* (US-107) EVOLVE's one thin line: then all 8 parts */
#define PL_SLIDE_Y 178u                         /* (US-111) the song's slider: under 8 rows of 22 px from y 2 */
#define PL_ROW 20u                              /* (US-107) a part's row: UI_S, 18 px */
#define FX_Y 30u
#define FX_H 26u
#define NS_Y 44u                                /* (US-110) NEW SONG's parts: one column of up to 8, 18 px rows */
#define NS_H 18u
#define NS_W 232u
#define ROLL_X 24u
#define ROLL_Y 26u
#define ROLL_W 13u                              /* a step */
#define ROLL_H 6u                               /* a pitch */
#define ROLL_STEPS 16u
#define ROLL_KEYS 27u                           /* F3 .. G5, as the note keys */
#define ST_X 24u                                /* STEPS: the grid */
#define ST_Y 28u
#define ST_W 13u
#define ST_H 13u
#define ST_INFO_Y 138u

/* the formats the screens need, %s %u %c (the device has no printf) */
static void ui_fmt(char *b, uint32_t max, const char *f, ...)
{
    __builtin_va_list ap;
    uint32_t o = 0;
    __builtin_va_start(ap, f);
    for (; *f && o + 1u < max; f++) {
        if (*f != '%' || !f[1]) { b[o++] = *f; continue; }
        f++;
        if (*f == 's') {
            const char *s = __builtin_va_arg(ap, const char *);
            while (*s && o + 1u < max) b[o++] = *s++;
        } else if (*f == 'u') {
            char d[10];
            uint32_t v = __builtin_va_arg(ap, uint32_t), k = 0;
            do { d[k++] = (char)('0' + v % 10u); v /= 10u; } while (v);
            while (k && o + 1u < max) b[o++] = d[--k];
        } else if (*f == 'c') {
            b[o++] = (char)__builtin_va_arg(ap, int);
        } else {
            b[o++] = *f;
        }
    }
    b[o] = 0;
    __builtin_va_end(ap);
}

static const char *const ROLE_NAME[ROLE_COUNT] = {"LEAD", "COUNTER", "CHORDS", "PAD", "BASS", "DRUMS", "PERC", "ARP", "DRONE", "FX", "OTHER"};
static const uint16_t ROLE_C[ROLE_COUNT] = {RGB(255, 138, 61), RGB(255, 210, 63), RGB(123, 211, 137), RGB(94, 200, 229),
                                           RGB(108, 140, 255), RGB(255, 93, 115), RGB(199, 125, 255), RGB(61, 219, 176),
                                           RGB(160, 164, 184), RGB(247, 143, 179), RGB(130, 134, 142)};
static uint16_t role_c(uint32_t r) { return ROLE_C[r < ROLE_COUNT ? r : ROLE_OTHER]; }

/* the canvas a piece of the screen is drawn in: begin, draw (canvas coordinates), end blits it */
static uint32_t u_x, u_y;
static void u_begin(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t bg) { cv_begin(w, h, bg); u_x = x; u_y = y; }
static void u_end(void) { cv_blit(u_x, u_y); }

/* every line of text goes through here, cut to its box (".." at the end); host builds log it, so tests read the
 * screen as text: "SCREEN <y> <x> <colour> <text>" at screen coordinates */
static void u_text(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, const char *s, uint16_t c, int align)
{
    char b[48];
    int32_t tw = text_w(f, s), tx = 0;
    if (tw > w) {                               /* too long: as much as fits, then ".." */
        uint32_t n = 0, dots = (uint32_t)text_w(f, "..");
        int32_t acc = 0;
        while (s[n] && n + 3u < sizeof b && acc + ch_adv(f, (uint8_t)s[n]) + (int32_t)dots <= w)
            acc += ch_adv(f, (uint8_t)s[n]), b[n] = s[n], n++;
        b[n] = '.'; b[n + 1u] = '.'; b[n + 2u] = 0;
        s = b;
        tw = text_w(f, s);
    }
    if (align == 1) tx = (w - tw) / 2;
    else if (align == 2) tx = w - tw;
    cv_text(x + tx, y, f, s, c);
#ifdef DINGHY_HOST
    printf("%6u ms  SCREEN %u %u %04X %s\n", fm1_ms, u_y + (uint32_t)y, u_x + (uint32_t)x, c, s);
#endif
}

/* a pill of text: fill, text colour; returns its width */
static int32_t u_pill_p(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t fill, uint16_t c, uint16_t ring, int32_t pad)
{
    int32_t w = text_w(f, s) + 2 * pad, h = (int32_t)f->h + 3;
    if (ring != fill) { cv_rrect(x, y, w, h, h / 2, ring); cv_rrect(x + 1, y + 1, w - 2, h - 2, h / 2 - 1, fill); }
    else cv_rrect(x, y, w, h, h / 2, fill);
    u_text(x + pad, y + 2, w - 2 * pad, f, s, c, 0);
    return w;
}
static int32_t u_pill(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t fill, uint16_t c, uint16_t ring)
{
    return u_pill_p(x, y, f, s, fill, c, ring, 7);
}

/* the header: chip (the screen), title, a figure on the right; state 1 playing (a triangle), 2 stopped (a square) */
static const felucca_font_t *u_fit(const char *s, int32_t w, int big);
static void u_head(const char *chip, uint16_t chip_c, uint16_t chip_t, const char *title, const char *right, int state)
{
    int32_t x, rx = 234;
    u_begin(0, 0, 240, UI_HEAD_H, C_BG);
    x = 6 + u_pill(6, 6, &UI_XS, chip, chip_c, chip_t, chip_c) + 7;
    if (state) {
        int32_t i;
        rx = 220;
        if (state == 1)
            for (i = 0; i < 10; i++) {          /* a triangle pointing right, 10 x 12 */
                int32_t hh = 12 - i * 6 / 5;
                cv_rect(224 + i, 9 + (12 - hh) / 2, 1, hh, C_ACC);
            }
        else cv_rrect(224, 10, 10, 10, 2, C_SUB);
    }
    {
        int32_t rw = right && right[0] ? text_w(&UI_S, right) : 0;
        if (rw) u_text(rx - rw, 7, rw, &UI_S, right, C_SUB, 2);
        if (title && title[0]) {                /* (US-106) too long for UI_M: UI_S, which shows more of it (cut if must) */
            int32_t room = rx - rw - 8 - x;     /* (US-109: then UI_XS / UI_XN before it is cut) */
            const felucca_font_t *f = text_w(&UI_M, title) <= room ? &UI_M : u_fit(title, room, 1);
            u_text(x, f == &UI_M ? 4 : 7, room, f, title, C_TXT, 0);   /* (y 7: the chip's row stays its own) */
        }
    }
    u_end();
}

/* (US-109) the largest of S, XS, XN (13 px, narrower) that draws s whole in w px; UI_XN past that (u_text cuts it) */
static const felucca_font_t *u_fit(const char *s, int32_t w, int big)
{
    if (big && text_w(&UI_S, s) <= w) return &UI_S;
    return text_w(&UI_XS, s) <= w ? &UI_XS : &UI_XN;
}

/* (US-109, the user: "all PARTS 8 to fit in one .. reducing other fonts smaller") the PLAYER's header: 22 px, the chip
 * and the name in UI_XS / UI_S, the figure at the right */
static void u_head_slim(const char *chip, uint16_t chip_c, uint16_t chip_t, const char *title, const char *right)
{
    int32_t x, rw = right && right[0] ? text_w(&UI_S, right) : 0;
    u_begin(0, 0, 240, PL_HEAD_H, C_BG);
    x = 6 + u_pill(6, 3, &UI_XS, chip, chip_c, chip_t, chip_c) + 7;   /* (chip text y 5; the title at y 4, as u_head's) */
    if (rw) u_text(234 - rw, 4, rw, &UI_S, right, C_SUB, 2);
    if (title && title[0]) {                    /* (a long name smaller, whole: the time keeps its place) */
        int32_t room = 234 - rw - (rw ? 8 : 0) - x;
        const felucca_font_t *f = u_fit(title, room, 1);
        u_text(x, f == &UI_S ? 4 : 5, room, f, title, C_TXT, 0);
    }
    u_end();
}

/* the knob bar: what KNOB 1..4 (or the buttons named) do here, a label over a value; "" leaves a cell empty */
static void u_knobs(const char *const lab[4], const char *const val[4])
{
    uint32_t i;
    u_begin(0, UI_KB_Y, 240, UI_FOOT_Y - UI_KB_Y, C_BG);
    cv_rect(8, 0, 224, 1, C_LINE2);
    for (i = 0; i < 4u; i++) {
        if (!lab[i][0]) continue;
        if (i) cv_rect((int32_t)(i * 60u), 6, 1, 24, C_CARD);
        u_text((int32_t)(i * 60u) + 2, 1, 58, u_fit(lab[i], 58, 0), lab[i], C_LAB, 1);   /* (US-103: 58, up to the next rule) */
        u_text((int32_t)(i * 60u) + 2, 15, 58, u_fit(val[i], 58, 1), val[i], C_TXT, 1);   /* (a long one, smaller;
                                                 * US-106: 58, as the label) */
    }
    u_end();
}

static void u_foot(const char *s, uint16_t c)
{
    u_begin(0, UI_FOOT_Y, 240, 240u - UI_FOOT_Y, C_BG);
    u_text(4, 1, 232, u_fit(s, 232, 1), s, c, 1);   /* (a long one smaller, so it stays whole) */
    u_end();
}

static void u_clear(void) { lcd_fill(0, 0, 240, 240, C_BG); }

/* (US-85) the help page, while HOME is held on any screen: a row a control, its name (amber, small capitals) and what it
 * does on this screen now (white, 15 px), HELP_ROWS a page; SELECT turns the page; letting go of HOME closes it */
typedef struct { const char *ctl, *what; } ui_help_t;
#define HELP_ROWS 9u
#define HELP_RH 21u
static void ui_help(const char *title, const ui_help_t *r, uint32_t n, uint32_t page)
{
    char b[12];
    uint32_t i, pages = (n + HELP_ROWS - 1u) / HELP_ROWS;
    u_clear();
    if (pages > 1u) ui_fmt(b, sizeof b, "%u/%u", page + 1u, pages);
    else b[0] = 0;
    u_head("HELP", C_ACC, C_INK, title, b, 0);
    for (i = 0; i < HELP_ROWS && page * HELP_ROWS + i < n; i++) {
        const ui_help_t *h = &r[page * HELP_ROWS + i];
        u_begin(0, UI_HEAD_H + 4u + i * HELP_RH, 240, HELP_RH, C_BG);
        if (i & 1u) cv_rrect(4, 0, 232, (int32_t)HELP_RH - 1, 5, C_CARD);
        u_text(10, 5, 84, u_fit(h->ctl, 84, 0), h->ctl, C_ACC, 0);   /* (US-109: "+ NEW PART" whole) */
        u_text(96, 2, 136, u_fit(h->what, 136, 1), h->what, C_TXT, 0);   /* (US-106: whole, smaller) */
        u_end();
    }
    u_foot(pages > 1u ? "SELECT MORE \xC2\xB7 LET GO OF HOME" : "LET GO OF HOME TO CLOSE", C_TXT);
}

/* the start screen: COMPOSER's mark (four parts in their roles' colours, as a little mixer), its name, what it is */
static void ui_splash(const char *ver)
{
    static const uint8_t ROLE_BAR[4] = {ROLE_LEAD, ROLE_CHORDS, ROLE_BASS, ROLE_DRUMS};
    static const uint8_t BAR_H[4] = {30, 18, 38, 24};
    char b[24];
    uint32_t i;
    u_clear();                                  /* (the canvas holds 240 x 64 pixels: drawn in strips that fit) */
    u_begin(80, 38, 80, 80, C_BG);
    cv_rrect(4, 4, 72, 72, 20, C_CARD);                                     /* the tile */
    for (i = 0; i < 4u; i++) {                                              /* four parts, standing on one line */
        int32_t h = BAR_H[i];
        cv_rrect(17 + (int32_t)i * 13, 56 - h, 8, h, 4, role_c(ROLE_BAR[i]));
    }
    cv_rrect(17, 60, 47, 3, 1, C_LINE2);
    u_end();
    u_begin(0, 128, 240, 46, C_BG);
    u_text(0, 2, 240, &UI_XL, APP_NAME, C_TXT, 1);
    u_end();
    u_begin(0, 176, 240, 20, C_BG);
    u_text(0, 1, 240, &UI_S, "songs from words, on the FM-1", C_SUB, 1);
    u_end();
    u_begin(0, 202, 240, 30, C_BG);
    cv_rrect(108, 0, 24, 3, 1, C_ACC);                                      /* one touch of amber */
    ui_fmt(b, sizeof b, "version %s", ver);
    u_text(0, 12, 240, &UI_XS, b, C_LAB, 1);
    u_end();
}

/* NEW SONG (US-38): the set-up of an empty piece; US-66: or of one composed here (style: 0 EMPTY, else gen.c's
 * style + 1; km: key * 2 + mood). US-70: what plays first, large and bright, each with the control that sets it in
 * small capitals at the right: the STYLE (SELECT), the key and mood (ALGORITHM), the length in bars and m:ss at this
 * tempo with LOOP (a composed piece plays in a loop); then the parts, two columns of four (KNOB4 picks, PRESETS its
 * sound: US-98); EMPTY (the last style) says what it makes, `A BLANK GRID` */
#include "idea.h"                              /* (US-82) */
typedef struct {
    uint32_t n, sel, tempo_x10, bars, style, km, song;
    uint8_t role[PIECE_MAX_CH];                 /* (US-98: as composed: the sound picked's role, else base's) */
    uint8_t base[PIECE_MAX_CH], pick[PIECE_MAX_CH];   /* (US-98) the plan's role; the sound picked (255: the style's) */
    const char *status, *style_name;
    uint32_t ic, ic_bar, big;                   /* (US-82) your idea: being played (1 the count-in: ic_bar beats left;
                                                 * 2 playing: ic_bar the bar 0, 1), or just played (big) */
    const gen_idea_t *cap, *idea;               /* the notes being played; the idea set (0: none) */
    const char *idea_line;                      /* "7 NOTES" */
} ns_t;
static const char *const NS_KEY[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
/* (US-82) an idea's notes as dots on its 2 bars (32 16ths, 6 px each, beats marked, the bar line brighter), at their
 * pitch (F3 .. G5 over the strip's height, beyond it at its edge), y0 .. y0 + 26 */
static void ns_dots(int32_t y0, const gen_idea_t *d, uint16_t c)
{
    uint32_t i;
    for (i = 0; i <= 32u; i += 4u) cv_rect(24 + (int32_t)i * 6, y0, 1, 26, i == 16u ? C_SUB : C_LINE2);
    for (i = 0; d && i < d->n; i++) {
        int32_t p = d->v[i].pitch < 53u ? 0 : d->v[i].pitch > 79u ? 26 : (int32_t)d->v[i].pitch - 53;
        cv_rrect(24 + d->v[i].step * 6 + 1, y0 + 21 - p * 20 / 26, 6, 6, 3, c);
    }
}
static void ns_overlay(const ns_t *s, const char *key)   /* the parts' place, y 98 .. 187: playing your idea, or it */
{
    char b[12], b2[32];
    const gen_idea_t *d = s->ic == 2u ? s->cap : s->ic ? 0 : s->idea;
    u_begin(0, NS_Y, 240, 98u - NS_Y, C_BG);    /* (US-107: the parts start higher: clear down to the overlay) */
    u_end();
    u_begin(0, 98, 240, 56, C_BG);              /* (two blits: the canvas holds 64 rows) */
    if (s->ic == 1u) {                          /* the count-in: 4 3 2 1, large */
        ui_fmt(b, sizeof b, "%u", s->ic_bar);
        u_text(0, 4, 240, &UI_XL, b, C_ACC, 1);
    } else if (s->ic) {                         /* playing: the bar, large and red, the notes as they come */
        ui_fmt(b, sizeof b, "BAR %u", s->ic_bar + 1u);
        u_text(0, 4, 240, &UI_XL, b, C_RECT, 1);
    } else {                                    /* just played: YOUR IDEA, its notes and key */
        cv_rrect(8, 0, 224, 88, 10, C_CARD);
        u_text(8, 4, 224, &UI_L, "YOUR IDEA", C_ACC, 1);
        ui_fmt(b2, sizeof b2, "%s \xC2\xB7 %s", s->idea_line, key);   /* "7 NOTES · A MINOR" */
        u_text(8, 34, 224, &UI_M, b2, C_TXT, 1);
    }
    u_end();
    u_begin(0, 154, 240, 34, C_BG);
    if (!s->ic) cv_rrect(8, -56, 224, 88, 10, C_CARD);
    ns_dots(2, d, s->ic == 2u ? C_TXT : C_ACC);
    u_end();
}
static void ui_newsong(uint32_t dirty, const ns_t *s)
{
    char b[40], t[8], br[8], nn[8], pt[8];
    uint32_t i, secs = (s->bars * 2400u + s->tempo_x10 / 2u) / s->tempo_x10;   /* (4/4: 4 beats a bar) */
    if (dirty & D_ALL) u_clear();
    if (dirty & (D_ALL | D_HEAD)) {
        ui_fmt(b, sizeof b, "%u BPM", s->tempo_x10 / 10u);
        u_head("NEW SONG", s->ic == 2u ? C_REC : C_ACC, C_INK, "", b, 0);   /* (US-82: red while your idea is played) */
    }
    if (dirty & (D_ALL | D_LIST | D_HEAD)) {
        /* (US-110, the user: "BOOMBAP and C MINOR 8 BARS hh:mm SEQ EVOLVE etc.. all of those should be reduced so
         * that all 8 parts can fit in single display"): one slim line, `BOOMBAP · C MINOR · 0:17`, the LOOP / SONG /
         * EVOLVE pill at its right (SEQ sets it); the bars are on the knob bar (LENGTH), the tempo in the header */
        const char *f = s->song == 2u ? "EVOLVE" : s->song ? "SONG" : "LOOP";   /* (US-76, US-87) */
        int32_t px = s->style ? 236 - text_w(&UI_XS, f) - 14 : 236, room = px - 14;
        if (s->style) ui_fmt(b, sizeof b, "%s \xC2\xB7 %s %s \xC2\xB7 %u:%c%c", s->style_name, NS_KEY[s->km / 2u % 12u],
                             s->km & 1u ? "MINOR" : "MAJOR", secs / 60u, '0' + secs % 60u / 10u, '0' + secs % 10u);
        else ui_fmt(b, sizeof b, "%s \xC2\xB7 A BLANK GRID \xC2\xB7 %u:%c%c", s->style_name, secs / 60u, '0' + secs % 60u / 10u, '0' + secs % 10u);   /* (EMPTY says what it makes) */
        u_begin(0, 23, 240, 20, C_BG);
        u_text(8, 2, room, u_fit(b, room, 1), b, C_ACC, 0);
        if (s->style) u_pill(px, 1, &UI_XS, f, s->song ? C_ACC : C_BG, s->song ? C_INK : C_ACC, C_ACC);
        u_end();
    }
    if ((dirty & (D_ALL | D_LIST | D_HEAD | D_POS)) && (s->ic || (s->big && s->idea))) {   /* (US-82) */
        char k[12];
        uint32_t km = s->idea ? s->idea->key * 2u + s->idea->mood : s->km;
        ui_fmt(k, sizeof k, "%s %s", NS_KEY[km / 2u % 12u], km & 1u ? "MINOR" : "MAJOR");
        ns_overlay(s, k);
    } else if (dirty & (D_ALL | D_LIST | D_HEAD)) {
        for (i = 0; i < PIECE_MAX_CH; i++) {
            u_begin(4, NS_Y + i * NS_H, NS_W, NS_H, C_BG);
            if (i < s->n) {
                if (i == s->sel) cv_rrect(0, 0, (int32_t)NS_W - 4, (int32_t)NS_H - 1, 6, C_LIFT);
                cv_rrect(6, 6, 4, 8, 2, role_c(s->role[i]));
                ui_fmt(b, sizeof b, "%u %s", i + 1u, ROLE_NAME[s->role[i]]);
                u_text(16, 1, (int32_t)NS_W - 20, u_fit(b, (int32_t)NS_W - 20, 1), b, i == s->sel ? C_ACC : C_TXT, 0);
            }
            u_end();
        }
        if (s->n < PIECE_MAX_CH) {              /* (US-110: 8 parts fill the screen: then no hint) */
        u_begin(0, 171, 240, 17, C_BG);
        if (s->style && s->idea) {             /* (US-82) your idea set, in amber, and how it goes */
            u_text(10, 0, 100, &UI_S, "YOUR IDEA", C_ACC, 0);
            u_text(104, 0, 128, u_fit("HOLD REC CLEARS", 128, 1), "HOLD REC CLEARS", C_TXT, 2);   /* (US-109: whole) */
        } else {                                /* (US-98) the part's sound: picked (amber), or the style's */
            uint32_t pk = s->pick[s->sel];
            if (pk < sound_count) ui_fmt(b, sizeof b, "PART %u: %s \xC2\xB7 %s", s->sel + 1u, CAT_NAME[sound_cat[pk]], sound_name(pk));
            else ui_fmt(b, sizeof b, "PART %u: STYLE'S \xC2\xB7 PRESETS: TYPE", s->sel + 1u);
            u_text(0, 1, 240, &UI_XS, b, pk < sound_count ? C_ACC : C_SUB, 1);
        }
        u_end();
        }
    }
    if (dirty & (D_ALL | D_LIST | D_HEAD)) {
        ui_fmt(nn, sizeof nn, "%u", s->n);
        ui_fmt(t, sizeof t, "%u", s->tempo_x10 / 10u);
        ui_fmt(br, sizeof br, "%u", s->bars);
        ui_fmt(pt, sizeof pt, "%u", s->sel + 1u);
        {
            const char *const lab[4] = {"PARTS", "TEMPO", "LENGTH", "PART"}, *const val[4] = {nn, t, br, pt};
            u_knobs(lab, val);
        }
    }
    if (dirty & (D_ALL | D_FOOT)) u_foot(s->status, C_SUB);
}

/* (US-68) the picked piece at a glance, from the 48-byte header of its piece in flash (one lib_pread, no CRC: the
 * library checked it at mount): ok 0 when that header does not read as a piece (then the card says so) */
typedef struct { uint32_t ok, nch, bars, tempo_x10, secs; } ui_info_t;
static void ui_lib_info(uint32_t i, ui_info_t *d)
{
    uint8_t h[PIECE_HDR];
    uint32_t t, len;
    d->ok = 0;
    if (lib_pread(i, 0, h, PIECE_HDR) != 0) return;
    t = pc_u16(h + 8);
    len = pc_u32(h + 12);
    if (h[0] != 'F' || h[1] != '1' || h[2] != 'P' || h[3] != '1' || h[5] < 1u || h[5] > PIECE_MAX_CH || t < 300u ||
        t > 3000u || pc_u16(h + 10) != PIECE_PPQ || len < 1u || len > PIECE_MAX_TICKS)
        return;
    d->nch = h[5];
    d->tempo_x10 = t;
    d->bars = (len + 4u * PIECE_PPQ - 1u) / (4u * PIECE_PPQ);
    d->secs = (len * 25u + 2u * t) / (4u * t);  /* ticks / 96 beats at t / 10 a minute, to the nearest second */
    d->ok = 1;
}

/* (US-68) composed on the FM-1: named as NEW SONG names what it composes (decision 93: "STYLE seed", the seed 0..9999
 * without leading zeros) and short enough to have been composed here (a long piece never is) */
static int ui_made_here(const lib_entry_t *e)
{
    uint32_t s, k, d;
    const char *sn;
    if (e->len > PIECE_MAX_BYTES) return 0;
    for (s = 0; (sn = gen_style_name(s)) != 0; s++) {
        for (k = 0; sn[k] && e->name[k] == sn[k]; k++) {}
        if (sn[k] || e->name[k] != ' ') continue;
        for (d = 0, k++; e->name[k] >= '0' && e->name[k] <= '9'; k++) d++;
        if (!e->name[k] && d >= 1u && d <= 4u && (d == 1u || e->name[k - d] != '0')) return 1;
    }
    return 0;
}

/* (US-68) a piece's tag beside its name: LONG (over 32 KB: streamed, play only), MADE HERE, or none (0) */
static const char *ui_lib_tag(const lib_entry_t *e) { return e->len > PIECE_MAX_BYTES ? "LONG" : ui_made_here(e) ? "MADE HERE" : 0; }

/* (US-68) the card under the list: four figures (value over its name), then where it is, its size, ALGORITHM's page */
static void ui_lib_card(uint32_t cur, uint32_t n)
{
    char b[24], v[4][12];
    static const char *const LAB[4] = {"PARTS", "BARS", "BPM", "TIME"};   /* (US-107: TIME fits the larger type) */
    const lib_entry_t *e = lib_entry(cur);
    ui_info_t d;
    uint32_t k;
    int32_t x;
    u_begin(0, LIB_INFO_Y, 240, LIB_INFO_H, C_BG);
    if (e) {
        cv_rrect(6, 2, 224, (int32_t)LIB_INFO_H - 4, 10, C_CARD);
        ui_lib_info(cur, &d);
        if (d.ok) {
            ui_fmt(v[0], sizeof v[0], "%u", d.nch);
            ui_fmt(v[1], sizeof v[1], "%u", d.bars);
            if (d.tempo_x10 % 10u) ui_fmt(v[2], sizeof v[2], "%u.%u", d.tempo_x10 / 10u, d.tempo_x10 % 10u);
            else ui_fmt(v[2], sizeof v[2], "%u", d.tempo_x10 / 10u);
            ui_fmt(v[3], sizeof v[3], "%u:%c%c", d.secs / 60u, '0' + (int)(d.secs % 60u / 10u), '0' + (int)(d.secs % 10u));
            for (k = 0; k < 4u; k++) {
                if (k) cv_rect(6 + (int32_t)k * 56, 10, 1, 26, C_LIFT);
                u_text(8 + (int32_t)k * 56, 6, 52, &UI_M, v[k], C_TXT, 1);
                u_text(8 + (int32_t)k * 56, 25, 52, &UI_XS, LAB[k], C_LAB, 1);
            }
        } else {
            u_text(14, 14, 212, &UI_S, "DETAILS UNREADABLE", C_SUB, 1);
        }
        ui_fmt(b, sizeof b, "%u/%u", cur + 1u, n);
        u_text(16, 40, 44, &UI_S, b, C_TXT, 0);
        x = 16 + text_w(&UI_S, b) + 10;
        ui_fmt(b, sizeof b, "%u KB", (e->len + 1023u) / 1024u);
        u_text(x, 40, 60, &UI_S, b, C_SUB, 0);
        if (n > 1u) {                           /* (ALGORITHM's meaning, as the knob bar names the buttons') */
            int32_t pw = text_w(&UI_XS, "PAGE"), aw = text_w(&UI_XS, "ALGORITHM");
            u_text(222 - pw, 42, pw, &UI_XS, "PAGE", C_SUB, 2);
            u_text(222 - pw - 4 - aw, 42, aw, &UI_XS, "ALGORITHM", C_LAB, 2);
        }
    }
    u_end();
}

static void ui_library(uint32_t dirty, uint32_t cur, uint32_t *top, const char *msg, uint32_t mo)   /* msg: the footer (US-46), else
                                                 * the space free and REC's meaning, MIDI OUT (on) or MIDI OFF (mo: on) */
{
    char b[40];
    uint32_t i, n = lib_count();
    if (dirty & D_ALL) u_clear();
    if (dirty & (D_ALL | D_HEAD | D_LIST)) {
        ui_fmt(b, sizeof b, "%u PIECE%s", n, n == 1u ? "" : "S");
        u_head("LIBRARY", C_ACC, C_INK, "", n ? b : "", 0);   /* (US-107: no app name: the count, whole, at the larger size) */
    }
    if (dirty & (D_ALL | D_LIST)) {
        if (cur < *top) *top = cur;
        if (cur >= *top + LIB_ROWS) *top = cur - LIB_ROWS + 1u;
        if (*top + LIB_ROWS > n) *top = n > LIB_ROWS ? n - LIB_ROWS : 0u;   /* (no empty rows while there are more) */
        if (!n) {
            lcd_fill(0, LIB_Y, 240, LIB_INFO_Y + LIB_INFO_H - LIB_Y, C_BG);
            u_begin(0, 64, 240, 76, C_BG);
            cv_rrect(20, 0, 200, 76, 12, C_CARD);
            u_text(20, 10, 200, &UI_M, "LIBRARY EMPTY", C_TXT, 1);
            u_text(20, 34, 200, &UI_S, "push pieces with fm1c", C_SUB, 1);
            u_text(20, 52, 200, &UI_S, "or SAVE: NEW SONG", C_SUB, 1);
            u_end();
        } else {
            uint32_t th = LIB_ROWS * LIB_H - 2u, t0 = th * *top / n, t1 = th * (*top + LIB_ROWS < n ? *top + LIB_ROWS : n) / n;
            for (i = 0; i < LIB_ROWS; i++) {
                const lib_entry_t *e = lib_entry(*top + i);
                uint32_t y0 = i * LIB_H;
                u_begin(0, LIB_Y + y0, 240, LIB_H, C_BG);
                if (e) {
                    int on = *top + i == cur;
                    cv_rrect(6, 0, 224, (int32_t)LIB_H - 2, 7, on ? C_LIFT : C_CARD);
                    const char *tag = ui_lib_tag(e);
                    int32_t nx = 224;            /* (the name's box ends where the tag begins) */
                    if (on) cv_rrect(10, 6, 3, 10, 1, C_ACC);
                    if (tag) {
                        nx = 224 - text_w(&UI_XS, tag) - 14;
                        u_pill(nx, 3, &UI_XS, tag, on ? C_LIFT : C_CARD, C_SUB, C_SUB);
                        nx -= 4;
                    }
                    u_text(18, 2, nx - 18, &UI_M, e->name[0] ? e->name : "untitled", on ? C_ACC : C_TXT, 0);
                }
                if (n > LIB_ROWS) {             /* the scroll bar: where these rows are in the library */
                    uint32_t r;
                    for (r = 0; r < LIB_H; r++) {
                        uint32_t yy = y0 + r;
                        if (yy < th) cv_rect(234, (int32_t)r, 2, 1, yy >= t0 && yy < t1 ? C_SUB : C_CARD);
                    }
                }
                u_end();
            }
            ui_lib_card(cur, n);
        }
        {
            const char *const lab[4] = {"SELECT", "PLAY", "SAVE", n ? "FX" : ""},
                              *const val[4] = {n ? "PICK" : "-", n ? "OPEN" : "-", "NEW", n ? "DELETE" : ""};
            u_knobs(lab, val);
        }
    }
    if (dirty & (D_ALL | D_LIST | D_FOOT)) {
        if (msg && msg[0]) u_foot(msg, C_TXT);
        else {                                  /* (US-68) the space: a bar of the library (used lit), then KB free;
                                                 * (US-69) at the right REC's meaning: MIDI OUT (on) / MIDI OFF */
            uint32_t fr = lib_free();
            const char *ms = mo ? "MIDI OUT" : "MIDI OFF";
            int32_t tw, x = 8, mw = text_w(&UI_S, ms), rw = text_w(&UI_XS, "REC");
            ui_fmt(b, sizeof b, "%u KB FREE", fr / 1024u);
            tw = text_w(&UI_S, b);
            u_begin(0, UI_FOOT_Y, 240, 240u - UI_FOOT_Y, C_BG);
            u_text(232 - mw - 5 - rw, 2, rw, &UI_XS, "REC", C_LAB, 0);   /* (the control, as the knob bar names one) */
            u_text(232 - mw, 1, mw, &UI_S, ms, C_TXT, 0);   /* (what it is now: the knob bar's value size, bright) */
                                                /* (US-107: the bar went: the KB, larger, takes its room) */
            u_text(x - 2, 1, tw, &UI_S, b, C_SUB, 0);
            u_end();
        }
    }
}

/* (US-88) EVOLVE's thinking, drawn in the PLAYER while it evolves (ui_player_t.evo; 0: not evolving) */
typedef struct {
    const char *pers, *chapter;                 /* the header: GROW (amber), DREAMY */
    const char *card;                           /* the last move, large on a card while fresh; 0: the next one */
    const char *next;                           /* the part the next move changes ("BASS"; "": nothing to grow from) */
    uint32_t bars;                              /* bars to it */
    uint16_t card_c, next_c;                    /* their colours (the part's role colour, amber for a chapter) */
    uint32_t ch, pulse;                         /* the part that just changed (PIECE_MAX_CH: none): 2 lit, 1 fading, 0 */
    uint32_t osnd, nsnd;                        /* a sound move on that row: OLD -> NEW while shown (osnd 255: none) */
} ui_evo_t;

typedef struct {
    const char *name, *status;
    uint32_t nch, sel, mute, solo, tempo_x10, pos;
    const uint8_t *role, *sound;
    const piece_view_t *v;                      /* its sections */
    uint32_t sec, queued, sloop;                /* playing, queued (PL_NONE: none), section loop on */
    uint32_t rec;                               /* REC: 0 off, 1 counting in, 2 recording */
    uint32_t playing;
    const char *k3l, *k3v, *k4l, *k4v;          /* what KNOB 3 / 4 set now (the voice, or KEYS' scale and root) */
    const char *tag;                            /* (US-48) beside the name: "PLAY ONLY" (a streamed piece), or 0 */
    const char *hint;                           /* (US-67) "ENV AGAIN" (a piece composed here; US-109: composer.c says it in
                                                 * the footer, `PLAYING · ENV AGAIN`), or 0 */
    uint32_t loop;                              /* (US-70) a piece composed here, playing in a loop: the chip says LOOP;
                                                 * (US-76) 2: a SONG, played through once: SONG */
    const char *big;                            /* (US-71) in the position's place, large and amber: "NEW BASS", or 0 */
    const char *br;                             /* (US-72) turning a sound: "PADS 3/6", over the sound's name, in the
                                                 * knob bar's and the footer's place; or 0 */
    const char *k1l, *k1v, *k2l, *k2v;          /* (US-78) what KNOB 1 / 2 set instead of PART / TEMPO (SEL held on a
                                                 * piece composed here: DENSITY, CHORDS), or 0 */
    const ui_evo_t *evo;                        /* (US-88) EVOLVE's thinking, or 0 */
    uint32_t add;                               /* (US-85) the `+ NEW PART` row picked (SELECT past the last part) */
    uint32_t act;                               /* (US-108) the parts with notes sounding now, a bit each */
    uint32_t local[PIECE_MAX_CH];               /* (US-109) each part's own tick (a loop length runs behind the piece) */
} ui_player_t;


/* (US-88) EVOLVE on screen. The header: the chip EVOLVE, the personality (amber) and the chapter, large. Where the
 * position and the sections are (y 28..78): the last move on a lifted card for 4 s, two large lines split where they
 * balance (`BASS ECHOES` / `THE MELODY`), a bar in the part's colour; then `NEXT IN 4 BARS` and the part next, in its
 * colour. Each is drawn again only when what it shows changed (a beat's D_POS draws nothing new) */
#ifndef EV_NI
#define EV_NI                                   /* (evolve.c's: one copy, the smallest code; nothing without it) */
#endif
static EV_NI uint16_t ui_mix(uint16_t a, uint32_t k)  /* k/16 of colour a over C_BG */
{
    uint32_t r = ((a >> 11) * k + (C_BG >> 11) * (16u - k)) / 16u, g = ((a >> 5 & 63u) * k + (C_BG >> 5 & 63u) * (16u - k)) / 16u,
             b = ((a & 31u) * k + (C_BG & 31u) * (16u - k)) / 16u;
    return (uint16_t)(r << 11 | g << 5 | b);
}

/* (US-108, the user: "show what all PARTS are active at any point of time .. a different intensified colour on those
 * parts which are actively having notes .. so dynamic") a part's light: lit, tall and bright while its notes sound; a
 * small dim mark when it is quiet; grey when muted. Drawn alone (8 x 16 px) as notes come and go */
static void ui_light(int32_t x, int32_t y, uint32_t h, uint16_t c, int heard, int lit)
{
    if (!heard) cv_rrect(x + 1, y + (int32_t)h / 2 - 4, 4, 8, 2, C_DIM2);
    else if (lit) cv_rrect(x, y + 2, 6, (int32_t)h - 4, 3, c);
    else cv_rrect(x + 1, y + (int32_t)h / 2 - 3, 4, 6, 2, ui_mix(c, 9u));
}
static uint32_t ui_hash(uint32_t h, const char *s) { while (s && *s) h = (h ^ (uint8_t)*s++) * 16777619u; return h * 31u; }
/* (US-99) the playing song's time: from the start of the song (of the section, its loop on) to here, and what is left
 * of it (the song ends, or plays round again, or the section repeats), counted down in seconds; frac 0..256 */
static void ui_clock(const ui_player_t *p, uint32_t *el, uint32_t *lf, uint32_t *frac)
{
    uint32_t a = 0, e = p->v->len_ticks, pos = p->pos, t = p->tempo_x10 ? 4u * p->tempo_x10 : 4800u;
    if (p->sloop && p->sec < p->v->nsect) { a = piece_sect_start(p->v, p->sec); e = piece_sect_end(p->v, p->sec); }
    if (pos < a) pos = a;
    if (pos > e) pos = e;
    *el = (pos - a) * 25u / t;                  /* (ticks to seconds: 60 / 96 PPQ = 25 / 4, over the tempo) */
    *lf = ((e - pos) * 25u + t - 1u) / t;
    *frac = e > a ? (pos - a) / ((e - a) / 256u + 1u) : 0u;
    if (*frac > 256u) *frac = 256u;
}
static void ui_mmss(char *b, uint32_t n, const char *pre, uint32_t s) { ui_fmt(b, n, "%s%u:%u%u", pre, s / 60u, s % 60u / 10u, s % 10u); }
static void ui_slider(int32_t x0, int32_t x1, int32_t y, uint32_t frac)   /* a 4 px track, amber to here, a knob */
{
    int32_t k = x0 + (int32_t)(frac * (uint32_t)(x1 - x0) / 256u);
    cv_rrect(x0, y, x1 - x0, 4, 2, C_LINE2);
    if (k > x0 + 1) cv_rrect(x0, y, k - x0, 4, 2, C_ACC);
    cv_rrect(k - 3 < 0 ? 0 : k - 3, y - 1, 6, 6, 3, C_TXT);   /* (US-107: 6 px, under the slim position row) */
}
static void ui_time(uint32_t y, const ui_player_t *p)   /* (EVOLVE) 1:12 ---o------ -2:40 */
{
    char l[12], r[12];
    uint32_t el, lf, fr;
    int32_t lw, rw;
    ui_clock(p, &el, &lf, &fr);
    ui_mmss(l, sizeof l, "", el); ui_mmss(r, sizeof r, "-", lf);
    lw = text_w(&UI_S, l); rw = text_w(&UI_S, r);
    u_begin(0, y, 240, 20, C_BG);
    u_text(6, 2, lw + 2, &UI_S, l, C_SUB, 0);
    u_text(234 - rw, 2, rw + 2, &UI_S, r, C_TXT, 0);
    ui_slider(14 + lw, 226 - rw, 8, fr);
    u_end();
}
static EV_NI void ui_evo_top(uint32_t dirty, const ui_player_t *p)
{
    /* (US-107, the user: "the 2 bigger font lines in the top can be removed completely and make space for the actual
     * stuff .. the parts can all fit in one page .. evolve stuff elsewhere with a smaller font"): one thin line, the
     * EVOLVE chip then the move just heard (white, its part's mark) or NEXT IN n BARS and the part (its colour); no
     * header title, no time row (EVOLVE has no end); the parts take the rest: all 8 in sight */
    static uint32_t card_k;
    const ui_evo_t *ev = p->evo;
    const char *c = p->big ? p->big : ev->card;
    uint32_t ck = ui_hash(ui_hash(ui_hash(2u + (p->big != 0), c), ev->next), c ? "" : "N") + ev->bars * 7u + ev->card_c + ev->next_c;
    char l1[48];
    int32_t x, room;
    const felucca_font_t *f;
    if (!(dirty & (D_ALL | D_HEAD | D_POS | D_SECT)) && ck == card_k) return;
    card_k = ck;
    u_begin(0, 0, 240, UI_EVO_H + 2u, C_BG);    /* (+2: the PLAYER's progress line under it goes too) */
    if (!p->big && (c || ev->next[0]))
        ui_fmt(l1, sizeof l1, c ? "%s" : "%s IN %u BAR%s", c ? c : ev->next, ev->bars, ev->bars == 1u ? "" : "S");
    else ui_fmt(l1, sizeof l1, "%s", p->big ? p->big : "LISTENING");
    x = 6 + text_w(&UI_XS, "EVOLVE") + 14 + 7;  /* (US-109: the chip, as the PLAYER's: EVOLVE is on, in sight; the words
                                                 * after it, smaller when long; words too long beside it take the line) */
    if (text_w(&UI_XN, l1) + (p->big ? 0 : 10) <= 234 - x) u_pill(6, 3, &UI_XS, "EVOLVE", C_ACC, C_INK, C_ACC);
    else x = 8;
    room = 234 - x;
    if (p->big) u_text(x, 2, room, u_fit(p->big, room, 1), p->big, C_ACC, 0);   /* (a take, the pads) */
    else if (c) {                               /* the move just heard */
        cv_rrect(x, 5, 4, 12, 2, ev->card_c);
        f = u_fit(c, room - 10, 1);
        u_text(x + 10, f == &UI_S ? 2 : 3, room - 10, f, c, C_TXT, 0);
    } else if (ev->next[0]) {                   /* then: what comes, and when: "CHORDS IN 6 BARS" (l1, above) */
        cv_rrect(x, 5, 4, 12, 2, ev->next_c);
        f = u_fit(l1, room - 10, 1);
        u_text(x + 10, f == &UI_S ? 2 : 3, room - 10, f, l1, C_SUB, 0);
    } else u_text(x, 2, room, &UI_S, "LISTENING", C_SUB, 0);
    u_end();
}

/* the sections as pills: from the one before the playing one, as many as fit: "N NAME"; LOOP first when it is on */
/* a section pill, slim (US-107: 16 px, the text UI_XS): fill, text colour, ring */
static const felucca_font_t *sp_f = &UI_XS;    /* (US-109) the pills' font: UI_XN when the sections would not fit in XS */
static void ui_spill(int32_t x, int32_t w, const char *b, uint16_t fill, uint16_t c, uint16_t ring)
{
    if (ring != fill) { cv_rrect(x, 0, w, 16, 8, ring); cv_rrect(x + 1, 1, w - 2, 14, 7, fill); }
    else cv_rrect(x, 0, w, 16, 8, fill);
    u_text(x + 5, 1, w - 10, sp_f, b, c, 0);
}
static void ui_sections(const ui_player_t *p, uint32_t y)
{
    char b[16], n[PIECE_SNAME + 1];
    uint32_t i = p->sec != PL_NONE && p->sec ? p->sec - 1u : 0u;
    int32_t x = 6, tw;
    tw = 0;                                     /* (US-109: the time is in the header; the pills get the line) */
    u_begin(0, y, 240, 16, C_BG);
    {                                           /* (the rest of the song in XS if it fits, else the narrower XN) */
        uint32_t k;
        int32_t need = p->sloop ? text_w(&UI_XS, "LOOP") + 13 : 0;
        for (k = i; k < p->v->nsect; k++) {
            piece_sect_name(p->v, k, n);
            ui_fmt(b, sizeof b, "%u %s", k + 1u, n);
            need += text_w(&UI_XS, b) + 13;
        }
        sp_f = x + need > 228 - tw ? &UI_XN : &UI_XS;
    }
    if (p->sloop) { int32_t w = text_w(sp_f, "LOOP") + 10; ui_spill(x, w, "LOOP", C_BG, C_ACC, C_ACC); x += w + 3; }
    for (; i < p->v->nsect; i++) {
        int32_t w;
        piece_sect_name(p->v, i, n);
        ui_fmt(b, sizeof b, "%u %s", i + 1u, n);
        w = text_w(sp_f, b) + 10;
        if (x + w > 228 - tw) break;
        if (i == p->sec) ui_spill(x, w, b, C_ACC, C_INK, C_ACC);
        else if (i == p->queued) ui_spill(x, w, b, C_CARD, C_TXT, C_TXT);
        else ui_spill(x, w, b, C_CARD, C_SUB, C_CARD);
        x += w + 3;
    }
    u_end();
}

/* (US-109, the user: "where most of the users eyes will point to .. its on the PARTS .. fit in one screen to view all
 * PARTS at once and also provide some kind of notes besides them .. notes coming up now under each part .. while
 * recording .. see the parts record in the loop") a part's lane: its notes over two bars, the playhead a quarter in;
 * played notes dim, sounding ones bright and thicker, coming ones in its colour; REC's part in red */
#define LN_X 100
#define LN_W 124
#define LN_HEAD 32                              /* the playhead, px from the lane's left */
#define LN_TICKS (8u * PIECE_PPQ)               /* two bars of 4/4 across the lane */
static void ui_lane(const ui_player_t *p, uint32_t ch, uint32_t y, uint32_t h, uint16_t bg)
{
    const piece_ch_t *c = &p->v->ch[ch];
    piece_cur_t cur;
    piece_note_t n;
    uint32_t lo = 127, hi = 0, k, nv = 0, t = p->local[ch], w0 = t > LN_TICKS / 4u ? t - LN_TICKS / 4u : 0u;
    struct { uint16_t x0, x1; uint8_t pitch, when; } vis[40];
    uint16_t col = p->rec == 2u && ch == p->sel ? C_REC : role_c(p->role[ch]);
    int heard = p->solo ? (int)(p->solo >> ch & 1u) : !(p->mute >> ch & 1u);
    u_begin(LN_X, y, LN_W, h, bg);
    if (!heard && (p->mute >> ch & 1u)) {
        u_text(4, ((int32_t)h - 14) / 2, LN_W - 8, &UI_XS, "MUTED", C_LAB, 0);
        u_end();
        return;
    }
    cv_rect(LN_HEAD, 1, 1, (int32_t)h - 2, C_LINE2);   /* the playhead */
    if (c->ev) {
        piece_cursor(c, &cur);
        while (piece_next(&cur, &n)) {          /* (one pass: the part's range, and the notes in the window) */
            uint32_t e = n.tick + (n.dur ? n.dur : 1u);
            if (n.pitch < lo) lo = n.pitch;
            if (n.pitch > hi) hi = n.pitch;
            if (e <= w0 || n.tick >= w0 + LN_TICKS || nv >= 40u) continue;
            vis[nv].x0 = (uint16_t)(n.tick > w0 ? (n.tick - w0) * LN_W / LN_TICKS : 0u);
            vis[nv].x1 = (uint16_t)((e - w0) * LN_W / LN_TICKS);
            vis[nv].pitch = n.pitch;
            vis[nv].when = (uint8_t)(e <= t ? 0u : n.tick <= t ? 1u : 2u);   /* played, sounding, coming */
            nv++;
        }
    }
    if (hi < lo) { lo = 60u; hi = 60u; }
    for (k = 0; k < nv; k++) {
        int32_t x0 = vis[k].x0, x1 = vis[k].x1, room = (int32_t)h - 8,
                yy = 2 + (hi > lo ? (int32_t)((hi - vis[k].pitch) * (uint32_t)room / (hi - lo)) : room / 2);
        uint16_t cc = !heard ? C_DIM2 : vis[k].when == 0u ? ui_mix(col, 6u) : vis[k].when == 1u ? col : ui_mix(col, 12u);
        if (x1 > LN_W) x1 = LN_W;
        if (x1 - x0 < 2) x1 = x0 + 2;
        if (x1 > x0) cv_rect(x0, vis[k].when == 1u ? yy - 1 : yy, x1 - x0 - 1 > 0 ? x1 - x0 - 1 : 1, vis[k].when == 1u ? 6 : 4, cc);
    }
    u_end();
}

static void ui_player(uint32_t dirty, const ui_player_t *p)
{
    char b[40], t[8], pt[16];
    const ui_evo_t *ev = p->rec ? 0 : p->evo;  /* (US-88) */
    uint32_t ch, r, items = p->nch < PIECE_MAX_CH ? p->nch + 1u : p->nch,
             y0 = p->rec ? PL_SECT_Y + 1u : 2u,  /* (US-110: no top line; recording keeps its red REC header) */
             bot = p->rec ? UI_KB_Y : PL_SLIDE_Y,   /* (US-111: the song's slider under the parts) */
             pitch = (bot - y0) / (items ? items : 1u), rows = items;   /* (US-109) every part in sight, rows as tall
                                                 * as the room gives (20 px at most, 17 with sections and 8 parts) */
    if (pitch > (p->rec ? PL_ROW : 22u)) pitch = p->rec ? PL_ROW : 22u;   /* (US-110: rows taller, the top theirs) */
    if (dirty & D_ALL) u_clear();
    /* (US-110, the user: "unneccessary stuff in the top like EVOLVE GROW WARM that can be removed completely .. remove
     * NEXT IN 5 BARS line from top .. just flash it for few seconds in the bottom"): EVOLVE draws no top line; the
     * move just made flashes on the footer (composer.c) and the parts take the whole screen */
    (void)ui_evo_top;
    if (p->rec && (dirty & (D_ALL | D_HEAD | D_POS))) {   /* (US-110, the user: "the top section items can be dynamically
                                                 * shown in the bottom of the screen or on adhoc if required": only
                                                 * recording keeps the header; the section flashes on the footer) */   /* the header: the song, what is left of it (the tempo is on the knob bar) */
        uint32_t el, lf, fr;
        char tm[12];
        ui_clock(p, &el, &lf, &fr);
        ui_mmss(tm, sizeof tm, "-", lf);
        if (p->tag) ui_fmt(b, sizeof b, tm[0] ? "%s  %s" : "%s", p->tag, tm);
        else ui_fmt(b, sizeof b, "%s", tm);
        if (p->rec) u_head_slim(p->rec == 1u ? "IN" : "REC", C_REC, C_INK, p->big ? p->big : p->name, b);   /* (US-109: no
                                                 * triangle: the chip says PLAY / STOP; the name gets the room) */
        else u_head_slim(p->playing ? p->loop == 3u ? "EVOLVE" : p->loop == 2u ? "SONG" : p->loop ? "LOOP" : "PLAY" : "STOP",   /* (US-87: 3) */ p->playing ? C_ACC : C_LIFT, p->playing ? C_INK : C_SUB,
                    p->big ? p->big : p->name, b);   /* (US-71: a new take said in the title's place) */
        u_begin(6, PL_HEAD_H, 228, 2, C_LINE2); /* the song's progress: a thin line under the header */
        cv_rect(0, 0, (int32_t)(fr * 228u / 256u), 2, C_ACC);
        u_end();
    }
    (void)ui_sections;
    if (!p->rec && (dirty & (D_ALL | D_HEAD | D_POS | D_STRIPS))) {   /* (US-111, the user: "the parts to appear from top
                                                 * of the screen and end with the slider / progress of the song and then
                                                 * rest of the bottom content") */
        uint32_t el, lf, fr;
        ui_clock(p, &el, &lf, &fr);
        u_begin(0, PL_SLIDE_Y, 240, UI_KB_Y - PL_SLIDE_Y, C_BG);
        ui_slider(10, 230, 3, fr);
        u_end();
    }
    if (dirty & (D_ALL | D_STRIPS)) {
        if (y0 + rows * pitch < bot) { u_begin(0, y0 + rows * pitch, 240, bot - y0 - rows * pitch, C_BG); u_end(); }
        for (r = 0; r < rows; r++) {
            int heard, on;
            int32_t ty = ((int32_t)pitch - 18) / 2;
            ch = r;
            heard = p->solo ? (int)(p->solo >> ch & 1u) : !(p->mute >> ch & 1u), on = ch == p->sel && !p->add;
            u_begin(0, y0 + r * pitch, 240, pitch, C_BG);
            if (ch < p->nch) {
                uint16_t bg = on ? C_LIFT : C_BG;
                if (on) cv_rrect(4, 0, 232, (int32_t)pitch, 5, C_LIFT);
                if (ev && ch == ev->ch && ev->pulse)   /* (US-88) the part that just changed, lit in its colour */
                    cv_rrect(4, 0, 232, (int32_t)pitch, 5, bg = ui_mix(role_c(p->role[ch]), ev->pulse == 2u ? 9u : 5u));
                ui_light(8, 0, pitch, role_c(p->role[ch]), heard, (int)(p->act >> ch & 1u));
                ui_fmt(b, sizeof b, "%u", ch + 1u);
                u_text(16, ty + 2, 12, &UI_XS, b, on ? C_ACC : C_LAB, 0);
                if (ev && ch == ev->ch && ev->osnd < 255u && !(p->mute >> ch & 1u)) {   /* (US-88) a sound move: OLD -> NEW, a while */
                    const char *o = sound_name(ev->osnd), *n2 = sound_name(ev->nsnd);
                    const felucca_font_t *f = text_w(&UI_S, o) + text_w(&UI_S, n2) + 20 <= 180 ? &UI_S : &UI_XS;
                    int32_t x = 28 + text_w(f, o) + 4, k;
                    u_text(28, f == &UI_S ? ty : ty + 1, 120, f, o, C_TXT, 0);
                    if (x > 150) x = 150;
                    cv_rect(x, (int32_t)pitch / 2 - 1, 9, 2, C_ACC);   /* (an arrow: the font has none) */
                    for (k = 0; k < 4; k++) cv_rect(x + 8 + k, (int32_t)pitch / 2 - 4 + k, 1, 8 - 2 * k, C_ACC);
                    u_text(x + 16, f == &UI_S ? ty : ty + 1, 196 - x, f, n2, C_ACC, 0);
                    u_end();
                    continue;
                }
                {                               /* (COUNTER in UI_XS: whole) */
                    const felucca_font_t *rf = text_w(&UI_S, ROLE_NAME[p->role[ch]]) > 68 ? &UI_XS : &UI_S;
                    u_text(30, rf == &UI_S ? ty : ty + 2, 68, rf, ROLE_NAME[p->role[ch]], on ? C_ACC : heard ? C_TXT : C_LAB, 0);
                }
                u_end();
                ui_lane(p, ch, y0 + r * pitch, pitch, bg);
                if (p->solo >> ch & 1u) {
                    u_begin(LN_X + LN_W, y0 + r * pitch, 240 - LN_X - LN_W, pitch, bg);
                    u_text(0, ty + 2, 240 - LN_X - LN_W, &UI_XS, "S", C_ACC, 1);
                    u_end();
                }
                continue;
            } else if (ch == p->nch) {          /* (US-85) one more part, always in sight: SELECT on to it, then a key */
                if (p->add) cv_rrect(4, 0, 232, (int32_t)pitch, 5, C_LIFT);
                u_text(16, ty, 200, &UI_S, "+ NEW PART", p->add ? C_ACC : C_LAB, 0);
            }
            u_end();
        }
    } else if (dirty & (D_LANE | D_ACT)) {      /* (US-108 / US-109) the lights, the lanes as the song moves: only they */
        for (r = 0; r < rows && r < p->nch; r++) {
            int heard = p->solo ? (int)(p->solo >> r & 1u) : !(p->mute >> r & 1u), on = r == p->sel && !p->add,
                ev_lit = ev && r == ev->ch && ev->pulse;
            uint16_t bg = ev_lit ? ui_mix(role_c(p->role[r]), ev->pulse == 2u ? 9u : 5u) : on ? C_LIFT : C_BG;
            if (ev && r == ev->ch && ev->osnd < 255u && !(p->mute >> r & 1u)) continue;   /* (the sound move's row stays as it is) */
            if (dirty & D_ACT) {
                u_begin(8, y0 + r * pitch + 2u, 6, pitch - 4u, bg);
                ui_light(0, -2, pitch, role_c(p->role[r]), heard, (int)(p->act >> r & 1u));
                u_end();
            }
            if (dirty & D_LANE) ui_lane(p, r, y0 + r * pitch, pitch, bg);
        }
    }
    if (p->br && (dirty & (D_ALL | D_STRIPS | D_HEAD | D_FOOT))) {   /* (US-72) the browser: category, then the sound */
        u_begin(0, UI_KB_Y, 240, 240u - UI_KB_Y, C_BG);
        cv_rect(8, 0, 224, 1, C_LINE2);
        u_text(4, 3, 232, &UI_M, p->br, C_ACC, 1);
        u_text(4, 23, 232, &UI_L, sound_name(p->sound[p->sel]), C_TXT, 1);
        u_end();
        return;
    }
    if (dirty & (D_ALL | D_STRIPS | D_HEAD | D_FOOT)) {
        ui_fmt(pt, sizeof pt, "PART %u", p->sel + 1u);
        ui_fmt(t, sizeof t, "%u", p->tempo_x10 / 10u);
        {
            const char *const lab[4] = {p->k1l ? p->k1l : pt, p->k2l ? p->k2l : "TEMPO", p->k3l, p->k4l},
                              *const val[4] = {p->k1l ? p->k1v : ROLE_NAME[p->role[p->sel]], p->k2l ? p->k2v : t, p->k3v, p->k4v};
            u_knobs(lab, val);
        }
    }
    if (dirty & (D_ALL | D_FOOT)) u_foot(p->status, ev ? C_TXT : C_SUB);   /* (US-88: what to press, white) */
}

/* US-89 (SPEC decision 114) FX: the selected channel's MIX, a page of four knobs: the header names the page and the
 * channel (`MIX · 2 BASS`), a row of the channels (SELECT moves the amber one), then a cell a knob, left to right as
 * KNOB1..4: its name, its value large, a bar (from the middle for PAN / BASS / TREBLE); FILTER's two cells are wide.
 * The footer says what to press (`KEYS PLAY · FX PAGE · SEL PART`) unless something was just said */
typedef struct {
    const char *status;
    uint32_t ch, role, sound, page;
    const uint8_t *v;                           /* the channel's effects (fx.c FX_*) */
    uint32_t vol, pan, nch;
    const uint8_t *roles;
    const char *song[5];                        /* (US-91) the SONG page: DENSITY CHORDS ENERGY SWING as shown, GROOVE */
    int32_t sbar[4];                            /* their bars, 0..1000 (ENERGY -1000..1000, from the middle) */
    uint32_t made;                              /* a song composed here (else the morphs show "-") */
    const uint8_t *env;                         /* (US-101) the ENVELOPE page: ATTACK DECAY SUSTAIN RELEASE as heard, 0..127 */
    uint32_t env_lock;                          /* its sound shapes itself (a kit, FM6): "-" */
} ui_fx_t;
#define UI_FX_HINT "KEYS PLAY \xC2\xB7 FX PAGE \xC2\xB7 SEL PART"   /* (US-105: the keys play here) */
#define UI_SONG_HINT "FX NEXT PAGE \xC2\xB7 PRESETS GROOVE"
static const char *const FX_PAGE_NAME[5] = {"MIX", "EFFECTS", "FILTER", "ADSR", "SONG"};
static const char *const FX_KNOB_NAME[5][4] = {{"VOLUME", "PAN", "BASS", "TREBLE"}, {"SPACE", "ECHO", "WIDTH", "DRIVE"},
                                              {"CUTOFF", "RESONANCE", "", ""}, {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"},
                                              {"DENSITY", "CHORDS", "ENERGY", "SWING"}};
/* knob k of page pg: its value as shown, where its bar ends (0..1000), from the middle or not */
static void fx_cell(const ui_fx_t *f, uint32_t pg, uint32_t k, char *b, uint32_t max, int32_t *bar, int *mid)
{
    static const uint8_t F[3][4] = {{0, 0, FX_BASS, FX_TREB}, {FX_REV, FX_DLY, FX_CHO, FX_DRIVE}, {FX_CUT, FX_RESO, 0, 0}};
    uint32_t fx;
    *mid = 0;
    if (pg == 4u) { ui_fmt(b, max, "%s", f->song[k]); *bar = f->sbar[k]; *mid = k == 2u; return; }   /* (US-91) */
    if (pg == 3u) {                             /* (US-101) the envelope: as heard, or "-" (the sound shapes itself) */
        if (f->env_lock) { ui_fmt(b, max, "-"); *bar = 0; return; }
        ui_fmt(b, max, "%u", f->env[k]); *bar = (int32_t)f->env[k] * 1000 / 127;
        return;
    }
    fx = F[pg][k];
    if (!pg && k == 0u) { ui_fmt(b, max, "%u", f->vol); *bar = (int32_t)f->vol * 1000 / 127; return; }
    if (!pg && k == 1u) {
        int32_t p = (int32_t)f->pan - 64, st = p > 0 ? (p * 50 + 31) / 63 : -((-p * 50 + 32) / 64);
        if (!st) ui_fmt(b, max, "C");
        else ui_fmt(b, max, "%s%u", st < 0 ? "L" : "R", (uint32_t)(st < 0 ? -st : st));
        *bar = st * 10; *mid = 1;
        return;
    }
    if (fx == FX_BASS || fx == FX_TREB) {
        int32_t d = (int8_t)f->v[fx];
        if (d) ui_fmt(b, max, "%s%u", d < 0 ? "-" : "+", (uint32_t)(d < 0 ? -d : d));
        else ui_fmt(b, max, "0");
        *bar = d * 1000 / FX_EQ_DB; *mid = 1;
        return;
    }
    ui_fmt(b, max, "%u", f->v[fx]);
    *bar = (int32_t)f->v[fx] * 1000 / FX_MAX[fx];
}

static void ui_fx(uint32_t dirty, const ui_fx_t *f)
{
    char b[40];
    uint32_t k, pg = f->page < 5u ? f->page : 0u, r = f->role < ROLE_COUNT ? f->role : ROLE_OTHER, nk = pg == 2u ? 2u : 4u;
    if (dirty & D_ALL) u_clear();
    if (pg == 4u && (dirty & (D_ALL | D_HEAD | D_STRIPS))) {   /* (US-91) the SONG page: the whole song, no channel */
        u_head("FX", C_ACC, C_INK, "SONG", "5/5", 0);
        u_begin(0, 30, 240, 50, C_BG);          /* GROOVE: PRESETS, large, where the channels are on the other pages */
        u_text(8, 2, 224, &UI_S, "GROOVE \xC2\xB7 PRESETS", C_TXT, 1);
        u_text(8, 20, 224, &UI_L, f->song[4], f->made ? C_ACC : C_SUB, 1);
        u_end();
        r = ROLE_LEAD;
    } else if (dirty & (D_ALL | D_HEAD)) {
        ui_fmt(b, sizeof b, "%s \xC2\xB7 %u %s", FX_PAGE_NAME[pg], f->ch + 1u, ROLE_NAME[r]);
        ui_fmt(b + 32, 8, "%u/5", pg + 1u);
        u_head("FX", C_ACC, C_INK, b, b + 32, 0);
        u_begin(0, 30, 240, 50, C_BG);          /* the channels: SELECT moves the amber one */
        for (k = 0; k < f->nch && k < PIECE_MAX_CH; k++) {
            char n[4];
            int32_t x = 120 - (int32_t)f->nch * 14 + (int32_t)k * 28;
            ui_fmt(n, sizeof n, "%u", k + 1u);
            if (k == f->ch) cv_rrect(x, 0, 26, 24, 8, C_ACC);
            else cv_rrect(x, 0, 26, 24, 8, C_CARD);
            u_text(x, 3, 26, &UI_S, n, k == f->ch ? C_INK : role_c(f->roles[k]), 1);
        }
        u_text(8, 30, 224, &UI_S, sound_name(f->sound), C_TXT, 1);
        u_end();
    }
    if (dirty & (D_ALL | D_HEAD | D_STRIPS)) {
        int32_t cw = (int32_t)(240u / nk), half;
        for (half = 0; half < 2; half++) {      /* (two strips: a canvas is at most 64 rows) */
            u_begin(0, half ? 152u : 88u, 240, 64, C_BG);
            if (!half) cv_rect(8, 0, 224, 1, C_LINE2);
            for (k = 0; k < nk; k++) {
                int32_t x = (int32_t)k * cw, bar, bw = cw - 16, bx = x + 8;
                int mid;
                fx_cell(f, pg, k, b, sizeof b, &bar, &mid);
                if (k) cv_rect(x, half ? 0 : 10, 1, half ? 40 : 54, C_CARD);
                if (!half) {
                    int32_t lx = k ? x - 1 : 0, lw = k ? cw + 2 : cw + 1;   /* (US-107: the whole cell: SUSTAIN whole) */
                    u_text(lx, 10, lw, u_fit(FX_KNOB_NAME[pg][k], lw, 1), FX_KNOB_NAME[pg][k], C_LAB, 1);
                    u_text(x + 2, 34, cw - 4, &UI_L, b, C_ACC, 1);
                    continue;
                }
                cv_rrect(bx, 8, bw, 6, 3, C_LIFT);
                if (mid) {                      /* (from the middle: left / cut, right / boost) */
                    int32_t c = bx + bw / 2, e = c + bar * (bw / 2) / 1000;
                    if (e != c) cv_rrect(e < c ? e : c, 8, (e < c ? c - e : e - c) + 1, 6, 3, role_c(r));
                    cv_rect(c - 1, 4, 2, 14, C_TXT);
                } else if (bar > 0) cv_rrect(bx, 8, 6 + (bw - 6) * bar / 1000, 6, 3, role_c(r));
                ui_fmt(b, sizeof b, "KNOB%u", k + 1u);
                u_text(x + 2, 24, cw - 4, &UI_XS, b, C_SUB, 1);
            }
            u_end();
        }
    }
    if (dirty & (D_ALL | D_FOOT)) u_foot(f->status && f->status[0] ? f->status : pg == 4u ? UI_SONG_HINT : UI_FX_HINT, C_TXT);
}

static const char *const NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const GRID_NAME[4] = {"1/32", "1/16", "1/8", "1/4"};

typedef struct {
    const char *status;
    const uint8_t *piece;                       /* checked (piece_view) */
    uint32_t ch, role, tick, grid, gi, low;     /* cursor tick, grid ticks + its name's index, the lowest row's pitch */
    uint32_t len, vel, has, pitch;              /* the note under the cursor (has) or the next new one's length, velocity */
    uint32_t edited;
} ui_edit_t;

/* note length in grid names where it is one, else in ticks */
static void ui_len(char *b, uint32_t max, uint32_t len)
{
    static const uint16_t T[6] = {12, 24, 48, 96, 192, 384};
    static const char *const N[6] = {"1/32", "1/16", "1/8", "1/4", "1/2", "1/1"};
    uint32_t i;
    for (i = 0; i < 6u; i++) if (len == T[i]) { ui_fmt(b, max, "%s", N[i]); return; }
    ui_fmt(b, max, "%uT", len);
}

static void ui_edit(uint32_t dirty, const ui_edit_t *e)
{
    char b[48], l[12], v[8], nt[8];
    uint32_t page = e->tick - e->tick % (ROLL_STEPS * e->grid), i;
    uint16_t rc = role_c(e->role), dimc = mix565(C_BG, rc, 7);
    if (dirty & D_ALL) u_clear();
    if (dirty & (D_ALL | D_HEAD | D_ROLL)) {
        char r[24];
        ui_fmt(r, sizeof r, "%u %s%s", e->ch + 1u, ROLE_NAME[e->role], e->edited ? " *" : "");
        ui_fmt(b, sizeof b, "BAR %u  %s", e->tick / (4u * PIECE_PPQ) + 1u, GRID_NAME[e->gi]);
        u_head("EDIT", C_ACC, C_INK, r, b, 0);
    }
    if (dirty & (D_ALL | D_ROLL)) {
        piece_view_t pv;
        piece_cur_t c;
        piece_note_t n;
        uint32_t end = page + ROLL_STEPS * e->grid;
        for (i = 0; i < ROLL_KEYS; i++) {       /* rows, top = highest */
            uint32_t p = e->low + ROLL_KEYS - 1u - i, k = p % 12u;
            int black = k == 1u || k == 3u || k == 6u || k == 8u || k == 10u;
            lcd_fill(ROLL_X, ROLL_Y + i * ROLL_H, ROLL_STEPS * ROLL_W, ROLL_H, black ? C_CARD : C_BG);
            lcd_fill(0, ROLL_Y + i * ROLL_H, ROLL_X, ROLL_H, C_BG);
            if (k == 0u) lcd_fill(8, ROLL_Y + i * ROLL_H + 1u, 12, ROLL_H - 2u, C_DIM2);   /* C rows marked at the left */
        }
        for (i = 0; i < ROLL_STEPS; i++) {
            uint32_t t = page + i * e->grid;
            if (t % PIECE_PPQ == 0u) lcd_fill(ROLL_X + i * ROLL_W, ROLL_Y, 1, ROLL_KEYS * ROLL_H, C_LINE2);
        }
        lcd_fill(ROLL_X + (e->tick - page) / e->grid * ROLL_W, ROLL_Y, ROLL_W, ROLL_KEYS * ROLL_H, C_LIFT);
        piece_view(e->piece, &pv);
        piece_cursor(&pv.ch[e->ch], &c);
        while (piece_next(&c, &n) && n.tick < end) {
            uint32_t s0, s1;
            if (n.tick + n.dur <= page || n.pitch < e->low || n.pitch >= e->low + ROLL_KEYS) continue;
            s0 = n.tick > page ? (n.tick - page) / e->grid : 0u;
            s1 = (n.tick + n.dur - 1u < end ? n.tick + n.dur - 1u - page : end - 1u - page) / e->grid;
            lcd_fill(ROLL_X + s0 * ROLL_W + 1u, ROLL_Y + (e->low + ROLL_KEYS - 1u - n.pitch) * ROLL_H + 1u,
                     (s1 - s0 + 1u) * ROLL_W - 1u, ROLL_H - 1u, n.tick >= page ? rc : dimc);
        }
    }
    if (dirty & (D_ALL | D_ROLL | D_FOOT)) {
        ui_len(l, sizeof l, e->len);
        ui_fmt(v, sizeof v, "%u", e->vel);
        if (e->has) ui_fmt(nt, sizeof nt, "%s%u", NOTE_NAME[e->pitch % 12u], e->pitch / 12u - 1u);
        else ui_fmt(nt, sizeof nt, "NEW");
        {
            const char *const lab[4] = {"GRID", "LENGTH", "VEL", "NOTE"}, *const val[4] = {GRID_NAME[e->gi], l, v, nt};
            u_knobs(lab, val);
        }
        u_foot(e->status, C_SUB);
    }
}

typedef struct {
    const char *status;
    const uint8_t *piece, *role;                /* checked (piece_view) */
    const uint32_t *at;                         /* each channel's own tick playing (0xFFFFFFFF: stopped) */
    const piece_note_t *notes;                  /* the cursor step's first notes (n of them, ST_CHORD at most shown) */
    uint32_t ch, base, step, n, len, vel, edited;
} ui_steps_t;

static void ui_steps(uint32_t dirty, const ui_steps_t *s)
{
    char b[48];
    uint32_t page = s->step / ST_PAGE, t0 = s->base + page * ST_PAGE * ST_TICKS, ch, i, o;
    const uint8_t *rec = s->piece + PIECE_HDR + s->ch * PIECE_CHREC;
    piece_view_t v;
    piece_view(s->piece, &v);
    if (dirty & D_ALL) u_clear();
    if (dirty & (D_ALL | D_HEAD | D_ROLL)) {
        char r[24];
        ui_fmt(r, sizeof r, "%u %s%s", s->ch + 1u, ROLE_NAME[s->role[s->ch]], s->edited ? " *" : "");
        ui_fmt(b, sizeof b, "%u-%u", page * ST_PAGE + 1u, page * ST_PAGE + ST_PAGE);
        u_head("STEPS", C_ACC, C_INK, r, b, 0);
        u_begin(0, ST_Y, ST_X, PIECE_MAX_CH * ST_H, C_BG);
        for (ch = 0; ch < PIECE_MAX_CH; ch++) {
            ui_fmt(b, sizeof b, "%u", ch + 1u);
            if (ch < v.nch) cv_rrect(15, (int32_t)(ch * ST_H) + 3, 3, 7, 1, role_c(s->role[ch]));
            u_text(3, (int32_t)(ch * ST_H), 10, &UI_XS, b, ch == s->ch ? C_ACC : ch < v.nch ? C_SUB : C_CARD, 0);
        }
        u_end();
    }
    if (dirty & (D_ALL | D_ROLL | D_POS)) {
        uint32_t x = ST_X + s->step % ST_PAGE * ST_W, y = ST_Y + s->ch * ST_H;
        lcd_fill(ST_X, ST_Y, ST_PAGE * ST_W + 1u, PIECE_MAX_CH * ST_H + 1u, C_BG);
        for (ch = 0; ch < PIECE_MAX_CH; ch++) {
            uint8_t cell[ST_PAGE];
            uint16_t rc = ch < v.nch ? role_c(s->role[ch]) : C_BG;
            steps_row(&v, ch, t0, cell);
            for (i = 0; i < ST_PAGE; i++) {
                uint32_t t = t0 + i * ST_TICKS;
                uint16_t c = ch >= v.nch || t >= v.len_ticks ? C_BG : cell[i] == 2u ? rc : cell[i] ? mix565(C_BG, rc, 6) : i % 4u ? C_CARD : C_LIFT;
                if (c != C_BG && s->at[ch] >= t && s->at[ch] < t + ST_TICKS) c = cell[i] ? mix565(c, C_TXT, 8) : C_PLAY;
                lcd_fill(ST_X + i * ST_W + 1u, ST_Y + ch * ST_H + 1u, ST_W - 1u, ST_H - 1u, c);
            }
        }
        lcd_fill(x, y, ST_W + 1u, 1, C_TXT);    /* the cursor */
        lcd_fill(x, y + ST_H, ST_W + 1u, 1, C_TXT);
        lcd_fill(x, y, 1, ST_H, C_TXT);
        lcd_fill(x + ST_W, y, 1, ST_H, C_TXT);
        if (s->at[s->ch] >= s->base && s->at[s->ch] < s->base + PIECE_MAX_STEPS * ST_TICKS)
            ui_fmt(b, sizeof b, "PLAY %u", (s->at[s->ch] - s->base) / ST_TICKS + 1u);
        else
            b[0] = 0;
        u_begin(160, ST_INFO_Y + 28u, 80, 18, C_BG);
        u_text(0, 1, 74, &UI_S, b, C_PLAY, 2);
        u_end();
    }
    if (dirty & (D_ALL | D_ROLL | D_FOOT)) {
        char ln[8], vl[8], lp[8];
        ui_fmt(b, sizeof b, "STEP %u ", s->step + 1u);
        for (i = 0; i < s->n && i < ST_CHORD; i++) {
            for (o = 0; b[o]; o++) {}
            ui_fmt(b + o, sizeof b - o, " %s%u", NOTE_NAME[s->notes[i].pitch % 12u], s->notes[i].pitch / 12u - 1u);
        }
        for (o = 0; b[o]; o++) {}
        ui_fmt(b + o, sizeof b - o, "%s", !s->n ? " -" : s->n > ST_CHORD ? " +" : "");
        u_begin(0, ST_INFO_Y, 240, 26, C_BG);
        cv_rrect(4, 0, 232, 25, 8, C_CARD);
        {                                       /* (US-109: a chord whole: the large type when it fits, else smaller) */
            const felucca_font_t *f = text_w(&UI_M, b) <= 160 ? &UI_M : u_fit(b, 160, 1);
            u_text(12, f == &UI_M ? 3 : 5, 160, f, b, C_TXT, 0);
        }
        if (s->n && s->notes[0].slide) u_pill(178, 4, &UI_XS, "SLIDE", C_ACC, C_INK, C_ACC);
        u_end();
        ui_fmt(b, sizeof b, "SWING %u", rec[PIECE_CH_SWING]);   /* (US-107: LOOP is on the knob bar; SWING whole, larger) */
        u_begin(0, ST_INFO_Y + 28u, 160, 18, C_BG);
        u_text(12, 1, 148, &UI_S, b, C_SUB, 0);
        u_end();
        ui_fmt(ln, sizeof ln, "%u", s->len);
        ui_fmt(vl, sizeof vl, "%u", s->vel);
        if (rec[PIECE_CH_STEPS]) ui_fmt(lp, sizeof lp, "%u", rec[PIECE_CH_STEPS]);
        else ui_fmt(lp, sizeof lp, "OFF");
        ui_fmt(b, sizeof b, "PART %u", s->ch + 1u);
        {
            const char *const lab[4] = {b, "LENGTH", "VEL", "LOOP"}, *const val[4] = {ROLE_NAME[s->role[s->ch]], ln, vl, lp};
            u_knobs(lab, val);
        }
    }
    if (dirty & (D_ALL | D_FOOT)) u_foot(s->status, C_SUB);
}
