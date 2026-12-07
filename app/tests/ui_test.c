/* SPDX-License-Identifier: GPL-3.0-only */
/* ui_test: the screens' formatter (the device has no printf): every format, truncation never past the buffer; the
 * sections strip and the EDIT roll at their edges (what they draw, recorded) */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#define APP_NAME "COMPOSER"
#include "piece.h"
typedef struct { uint32_t id, seq, len, first, span; char name[25]; } lib_entry_t;
static uint16_t fb[240 * 240];                  /* the screen: fills and canvas blits paint it (clipped to 240 x 240) */
static uint32_t widest;                         /* the widest fill's right edge */
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
    if (x + w > widest) widest = x + w;
    for (j = y; j < y + h && j < 240u; j++)
        for (i = x; i < x + w && i < 240u; i++) fb[j * 240u + i] = c;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)   /* (byte-swapped, as the panel) */
{
    uint32_t i, j;
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++) fb[(y + j) * 240u + x + i] = (uint16_t)(px[j * w + i] >> 8 | px[j * w + i] << 8);
}
static void lcd_sync(void) {}
#define DINGHY_HOST                             /* (the canvas in plain memory, as host mode has it) */
#include "gfx.c"                                /* the real canvas and fonts (Inter, ui_font.h) */
#undef DINGHY_HOST
enum { FX_REV, FX_DLY, FX_CHO, FX_CUT, FX_RESO, FX_DRIVE, FX_BASS, FX_TREB, FX_N };   /* (fx.c's: the FX page; not drawn here) */
static const uint8_t FX_MAX[FX_N] = {127, 127, 127, 127, 10, 127, 0, 0};
#define FX_EQ_DB 12
static uint32_t lib_count(void) { return 0; }
static const lib_entry_t *lib_entry(uint32_t i) { (void)i; return 0; }
static uint32_t lib_free(void) { return 0; }
#define LIB_SECT 73u
#define LIB_SECTOR 4096u
static uint8_t pread_hdr[PIECE_HDR];            /* (US-68) what the stub library's piece header holds; pread_rc its answer */
static int pread_rc;
static int lib_pread(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n)
{
    (void)i;
    if (pread_rc) return pread_rc;
    if (off + n > sizeof pread_hdr) return -3;
    memcpy(dst, pread_hdr + off, n);
    return 0;
}
static const char *gen_style_name(uint32_t s)
{
    static const char *const N[] = {"POP", "ROCK", "HOUSE", "TECHNO", "TRAP", "BOOMBAP", "LOFI", "FUNK", "JAZZ", "REGGAE", "BOSSA", "CINEMA"};
    return s < 12u ? N[s] : 0;
}
static const char *sound_name(uint32_t id) { (void)id; return ""; }
static const uint32_t sound_count = 0;          /* (US-98 footer: the type and the sound; none here) */
static const char *const CAT_NAME[1] = {""};
static const uint8_t sound_cat[1] = {0};
#define PL_NONE 255u
#include "edit.c"
#include "steps.c"                              /* (STEPS draws its rows) */

static char drawn[64][32];                      /* the text drawn (ui.c's host log line, caught) */
static uint32_t ndrawn, fm1_ms;
static int ui_log(const char *fmt, ...)
{
    va_list a;
    const char *s;
    va_start(a, fmt);
    (void)va_arg(a, unsigned); (void)va_arg(a, unsigned); (void)va_arg(a, unsigned); (void)va_arg(a, unsigned);
    s = va_arg(a, const char *);
    va_end(a);
    if (ndrawn < 64u) { strncpy(drawn[ndrawn], s, 31); drawn[ndrawn++][31] = 0; }
    return 0;
}
#define DINGHY_HOST
#define printf ui_log
#include "ui.c"
#undef printf
#undef DINGHY_HOST

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int was_drawn(const char *s) { uint32_t i; for (i = 0; i < ndrawn; i++) if (!strcmp(drawn[i], s)) return 1; return 0; }

