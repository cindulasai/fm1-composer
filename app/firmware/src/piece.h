/* SPDX-License-Identifier: GPL-3.0-only */
/* piece.h: the .f1p piece format (v1, v2 = v1 + a sections table), read-only. Written by fm1c (tools/fm1c/piece.py); this is the reader.
 * Little-endian, read byte by byte (the chip faults on misaligned 16/32-bit loads).
 *   0  "F1P1"   4  version (1; 2 = with sections)   5  nch 1..8   6  flags (0)   8  tempo x10 (300..3000)   10  ppq (96)
 *   12 length in ticks (1..PIECE_MAX_TICKS)   16 name[24] printable ASCII, NUL padded, not empty
 *   40 total length (whole file, CRC included)   44 voice modes u32 (US-30): channel i's in bits 4i..4i+3, 0 POLY,
 *      1 AUTO (the sound's SLOOP mode + glide), 2 MONO, 3 LEGATO; (US-60) 4 UNISON, then with note priority LOW / HIGH
 *      (LAST is the plain one): 5 MONO LO, 6 MONO HI, 7 LEGATO LO, 8 LEGATO HI, 9 UNISON LO, 10 UNISON HI; another
 *      value reads as POLY. (Before US-30 they were reserved, 0: such a piece plays every channel POLY, as it did;
 *      before US-60 4..10 read POLY too, but no writer wrote them.)
 *   48 channels, 16 B each: role, sound (255 = the role's default), volume 0..127, pan 0..127, source MIDI
 *      channel 0..15, loop length in 1/16 steps (0: none, else 1..64; US-25 polymeter), swing 0..100 (US-25),
 *      glide 0..127 (US-30), event count u32, event offset u32. (Before US-25 loop and swing were reserved, before
 *      US-30 the glide, 0: such pieces read the same, in either version.)
 *   v2 only, after the channels: sections: count 1..24, key (0: none, else its root + 1, 1..12 = C..B), scale
 *      (SLOOP's 0..15, 0 when there is no key; US-24), 1 reserved (0), then 12 B each: start tick u32 (rising,
 *      < length; a section ends where the next starts, the last at the end), name[8] printable ASCII, NUL padded,
 *      not empty. Channel 1's events follow it. (Before US-24 key and scale were reserved, 0: such pieces read the same.)
 *   events, 6 B each, in time order per channel: delta ticks u16, duration u16 (>= 1), pitch, velocity 1..127
 *      (+ 128: SLIDE, US-30: it glides into the channel's next note); pitch 255 = a rest (only the delta counts: gaps
 *      longer than 65535 ticks)
 *   last 4 B: CRC-32 (IEEE) of everything before it
 * piece_check() proves all of that once; piece_view() and piece_next() then never fail. */
#ifndef PIECE_H
#define PIECE_H
#include <stdint.h>

#define PIECE_MAX_BYTES 32768u
#define PIECE_PPQ 96u
#define PIECE_MAX_CH 8u
#define PIECE_MAX_TICKS (96u * 4u * 999u)
#define PIECE_HDR 48u
#define PIECE_CHREC 16u
#define PIECE_EV 6u
#define PIECE_REST 255u
#define PIECE_NAME 24u
#define PIECE_MAX_SECT 24u
#define PIECE_SECT 12u
#define PIECE_SNAME 8u
typedef char piece_sname_t[PIECE_SNAME + 1];   /* a section's name and its end: what piece_sect_name writes */
#define PIECE_CH_STEPS 5u                       /* a channel record's loop length, its swing */
#define PIECE_CH_SWING 6u
#define PIECE_MAX_STEPS 64u
#define PIECE_MAX_SWING 100u
#define PIECE_CH_VOL 2u                         /* (US-89) a channel record's volume, pan: 0..127 (64 centre) */
#define PIECE_CH_PAN 3u
#define PIECE_CH_GLIDE 7u                       /* a channel record's glide (US-30) */
#define PIECE_MAX_GLIDE 127u
#define PIECE_VOICES 44u                        /* the voice modes, a nibble a channel */
#define PIECE_CH_MODE 255u                      /* (edit.c: a channel's mode nibble, as if a record byte) */
#define PIECE_SLIDE 128u                        /* a note's velocity bit: SLIDE */
enum { VM_POLY, VM_AUTO, VM_MONO, VM_LEGATO, VM_UNISON, VM_MONO_LO, VM_MONO_HI, VM_LEGATO_LO, VM_LEGATO_HI,
       VM_UNISON_LO, VM_UNISON_HI, VM_N };