static void strip_and_roll_edges(void)
{
    static uint8_t sect[6 * PIECE_SECT], pc[PIECE_HDR + PIECE_CHREC + 6 + 4];
    piece_view_t v;
    ui_player_t p;
    ui_edit_t e;
    uint32_t i;
    memset(&v, 0, sizeof v);
    memset(&p, 0, sizeof p);
    for (i = 0; i < 6u; i++) memcpy(sect + i * PIECE_SECT + 4, "AAA", 3);   /* "1 AAA" .. "5 AAA": 40 px, 10 between */
    v.nsect = 6;
    v.sect = sect;
    p.v = &v;
    p.sec = p.queued = PL_NONE;
    ndrawn = 0;
    ui_sections(&p, 202);
    {                                           /* the pills that fit in 236 px are drawn, from the first; the next is not */
        int32_t x = 6, k = 0;
        char nm[8];
        for (i = 0; i < 6u; i++) {
            ui_fmt(nm, sizeof nm, "%u AAA", i + 1u);
            if (x + text_w(&UI_XS, nm) + 14 > 236) break;
            x += text_w(&UI_XS, nm) + 18;
            k++;
            CHECK(was_drawn(nm), "%s fits (ends at %d): drawn", nm, x - 4);
        }
        CHECK(k >= 4 && k < 6, "4 or 5 of the 6 fit: %d", k);
        ui_fmt(nm, sizeof nm, "%u AAA", (uint32_t)k + 1u);
        CHECK(!was_drawn(nm), "%s does not fit: not drawn", nm);
    }
    memset(pc, 0, sizeof pc);                   /* one note, 0..384: it ends where the roll's 2nd page starts */
    memcpy(pc, "F1P1", 4); pc[4] = 1; pc[5] = 1; pc[8] = 0xB0; pc[9] = 4; pc[10] = 96; pc[13] = 3;   /* 1200, 96 PPQ, 768 */
    pc[PIECE_HDR] = ROLE_LEAD; pc[PIECE_HDR + 2] = 100; pc[PIECE_HDR + 3] = 64; pc[PIECE_HDR + 8] = 1; pc[PIECE_HDR + 12] = PIECE_HDR + PIECE_CHREC;
    pc[PIECE_HDR + PIECE_CHREC + 3] = 1; pc[PIECE_HDR + PIECE_CHREC + 4] = 60; pc[PIECE_HDR + PIECE_CHREC + 5] = 100;   /* dur 256+128 */
    pc[PIECE_HDR + PIECE_CHREC + 2] = 128;
    pc[40] = sizeof pc;
    memset(&e, 0, sizeof e);
    e.status = ""; e.piece = pc; e.tick = 384; e.grid = 24; e.gi = 1; e.low = 53; e.len = 24; e.vel = 100;
    widest = 0;
    ui_edit(D_ALL, &e);
    CHECK(widest <= 240u, "a note ending at the page's start is not drawn on it: %u", widest);
}

/* 30 (STEPS grid): the cursor moved off step 16 leaves no white edge behind: the grid's clear spans its right border */
static void steps_cursor_leaves_no_trail(void)
{
    static uint8_t pc[PIECE_HDR + PIECE_CHREC + 6 + 4];
    static const uint8_t role[PIECE_MAX_CH] = {ROLE_LEAD};
    uint32_t at[PIECE_MAX_CH], x = ST_X + ST_PAGE * ST_W;   /* step 16's right edge: 232 */
    ui_steps_t u;
    memset(at, 0xFF, sizeof at);
    memset(pc, 0, sizeof pc);
    memcpy(pc, "F1P1", 4); pc[4] = 1; pc[5] = 1; pc[8] = 0xB0; pc[9] = 4; pc[10] = 96; pc[13] = 3;
    pc[PIECE_HDR] = ROLE_LEAD; pc[PIECE_HDR + 2] = 100; pc[PIECE_HDR + 3] = 64; pc[PIECE_HDR + 8] = 1; pc[PIECE_HDR + 12] = PIECE_HDR + PIECE_CHREC;
    pc[PIECE_HDR + PIECE_CHREC + 3] = 1; pc[PIECE_HDR + PIECE_CHREC + 4] = 60; pc[PIECE_HDR + PIECE_CHREC + 5] = 100;
    pc[PIECE_HDR + PIECE_CHREC + 2] = 128;
    pc[40] = sizeof pc;
    memset(&u, 0, sizeof u);
    u.status = ""; u.piece = pc; u.role = role; u.at = at; u.len = 24; u.vel = 100;
    u.step = 15;
    ui_steps(D_ALL, &u);
    CHECK(fb[ST_Y * 240u + x] == C_TXT, "the cursor on step 16 draws its right edge at x %u", x);
    u.step = 14;
    fb[(ST_Y + PIECE_MAX_CH * ST_H + 2u) * 240u + ST_X + 5u] = 0x1234u;   /* below the 8 rows: the footer's */
    ui_steps(D_POS, &u);
    CHECK(fb[(ST_Y + PIECE_MAX_CH * ST_H + 2u) * 240u + ST_X + 5u] == 0x1234u, "the grid redraws its 8 rows, nothing below");
    CHECK(fb[ST_Y * 240u + x] == C_BG && fb[(ST_Y + ST_H / 2u) * 240u + x] == C_BG,
          "the cursor moved to step 15: step 16's right edge (x %u) is cleared", x);
    CHECK(fb[ST_Y * 240u + x - ST_W] == C_TXT, "step 15's right edge is the cursor's now");
}

/* US-68: the card's figures from a piece header (rounded to the second; a header that is not a piece reads as none), and
 * MADE HERE only for NEW SONG's own names ("STYLE seed") on a piece short enough to be composed here */
static void test_68_details_and_made_here(void)
{
    ui_info_t d;
    lib_entry_t e;
    static const struct { const char *name; uint32_t len; int made; } M[] = {
        {"TECHNO 4821", 4000, 1}, {"POP 0", 100, 1}, {"CINEMA 9999", 32768, 1}, {"TECHNO 4821", 32769, 0},
        {"TECHNO 04821", 100, 0}, {"TECHNO 48210", 100, 0}, {"TECHNO 01", 100, 0}, {"TECHNO", 100, 0}, {"TECHNO ", 100, 0},
        {"TECHNO 48a", 100, 0}, {"techno 4821", 100, 0}, {"TECHNOX 1", 100, 0}, {"funk classic suite", 100, 0}, {"", 100, 0}};
    uint32_t k;
    memset(pread_hdr, 0, sizeof pread_hdr);
    memcpy(pread_hdr, "F1P1", 4); pread_hdr[4] = 1; pread_hdr[5] = 6;
    pread_hdr[8] = 1080u & 255u; pread_hdr[9] = 1080u >> 8; pread_hdr[10] = 96;       /* 108 BPM */
    pread_hdr[12] = (16u * 384u) & 255u; pread_hdr[13] = (16u * 384u) >> 8;           /* 16 bars: 35.6 s */
    pread_rc = 0;
    ui_lib_info(0, &d);
    CHECK(d.ok && d.nch == 6 && d.bars == 16 && d.tempo_x10 == 1080 && d.secs == 36, "6 parts 16 bars 108 BPM 0:36: %u %u %u %u %u", d.ok, d.nch, d.bars, d.tempo_x10, d.secs);
    pread_hdr[12] = 1; pread_hdr[13] = 0;       /* one tick: one bar, 0 s */
    ui_lib_info(0, &d);
    CHECK(d.ok && d.bars == 1 && d.secs == 0, "one tick: %u bar %u s", d.bars, d.secs);
    pread_hdr[12] = 0x80; pread_hdr[13] = 0xDA; pread_hdr[14] = 0x05;                 /* 999 bars (383616 ticks) at 30 BPM */
    pread_hdr[8] = 44; pread_hdr[9] = 1;
    ui_lib_info(0, &d);
    CHECK(d.ok && d.bars == 999 && d.secs == 7992, "the longest piece: %u bars %u s", d.bars, d.secs);
    pread_hdr[5] = 9;
    ui_lib_info(0, &d);
    CHECK(!d.ok, "9 channels: not a piece");
    pread_hdr[5] = 1; pread_hdr[0] = 'X';
    ui_lib_info(0, &d);
    CHECK(!d.ok, "no magic: not a piece");
    pread_hdr[0] = 'F'; pread_hdr[8] = 0; pread_hdr[9] = 0;
    ui_lib_info(0, &d);
    CHECK(!d.ok, "tempo 0: not a piece (no division by it)");
    pread_hdr[8] = 44; pread_hdr[9] = 1; pread_rc = -3;
    ui_lib_info(0, &d);
    CHECK(!d.ok, "a header that does not read: none");
    pread_rc = 0;
    for (k = 0; k < sizeof M / sizeof M[0]; k++) {
        memset(&e, 0, sizeof e);
        strncpy(e.name, M[k].name, 24);
        e.len = M[k].len;
        CHECK(ui_made_here(&e) == M[k].made, "made here \"%s\" %u B: %d", M[k].name, M[k].len, M[k].made);
    }
}