/* (US-60) a mode's voice (VM_POLY .. VM_UNISON) and its note priority (SLOOP's P_PRIO: 0 LAST, 1 LOW, 2 HIGH) */
static inline uint32_t vm_voice(uint32_t m) { return m < VM_MONO_LO ? m : m < VM_N ? VM_MONO + (m - VM_MONO_LO) / 2u : VM_POLY; }
static inline uint32_t vm_prio(uint32_t m) { return m >= VM_MONO_LO && m < VM_N ? 1u + (m - VM_MONO_LO) % 2u : 0u; }

enum { PE_OK, PE_SHORT, PE_MAGIC, PE_VERSION, PE_CRC, PE_NCH, PE_HEADER, PE_TABLE, PE_EVENT, PE_SIZE, PE_SECT };
enum { ROLE_LEAD, ROLE_COUNTER, ROLE_CHORDS, ROLE_PAD, ROLE_BASS, ROLE_DRUMS, ROLE_PERC, ROLE_ARP, ROLE_DRONE,
       ROLE_FX, ROLE_OTHER, ROLE_COUNT };

typedef struct { uint8_t role, sound, vol, pan, src, steps, swing, mode, glide; uint32_t nev; const uint8_t *ev; } piece_ch_t;
typedef struct {
    char name[PIECE_NAME + 1]; uint16_t tempo_x10; uint32_t len_ticks; uint8_t nch, nsect;
    uint8_t key, scale;                         /* text2midi's key (v2): root + 1 (0: none), SLOOP's scale 0..15 */
    const uint8_t *sect;                        /* nsect records of PIECE_SECT bytes (v2), else 0 */
    piece_ch_t ch[PIECE_MAX_CH];
} piece_view_t;
typedef struct { const uint8_t *p; uint32_t left, tick; } piece_cur_t;
typedef struct { uint32_t tick; uint16_t dur; uint8_t pitch, vel, slide; } piece_note_t;

static uint32_t pc_u16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t pc_u32(const uint8_t *p) { return pc_u16(p) | pc_u16(p + 2) << 16; }