/* (US-70) PLAYER's header: a composed piece's name is shown whole (the tempo leaves the header when it would cut it),
 * a short one keeps the tempo beside it; the chip says LOOP while it plays in a loop */
static void test_70_7_header_name_whole(void)
{
    static const char *const names[] = {"BOOMBAP 1234", "CINEMA 99999", "BOOMBAP 99999", "POP 3"};
    static uint8_t role[PIECE_MAX_CH], snd[PIECE_MAX_CH];
    piece_view_t v;
    ui_player_t p;
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        memset(&v, 0, sizeof v);
        memset(&p, 0, sizeof p);
        p.v = &v;
        p.name = names[i];
        p.status = "";
        p.role = role;
        p.sound = snd;
        p.sec = p.queued = PL_NONE;
        p.tempo_x10 = 1160;
        p.playing = p.loop = 1;
        p.hint = "ENV AGAIN";
        p.k3l = p.k3v = p.k4l = p.k4v = "";
        ndrawn = 0;
        ui_player(D_HEAD, &p);
        CHECK(was_drawn(names[i]), "%s: whole in the header", names[i]);
        CHECK(was_drawn("LOOP"), "%s: the chip says LOOP", names[i]);
        if (i == 3u) {                          /* (US-109: the figure is the seconds left; the tempo is on the knob bar) */
            uint32_t k, left = 0;
            for (k = 0; k < ndrawn; k++) if (drawn[k][0] == '-' && strchr(drawn[k], ':')) left = 1;
            CHECK(left, "a short name keeps the seconds left beside it");
        }
    }
}

int main(void)
{
    test_70_7_header_name_whole();
    char b[24];
    test_68_details_and_made_here();
    strip_and_roll_edges();
    steps_cursor_leaves_no_trail();
    memset(b, '#', sizeof b);
    ui_fmt(b, 8, "%s", "abcdefghijk");
    CHECK(!strcmp(b, "abcdefg") && b[8] == '#', "text cut at 7, nothing past the buffer");
    memset(b, '#', sizeof b);
    ui_fmt(b, 8, "abcdefghijk");
    CHECK(!strcmp(b, "abcdefg") && b[8] == '#', "literal cut at 7");
    memset(b, '#', sizeof b);
    ui_fmt(b, 4, "%u", 123456u);
    CHECK(!strcmp(b, "123") && b[4] == '#', "number cut at 3: %s", b);
    ui_fmt(b, sizeof b, "%u:%u %s%c%%", 0u, 4294967295u, "x", 'y');
    CHECK(!strcmp(b, "0:4294967295 xy%"), "formats: %s", b);
    ui_fmt(b, sizeof b, "end%");
    CHECK(!strcmp(b, "end%"), "a lone %% at the end: %s", b);
    ui_fmt(b, 1, "abc");
    CHECK(b[0] == 0, "room for nothing but the end");
    printf(fails ? "ui_test: %d FAILED\n" : "ui_test: ok\n", fails);
    return fails != 0;
}