static uint32_t piece_crc_step(uint32_t c, const uint8_t *p, uint32_t n)   /* (start 0xFFFFFFFF, end ~c) */
{
    uint32_t k;
    while (n--) {
        c ^= *p++;
        for (k = 0; k < 8u; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}
static uint32_t piece_crc32(const uint8_t *p, uint32_t n) { return ~piece_crc_step(0xFFFFFFFFu, p, n); }

/* (US-47) a piece longer than PIECE_MAX_BYTES is checked where it lies (flash): rd(off, dst, n) reads it, 0 = read.
 * Its head (header, channel table, sections: at most PIECE_HEAD_MAX bytes) is passed in RAM; the events and the CRC
 * are read through a small window. */
#define PIECE_HEAD_MAX (PIECE_HDR + PIECE_MAX_CH * PIECE_CHREC + 4u + PIECE_MAX_SECT * PIECE_SECT)
#define PIECE_LONG_MAX (300u * 1024u)           /* (above any library: the library's free space is the real limit) */
typedef int (*piece_rd_t)(uint32_t off, uint8_t *dst, uint32_t n);
typedef struct { piece_rd_t rd; uint32_t at, n; uint8_t w[252]; } piece_win_t;
static const uint8_t *piece_win(piece_win_t *w, const uint8_t *b, uint32_t off, uint32_t n, uint32_t len)
{
    uint32_t m;
    if (!w->rd) return b + off;
    if (off >= w->at && off + n <= w->at + w->n) return w->w + (off - w->at);
    m = len - off < sizeof w->w ? len - off : (uint32_t)sizeof w->w;
    if (m < n || w->rd(off, w->w, m)) return 0;
    w->at = off;
    w->n = m;
    return w->w;
}

/* channel ch's voice mode (VM_*): a value past VM_UNISON_HI reads as POLY */
static uint32_t piece_mode(const uint8_t *b, uint32_t ch)
{
    uint32_t m = pc_u32(b + PIECE_VOICES) >> (4u * ch) & 15u;
    return m < VM_N ? m : VM_POLY;
}

static int piece_check_at(const uint8_t *b, uint32_t len, piece_rd_t rd)   /* rd 0: b is the whole piece */
{
    static piece_win_t win;
    uint32_t nch, i, j, k, end;
    win.rd = rd; win.at = win.n = 0;
    if (len > (rd ? PIECE_LONG_MAX : PIECE_MAX_BYTES)) return PE_SIZE;
    if (len < PIECE_HDR + PIECE_CHREC + 4u) return PE_SHORT;
    if (b[0] != 'F' || b[1] != '1' || b[2] != 'P' || b[3] != '1') return PE_MAGIC;
    if (b[4] != 1u && b[4] != 2u) return PE_VERSION;
    if (pc_u32(b + 40) != len) return PE_SHORT;
    if (!rd) { if (piece_crc32(b, len - 4u) != pc_u32(b + len - 4u)) return PE_CRC; }
    else {
        uint32_t c = 0xFFFFFFFFu, o, m;
        const uint8_t *q;
        for (o = 0; o < len - 4u; o += m) {
            m = len - 4u - o < sizeof win.w ? len - 4u - o : (uint32_t)sizeof win.w;
            if (!(q = piece_win(&win, b, o, m, len))) return PE_SHORT;
            c = piece_crc_step(c, q, m);
        }
        if (!(q = piece_win(&win, b, len - 4u, 4u, len)) || ~c != pc_u32(q)) return PE_CRC;
    }
    nch = b[5];
    if (nch < 1u || nch > PIECE_MAX_CH) return PE_NCH;
    if (pc_u16(b + 6)) return PE_HEADER;
    if (pc_u16(b + 8) < 300u || pc_u16(b + 8) > 3000u || pc_u16(b + 10) != PIECE_PPQ) return PE_HEADER;
    if (pc_u32(b + 12) < 1u || pc_u32(b + 12) > PIECE_MAX_TICKS) return PE_HEADER;
    if (b[16] == 0u) return PE_HEADER;
    for (k = 0, i = 0; i < PIECE_NAME; i++) {     /* printable, then only NULs */
        uint8_t c = b[16 + i];
        if (c == 0u) k = 1;
        else if (k || c < 32u || c > 126u) return PE_HEADER;
    }
    end = PIECE_HDR + nch * PIECE_CHREC;
    if (end + 4u > len) return PE_SHORT;
    if (b[4] == 2u) {                           /* the sections table */
        uint32_t ns = b[end], prev = 0;
        if (end + 8u > len || ns < 1u || ns > PIECE_MAX_SECT || b[end + 3]) return PE_SECT;
        if (b[end + 1] > 12u || b[end + 2] > 15u || (!b[end + 1] && b[end + 2])) return PE_SECT;   /* the key */
        if (end + 8u + ns * PIECE_SECT > len) return PE_SECT;
        for (i = 0; i < ns; i++) {
            const uint8_t *s = b + end + 4u + i * PIECE_SECT;
            uint32_t t = pc_u32(s);
            if (t >= pc_u32(b + 12) || (i && t <= prev) || s[4] == 0u) return PE_SECT;
            prev = t;
            for (k = 0, j = 0; j < PIECE_SNAME; j++) {
                uint8_t c = s[4 + j];
                if (c == 0u) k = 1;
                else if (k || c < 32u || c > 126u) return PE_SECT;
            }
        }
        end += 4u + ns * PIECE_SECT;
    }
    for (i = 0; i < nch; i++) {
        const uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
        uint32_t nev = pc_u32(c + 8), off = pc_u32(c + 12), t = 0;
        if (c[0] >= ROLE_COUNT || c[2] > 127u || c[3] > 127u || c[4] > 15u || c[5] > PIECE_MAX_STEPS || c[6] > PIECE_MAX_SWING || c[7] > PIECE_MAX_GLIDE)
            return PE_TABLE;
        if (off != end || nev > (len - 4u - end) / PIECE_EV) return PE_TABLE;   /* packed in order, no gaps */
        for (j = 0; j < nev; j++) {
            const uint8_t *e = piece_win(&win, b, off + j * PIECE_EV, PIECE_EV, len);
            if (!e) return PE_SHORT;
            t += pc_u16(e);
            if (t >= pc_u32(b + 12)) return PE_EVENT;
            if (e[4] == PIECE_REST) continue;
            if (e[4] > 127u || (e[5] & 127u) < 1u || pc_u16(e + 2) < 1u) return PE_EVENT;
        }
        end = off + nev * PIECE_EV;
    }
    return end + 4u == len ? PE_OK : PE_TABLE;
}

static int piece_check(const uint8_t *b, uint32_t len) { return piece_check_at(b, len, 0); }

static void piece_view(const uint8_t *b, piece_view_t *v)       /* only after piece_check() == PE_OK */
{
    uint32_t i;
    for (i = 0; i < PIECE_NAME; i++) v->name[i] = (char)b[16 + i];
    v->name[PIECE_NAME] = 0;
    v->tempo_x10 = (uint16_t)pc_u16(b + 8);
    v->len_ticks = pc_u32(b + 12);
    v->nch = b[5];
    v->nsect = b[4] == 2u ? b[PIECE_HDR + v->nch * PIECE_CHREC] : 0u;
    v->sect = v->nsect ? b + PIECE_HDR + v->nch * PIECE_CHREC + 4u : 0;
    v->key = v->nsect ? v->sect[-3] : 0u;
    v->scale = v->nsect ? v->sect[-2] : 0u;
    for (i = 0; i < PIECE_MAX_CH; i++) {
        const uint8_t *c = b + PIECE_HDR + i * PIECE_CHREC;
        piece_ch_t *d = &v->ch[i];
        if (i >= v->nch) {
            d->role = ROLE_OTHER; d->sound = 255u; d->vol = d->pan = d->src = d->steps = d->swing = d->mode = d->glide = 0;
            d->nev = 0; d->ev = 0;
            continue;
        }
        d->role = c[0]; d->sound = c[1]; d->vol = c[2]; d->pan = c[3]; d->src = c[4]; d->steps = c[5]; d->swing = c[6];
        d->mode = (uint8_t)piece_mode(b, i); d->glide = c[7];
        d->nev = pc_u32(c + 8); d->ev = b + pc_u32(c + 12);
    }
}

static uint32_t piece_sect_start(const piece_view_t *v, uint32_t i) { return pc_u32(v->sect + i * PIECE_SECT); }
/* section i's end: the next one's start, the last one's the piece's end */
static uint32_t piece_sect_end(const piece_view_t *v, uint32_t i) { return i + 1u < v->nsect ? piece_sect_start(v, i + 1u) : v->len_ticks; }
static void piece_sect_name(const piece_view_t *v, uint32_t i, char *out)   /* out: a piece_sname_t */
{
    uint32_t k;
    for (k = 0; k < PIECE_SNAME; k++) out[k] = (char)v->sect[i * PIECE_SECT + 4u + k];
    out[PIECE_SNAME] = 0;
}

/* (US-48: a streamed piece's view has ev 0: read this way, it has no notes; player.c reads it through its windows) */
static void piece_cursor(const piece_ch_t *c, piece_cur_t *cur) { cur->p = c->ev; cur->left = c->ev ? c->nev : 0u; cur->tick = 0; }

static int piece_next(piece_cur_t *cur, piece_note_t *n)        /* 1 = a note in *n, 0 = the end; rests skipped */
{
    while (cur->left) {
        const uint8_t *e = cur->p;
        cur->p += PIECE_EV; cur->left--;
        cur->tick += pc_u16(e);
        if (e[4] == PIECE_REST) continue;
        n->tick = cur->tick; n->dur = (uint16_t)pc_u16(e + 2); n->pitch = e[4]; n->vel = e[5] & 127u; n->slide = e[5] >> 7;
        return 1;
    }
    return 0;
}
#endif
