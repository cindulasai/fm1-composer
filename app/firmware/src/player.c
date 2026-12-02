/* SPDX-License-Identifier: GPL-3.0-only */
/* player.c: plays a checked piece (piece.h) on the synth (synth.c), in the audio interrupt.
 *
 * Time: an integer accumulator, so there is no drift: each frame adds tempo x10 * PPQ, and a tick passes every
 * 60 s * 10 * 44100 units. player_tick() runs once a 32-frame block: a note sounds within one block (0.73 ms)
 * of its exact time, at any tempo, for the whole piece.
 *
 * The main loop asks; the interrupt does. player_play/stop/tempo/mute/solo only write single volatile words
 * (one writer each), which player_tick() applies; player_load() works only while stopped.
 *
 * Sections (piece v2): player_launch() queues one; it starts at the next bar line (or where the playing section
 * ends, if sooner). With section loop on, the playing section repeats. A jump costs O(1) in the interrupt: at
 * player_load() (main loop) each channel's cursor is saved at each section's start, so a jump only copies them.
 *
 * Steps (US-25): a channel with a loop length (piece.h, 1..64 steps shorter than the section, or the piece when it
 * has none) plays only its first steps from the section's start, over and over (polymeter: 12 steps against 16).
 * Its own tick runs pl_off behind the piece's; a wrap copies the cursor saved at the loop's start: O(1). When the
 * section loops (or a piece without sections), each such channel keeps its place in its own loop. A channel's swing
 * (0..100) starts each note on an odd 1/16 late by SLOOP's swing_units (100: half a step) in the accumulator's
 * units, not ticks; it still ends where it would have (the step is shorter, as on SLOOP). player_hold() /
 * player_edited() let the main loop change the bytes while playing: the interrupt waits meanwhile. A SLIDE note (US-30)
 * is held PL_SLIDE_T ticks past its end (into the next note, also a swung one) and tells the synth: the next glides.
 *
 * Live send (US-34): player_next() arms another checked piece (its bytes stay put meanwhile); at the playing piece's
 * next bar line (or its end, if sooner) the interrupt lets go of every sounding note and plays it from its bar 1, at
 * the tempo / mutes / solos given, with no work beyond a section jump's: O(channels), no scan, so the audio never
 * waits. PL_SWITCH() then sets the synth up for it, in the same block before the first note. Until the main loop calls
 * player_moved() (it copies the bytes to its own buffer), the section snapshots are the old piece's: bar 1 needs none.
 *
 * Streamed (US-48, decision 71): a piece longer than 32 KB stays in flash. player_load_stream() takes its head in RAM
 * and a reader for the rest; each channel's events then pass through a RAM window of 2 x PL_WEV events (8 x 504 B).
 * The main loop (player_stream(), every pass) keeps each window filled from the half its channel plays in, the other
 * half ahead; the interrupt reads only the windows. An event not there yet (the main loop held up): the channel's
 * notes wait and sound when it comes, late, never wrong; each counts (player_late(): STREAM LATE). After a jump (a
 * section, a loop length's wrap, the piece's start) the main loop fetches the new place on its next pass: those first
 * notes wait too, not counted (decision 87). Editing a streamed piece is the caller's to refuse (play only).
 * A read that fails (US-64, decision 92: the piece deleted while it plays, or flash failing) stops it, every note let
 * go (player_cut()); nothing reads it again and PLAY does nothing until a piece is loaded (player_gone()).
 *
 * A streamed next piece (US-58, decision 88): player_next_stream() arms one as player_next() does, its head in RAM.
 * The switch is the same bar-line switch, made in the interrupt with no flash read. While a RAM piece plays the
 * windows are idle, so the main loop fills them with the next piece's first events as it arms it: its bar 1 sounds
 * on time. While a streamed piece plays they are its own: they start again at the switch and the next piece's first
 * notes wait for the main loop's next pass (as after a jump: not late). A switch to a streamed piece starts a new
 * window generation, so a main-loop pass the interrupt cut into cannot publish the old piece's events as the new's.
 *
 * MIDI out (US-69, decision 96): with player_midi(1) the interrupt also sends what it plays through PL_MIDI (the
 * platform's USB MIDI out ring: it never waits; a full ring drops the event, counted there). Part N goes out on MIDI
 * channel N (1..8), except the piece's first part with the drums role: channel 10. Only notes heard are sent (mutes,
 * solos), at the velocity the synth gets (ENERGY applied); every note let go is a note off. A part muted (or soloed
 * away), a stop, a piece's end, a live switch, MIDI OUT turned off: an all-notes-off (CC 123) on each channel that
 * sent a note since its last one; one that does not fit the ring now is sent on a later block, as is one owed for a
 * note off that did not fit (no note hangs). MIDI clock: start (FA), a clock (F8) every 4 ticks (24 a quarter), stop (FC). */
#ifndef PL_NOTE_ON
#define PL_NOTE_ON synth_on
#define PL_NOTE_OFF synth_off
#define PL_CH_OFF synth_ch_off
#define PL_HUSH synth_hush
#endif
#ifndef PL_SLIDE
#define PL_SLIDE synth_slide
#endif
#ifndef PL_SWITCH
#define PL_SWITCH()                             /* (the interrupt, a live switch just made: the synth's set-up) */
#endif

#define PL_TICK_UNITS (60u * 10u * 44100u)      /* accumulator units a tick (tempo x10, per frame) */
#define PL_MAXOFF 128u                          /* notes held at once, all channels */
#define PL_BAR (4u * PIECE_PPQ)
#define PL_NONE 255u                            /* no section */
#define PL_STEPT 24u                            /* a 1/16 step: the unit of a channel's loop length */
#define PL_SUB 1000u                            /* swing in 1/1000 ticks (PL_TICK_UNITS / PL_SUB units each) */
#define PL_NOWRAP 0xFFFFFFFFu
#define PL_SWQ 32u                              /* swung notes waiting: 8 channels x 4-note chords */
#define PL_SLIDE_T (PL_STEPT / 2u + 1u)         /* a SLIDE note's hold past its end: past the latest swung start */
#define PL_BARRIER() __asm__ volatile("" ::: "memory")
#ifndef POOL
#define POOL
#endif
#ifndef PL_DARK
#define PL_DARK(mask, cut)                      /* (US-83) the parts' FILTER capped at cut (127: as set) */
#endif
#ifndef PL_TRACE
#define PL_TRACE(ch, pitch, vel)                /* (host e2e: each note-on into the log) */
#endif
#ifndef PL_STEP
#define PL_STEP()                               /* (tests count the cursor steps an interrupt takes) */
#endif
#ifndef PL_MIDI                                 /* (US-69) a MIDI out event: 1 sent, 0 dropped (the ring full); the room */
static int pl_midi_none(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; return 1; }
static uint32_t pl_midi_room(void) { return 64u; }
#define PL_MIDI pl_midi_none
#define PL_MIDI_ROOM() pl_midi_room()
#endif

typedef struct { uint32_t off; uint8_t ch, pitch; } pl_off_t;
typedef struct { uint32_t tick, acc, end; uint8_t ch, pitch, vel, slide; } pl_swn_t;   /* starts acc units into its tick */

static piece_view_t pl_v;
static piece_cur_t pl_cur[PIECE_MAX_CH];
static piece_note_t pl_next[PIECE_MAX_CH];
static uint8_t pl_has[PIECE_MAX_CH];
static pl_off_t pl_offs[PL_MAXOFF];
static uint32_t pl_noff, pl_tick, pl_acc, pl_dropped;
static uint8_t pl_loaded, pl_running;
static const uint8_t *pl_piece;                /* the bytes player_load() was given */
static uint32_t pl_mute_on, pl_solo_on;         /* what the interrupt last applied */
/* the main loop writes these; the interrupt reads them */
static volatile uint32_t pl_want_run, pl_tempo, pl_mute, pl_solo, pl_loop = 1, pl_start;
static volatile uint32_t pl_ring;                /* (US-76) a piece played once ends with its notes let go, ringing out: no hush */
static volatile uint32_t pl_pos;                /* the interrupt writes: the current tick */
static volatile uint32_t pl_state;              /* the interrupt writes: 1 playing, 0 stopped */
/* sections: the cursors at each one's start (24 x 8 x 12 B = 2.3 KB on the chip), the one playing */
static piece_cur_t pl_snap[PIECE_MAX_SECT][PIECE_MAX_CH] POOL;
static uint32_t pl_sec = PL_NONE, pl_qdone;
static volatile uint32_t pl_q, pl_sloop;        /* the main loop writes: (launch count << 8) | section; loop on */
static volatile uint32_t pl_secv = PL_NONE;     /* the interrupt writes: the section playing */
/* steps: each channel's cursor at its loop's start, its loop (ticks; 0: none), the tick it wraps next, the piece's
 * tick minus its own; swung notes not yet started */
static piece_cur_t pl_bcur[PIECE_MAX_CH];
static uint32_t pl_lp[PIECE_MAX_CH], pl_wrap[PIECE_MAX_CH], pl_nsw;
static int32_t pl_off[PIECE_MAX_CH];
static pl_swn_t pl_swq[PL_SWQ];
static volatile int32_t pl_energy;            /* (US-45) the main loop writes: ENERGY -50..+50, every note's velocity */
static volatile uint32_t pl_mswing;             /* (US-45) the main loop writes: SWING 0..100, every channel at least this */
static volatile uint32_t pl_hold;               /* the main loop writes: 1 while it changes the bytes */
/* live send: the piece armed (the main loop writes it last, the interrupt clears it), what it starts with; switches made */
static const uint8_t *volatile pl_nx;
static volatile uint32_t pl_nx_tempo, pl_nx_mute, pl_nx_solo, pl_swaps;
/* streamed (US-48): the reader (0: the piece is all in RAM), its length; each channel's window (events [lo, hi) in
 * RAM, event i at slot i % PL_WN: the main loop writes), its events' offset in the piece; a jump's wait (not late) */
#define PL_WEV 42u                              /* events a half window: 252 B */
#define PL_WN (2u * PL_WEV)
static uint8_t pl_win[PIECE_MAX_CH][PL_WN * PIECE_EV] POOL;
static volatile uint32_t pl_wlo[PIECE_MAX_CH], pl_whi[PIECE_MAX_CH];
static uint32_t pl_wat[PIECE_MAX_CH], pl_len;
static piece_rd_t volatile pl_rd;
static piece_win_t pl_mw;                       /* (main loop) the snapshots' reads straight from flash */
static uint8_t pl_jmp[PIECE_MAX_CH];
static volatile uint32_t pl_late;               /* the interrupt writes: notes that waited for their window */
/* (US-58) the windows' generation (the interrupt writes: a switch to a streamed piece), each window's (the main loop
 * writes: the interrupt reads a window only of the current one); the armed piece's reader (0: all in RAM), length */
static volatile uint32_t pl_gen, pl_wg[PIECE_MAX_CH];
static piece_rd_t volatile pl_nx_rd;
static volatile uint32_t pl_nx_len;
static volatile uint32_t pl_nx_end;             /* (US-71) the armed piece waits for the playing one's end (its loop) */
static volatile uint32_t pl_gone;               /* (US-64) the stream cannot be read (its piece deleted): no read until a load */
/* (US-69) MIDI out: on (the main loop writes), as the interrupt last applied; each part's MIDI channel 0..15; the MIDI
 * channels (bits) that sent a note since their last all-notes-off, those owed one; ticks to the next clock */
static volatile uint32_t pl_mo;
static uint32_t pl_mo_on, pl_mo_used, pl_mo_ano, pl_mo_clk;
static uint8_t pl_moch[PIECE_MAX_CH];
/* (US-83) performing: the pads held, presses so far each, the key wanted (the main loop writes); the pads on, a press
 * taken, the key on, BUILD's ticks and bar lines, FILL's 16ths, the DROP's accent ticks left, the FILTER cap (the
 * interrupt's); the first drums part, the kit parts, the parts BREAK silences; what the main loop reads */
enum { PP_FILL = 1, PP_BREAK = 2, PP_BUILD = 4 };
static volatile uint32_t pl_pheld, pl_ptap[3];
static volatile int32_t pl_xpw;
static uint32_t pl_pseen[3], pl_pp, pl_bt, pl_bbar, pl_ft, pl_accl, pl_cut = 127u, pl_kits, pl_bmask;
static int32_t pl_xp;
static uint8_t pl_drum = PL_NONE;
static volatile uint32_t pl_ppv, pl_drops;
static volatile int32_t pl_xpv;

/* ---- SLOOP firmware/src/seq.c @ bac9c05, unchanged ---- */
/* units an odd step starts late: the track's + the global SWING (MPC: 0 = 50 %, 100 = 75 %) */
static uint32_t swing_units(int32_t pct, uint32_t u)
{
    return (uint32_t)clamp(pct, 0, 100) * u / 200u;
}
/* ---- end of SLOOP's code ---- */

static uint32_t pl_audible(uint32_t ch, uint32_t mute, uint32_t solo)
{
    return solo ? (solo >> ch & 1u) : !(mute >> ch & 1u);
}

/* (US-69) each part's MIDI channel: its number, but the first drums part 10 (O(channels): a load, a live switch) */
static void pl_mo_map(void)
{
    uint32_t ch, drums = 0;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {
        pl_moch[ch] = (uint8_t)ch;
        if (!drums && ch < pl_v.nch && pl_v.ch[ch].role == ROLE_DRUMS) { pl_moch[ch] = 9u; drums = 1; }
    }
    pl_drum = PL_NONE;                          /* (US-83) the parts the pads and the key act on */
    pl_kits = pl_bmask = 0;
    for (ch = 0; ch < pl_v.nch; ch++) {
        uint32_t r = pl_v.ch[ch].role;
        if (r == ROLE_DRUMS || r == ROLE_PERC) pl_kits |= 1u << ch;
        if (r == ROLE_DRUMS && pl_drum == PL_NONE) pl_drum = (uint8_t)ch;
        if (r != ROLE_DRUMS && r != ROLE_BASS) pl_bmask |= 1u << ch;
    }
}
static void pl_mo_note(uint32_t ch, uint32_t pitch, uint32_t vel)   /* vel 0: a note off */
{
    uint32_t m = pl_moch[ch];
    if (!pl_mo_on) return;
    if (vel) { if (PL_MIDI(0x90u | m, pitch, vel)) pl_mo_used |= 1u << m; }
    else if (!PL_MIDI(0x80u | m, pitch, 0u)) pl_mo_ano |= 1u << m;   /* (not sent: an all-notes-off later instead) */
}
/* the all-notes-off owed, on the channels that sent a note, as far as the ring has room (the rest: a later block) */
static void pl_mo_flush(void)
{
    uint32_t m;
    pl_mo_ano &= pl_mo_used;
    for (m = 0; pl_mo_ano && m < 16u; m++)
        if ((pl_mo_ano >> m & 1u) && PL_MIDI_ROOM() && PL_MIDI(0xB0u | m, 123u, 0u)) {
            pl_mo_ano &= ~(1u << m);
            pl_mo_used &= ~(1u << m);
        }
}
static void pl_mo_all(void) { pl_mo_ano |= pl_mo_used; pl_mo_flush(); }   /* every channel that sent a note */

static void pl_release_all(void)
{
    uint32_t i;
    for (i = 0; i < pl_noff; i++) { PL_NOTE_OFF(pl_offs[i].ch, pl_offs[i].pitch); pl_mo_note(pl_offs[i].ch, pl_offs[i].pitch, 0u); }
    pl_noff = 0;
    pl_nsw = 0;                                 /* (a swung note not yet started never starts) */
}

/* channel ch's cursor at its first event (streamed: its events counted down, read through the window) */
static void pl_cursor(uint32_t ch, piece_cur_t *cur)
{
    if (pl_rd) { cur->p = 0; cur->left = pl_v.ch[ch].nev; cur->tick = 0; }
    else piece_cursor(&pl_v.ch[ch], cur);
}

/* channel ch's next note: 1 (in *n), 0 the end, 2 (streamed) its event is not in the window yet: the cursor waits on it */
static uint32_t pl_get(uint32_t ch, piece_cur_t *cur, piece_note_t *n)
{
    if (!pl_rd) return (uint32_t)piece_next(cur, n);
    while (cur->left) {
        uint32_t i = pl_v.ch[ch].nev - cur->left;
        const uint8_t *e;
        if (pl_wg[ch] != pl_gen || i < pl_wlo[ch] || i >= pl_whi[ch]) return 2u;
        e = pl_win[ch] + i % PL_WN * PIECE_EV;
        cur->left--;
        cur->tick += pc_u16(e);
        if (e[4] == PIECE_REST) continue;
        n->tick = cur->tick; n->dur = (uint16_t)pc_u16(e + 2); n->pitch = e[4]; n->vel = e[5] & 127u; n->slide = e[5] >> 7;
        return 1u;
    }
    return 0;
}

/* (US-64, main loop) the streamed piece cannot be read any more (deleted, or a read failed): it stops at once (the
 * interrupt's next block lets every note go before any other sounds) and nothing reads it again until a load */
static void player_cut(void)
{
    pl_want_run = 0;
    PL_BARRIER();
    pl_gone = 1;
}
static int player_gone(void) { return pl_gone != 0; }

/* (main loop) as pl_get, a streamed piece read from flash itself (a read that fails: the end, and it stops) */
static int pl_mget(uint32_t ch, piece_cur_t *cur, piece_note_t *n)
{
    if (!pl_rd) return piece_next(cur, n);
    while (cur->left && !pl_gone) {
        const uint8_t *e = piece_win(&pl_mw, 0, pl_wat[ch] + (pl_v.ch[ch].nev - cur->left) * PIECE_EV, PIECE_EV, pl_len);
        if (!e) { player_cut(); return 0; }
        cur->left--;
        cur->tick += pc_u16(e);
        if (e[4] == PIECE_REST) continue;
        n->tick = cur->tick; n->dur = (uint16_t)pc_u16(e + 2); n->pitch = e[4]; n->vel = e[5] & 127u; n->slide = e[5] >> 7;
        return 1;
    }
    return 0;
}

/* channel ch's cursor just moved (a jump): its next note; a wait for it is not late */
static void pl_first(uint32_t ch)
{
    pl_has[ch] = (uint8_t)pl_get(ch, &pl_cur[ch], &pl_next[ch]);
    if (pl_has[ch] == 2u) pl_jmp[ch] = 1;
}

/* (main loop, every pass) each channel's window filled from the half its next event is in, the other half ahead.
 * Slots the interrupt may read are never written: [lo, hi) shrinks before, grows after. A read that fails (US-64:
 * the piece deleted, or flash failing): it stops (player_cut), never a guess at what the window should hold */
static void player_stream(void)
{
    piece_rd_t rd = pl_rd;
    uint32_t ch, g = pl_gen;
    if (!rd || pl_gone) return;
    for (ch = 0; ch < pl_v.nch; ch++) {
        uint32_t nev = pl_v.ch[ch].nev, at = nev - pl_cur[ch].left, b = nev - pl_bcur[ch].left, lo, hi, i, k;
        if (pl_lp[ch] && b <= at && at - b < PL_WEV) at = b;   /* (a loop length within a half: it stays in, wraps never wait) */
        lo = at / PL_WEV * PL_WEV;
        hi = lo + PL_WN < nev ? lo + PL_WN : nev;
        if (pl_wg[ch] != g || lo < pl_wlo[ch] || lo > pl_whi[ch]) {   /* (it jumped, or a new piece: it starts again there) */
            pl_whi[ch] = 0;
            PL_BARRIER();
            pl_wg[ch] = g;
            pl_wlo[ch] = lo;
            pl_whi[ch] = lo;
        } else {
            pl_wlo[ch] = lo;
        }
        PL_BARRIER();
        for (i = pl_whi[ch]; i < hi; i += k) {
            uint32_t s = i % PL_WN;
            k = hi - i < PL_WN - s ? hi - i : PL_WN - s;
            if (rd(pl_wat[ch] + i * PIECE_EV, pl_win[ch] + s * PIECE_EV, k * PIECE_EV)) { player_cut(); return; }
            PL_BARRIER();
            pl_whi[ch] = i + k;
        }
    }
}

static uint32_t player_late(void) { return pl_late; }  /* STREAM LATE: notes of this piece that waited for their window */

/* the region a channel loops in: from the playing section's start (else the piece's) to its end (else the first
 * section's, else the piece's) */
static uint32_t pl_base(void) { return pl_sec == PL_NONE ? 0u : piece_sect_start(&pl_v, pl_sec); }
static uint32_t pl_rend(void)
{
    return pl_sec != PL_NONE ? piece_sect_end(&pl_v, pl_sec) : pl_v.nsect ? piece_sect_start(&pl_v, 0) : pl_v.len_ticks;
}

/* channel ch at tick t: its loop (none when it is as long as the region), into = ticks into it (taken modulo the
 * loop); played: the notes at its own tick have sounded. From the cursor saved at the region's start, so a jump or
 * a wrap scans nothing; the main loop and the start of play scan on to the tick */
static void pl_place(uint32_t ch, uint32_t t, uint32_t into, uint32_t played)
{
    uint32_t base = pl_base(), lp = pl_v.ch[ch].steps * PL_STEPT, local;
    if (lp >= pl_rend() - base) lp = 0;
    local = lp ? base + into % lp : t;
    pl_lp[ch] = lp;
    if (base) pl_bcur[ch] = pl_snap[pl_sec][ch];
    else pl_cursor(ch, &pl_bcur[ch]);
    pl_off[ch] = (int32_t)(t - local);
    pl_wrap[ch] = lp ? t + base + lp - local : PL_NOWRAP;
    pl_cur[ch] = pl_bcur[ch];
    pl_first(ch);
    while (pl_has[ch] == 1u && pl_next[ch].tick < local + played) { PL_STEP(); pl_first(ch); }
}

/* back to the start; keep (the piece loops, it has no sections): a looping channel keeps its place in its loop */
static void pl_rewind(uint32_t keep)
{
    uint32_t ch, from = pl_tick;
    pl_tick = 0;
    pl_acc = 0;
    pl_pos = 0;
    pl_secv = pl_sec = pl_v.nsect && piece_sect_start(&pl_v, 0) == 0u ? 0u : PL_NONE;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {
        if (ch >= pl_v.nch) pl_has[ch] = 0;
        else if (keep && pl_wrap[ch] != PL_NOWRAP) { pl_off[ch] -= (int32_t)from; pl_wrap[ch] -= from; }
        else pl_place(ch, 0, 0, 0);
    }
}

/* every channel's cursor at each section's start: one pass over the events (main loop, stopped) */
static void pl_snapshots(void)
{
    uint32_t ch, s;
    for (ch = 0; ch < pl_v.nch; ch++) {
        piece_cur_t c, at;
        piece_note_t n;
        int has;
        pl_cursor(ch, &c);
        at = c;
        has = pl_mget(ch, &c, &n);
        for (s = 0; s < pl_v.nsect; s++) {
            uint32_t t = piece_sect_start(&pl_v, s);
            while (has && n.tick < t) { at = c; has = pl_mget(ch, &c, &n); }
            pl_snap[s][ch] = at;                /* (its next note is the first at or after t) */
        }
    }
}

/* the interrupt: play section s from its start, now (what sounds lets go); keep (it loops): a looping channel
 * keeps its place in its loop */
static void pl_jump(uint32_t s, uint32_t keep)
{
    uint32_t ch, to = piece_sect_start(&pl_v, s), d = to - pl_tick;
    pl_release_all();
    pl_tick = to;
    pl_secv = pl_sec = s;
    for (ch = 0; ch < pl_v.nch; ch++) {
        PL_STEP();
        if (keep && pl_wrap[ch] != PL_NOWRAP) { pl_off[ch] += (int32_t)d; pl_wrap[ch] += d; }
        else pl_place(ch, to, 0, 0);
    }
}

/* (streamed) where each channel's events lie in the piece; pl_v shows no events in RAM */
static void pl_heads(const uint8_t *head)
{
    uint32_t ch;
    for (ch = 0; ch < pl_v.nch; ch++) {
        pl_wat[ch] = pc_u32(head + PIECE_HDR + ch * PIECE_CHREC + 12u);
        pl_v.ch[ch].ev = 0;                     /* (in flash: piece_cursor shows RAM readers no notes) */
    }
}

/* load a checked piece (stopped only): 0, or -1 while playing. rd: streamed (piece is its head, len its length) */
static int pl_load(const uint8_t *piece, uint32_t len, piece_rd_t rd)
{
    uint32_t ch;
    if (pl_state || pl_want_run) return -1;
    pl_piece = piece;
    pl_rd = 0;
    pl_gone = 0;
    piece_view(piece, &pl_v);
    pl_late = 0;
    if (rd) {
        pl_heads(piece);
        for (ch = 0; ch < PIECE_MAX_CH; ch++) {  /* (all: none keeps what an armed piece once put there) */
            pl_cur[ch].left = pl_v.ch[ch].nev;  /* (the windows from the first event) */
            pl_whi[ch] = 0;
            pl_wlo[ch] = 0;
            pl_jmp[ch] = 0;
            pl_wg[ch] = pl_gen;
        }
        pl_len = len;
        pl_mw.rd = rd;
        pl_mw.at = pl_mw.n = 0;
        pl_rd = rd;
        player_stream();
    }
    pl_tempo = pl_v.tempo_x10;
    pl_mute = pl_solo = 0;
    pl_mute_on = pl_solo_on = 0;
    pl_noff = 0;
    pl_dropped = 0;
    pl_qdone = pl_q >> 8;                       /* (a launch for the last piece is forgotten) */
    pl_rewind(0);
    pl_snapshots();
    pl_mo_map();
    pl_loaded = 1;
    return 0;
}
static int player_load(const uint8_t *piece) { return pl_load(piece, 0, 0); }
/* a checked piece longer than RAM holds (piece_check_at): its head (PIECE_HEAD_MAX bytes) stays put at head, rd reads
 * the rest (from the main loop only) */
static int player_load_stream(const uint8_t *head, uint32_t len, piece_rd_t rd) { return pl_load(head, len, rd); }

static void player_play(void) { if (pl_loaded && !pl_gone) { pl_start = 0; pl_want_run = 1; } }   /* (US-64: cut, never) */
/* play from a tick (inside the piece; else from the start); notes begun before it stay silent */
static void player_play_from(uint32_t tick) { if (pl_loaded && !pl_gone) { pl_start = tick < pl_v.len_ticks ? tick : 0u; pl_want_run = 1; } }
/* the piece's bytes changed (edit.c; stopped only): read them again, keeping tempo, mutes and solos */
static void player_refresh(void) { if (pl_loaded && !pl_rd && !pl_state && !pl_want_run) { piece_view(pl_piece, &pl_v); pl_rewind(0); pl_snapshots(); } }
/* the main loop changes the bytes even while playing (steps.c): player_hold(), the change, player_edited(). Held,
 * the interrupt does nothing (on the chip one interrupt cannot be half done when the main loop runs); after it,
 * each channel goes on from where it is, the notes of this tick having sounded */
static void player_hold(void) { pl_hold = 1; PL_BARRIER(); }
static void player_edited(void)
{
    uint32_t ch;
    if (pl_loaded && !pl_rd) {                  /* (a streamed piece is never edited) */
        piece_view(pl_piece, &pl_v);
        pl_snapshots();
        if (!pl_running) pl_rewind(0);
        else for (ch = 0; ch < pl_v.nch; ch++) pl_place(ch, pl_tick, pl_tick - (uint32_t)pl_off[ch] - pl_base(), 1);
    }
    PL_BARRIER();
    pl_hold = 0;
}
static void pl_arm(const uint8_t *piece, uint32_t len, piece_rd_t rd, uint32_t tempo_x10, uint32_t mute, uint32_t solo,
                   uint32_t end)
{
    pl_nx = 0;
    PL_BARRIER();
    pl_nx_end = end;
    pl_nx_tempo = tempo_x10 < 300u ? 300u : tempo_x10 > 3000u ? 3000u : tempo_x10;
    pl_nx_mute = mute;
    pl_nx_solo = solo;
    pl_nx_rd = rd;
    pl_nx_len = len;
    PL_BARRIER();
    pl_nx = piece;
}
/* live send: arm a checked piece (0: none) to take over at the next bar line, with this tempo and these mutes / solos */
static void player_next(const uint8_t *piece, uint32_t tempo_x10, uint32_t mute, uint32_t solo)
{
    pl_arm(piece, 0, 0, tempo_x10, mute, solo, 0);
}
/* (US-71) as player_next, but it takes over at the playing piece's end, where it would loop: from bar 1 as the loop
 * would, so nothing is cut short (a new take of one part of the same piece) */
static void player_next_at_end(const uint8_t *piece, uint32_t tempo_x10, uint32_t mute, uint32_t solo)
{
    pl_arm(piece, 0, 0, tempo_x10, mute, solo, 1);
}
/* (US-58) as player_next, a checked piece longer than RAM holds (as player_load_stream: its head stays put at head
 * until the switch has been taken, player_moved(); rd reads the rest, from the main loop only). A RAM piece playing:
 * the windows take its first events now (the main loop; a read that fails is made again after the switch, failing then: it stops) */
static void player_next_stream(const uint8_t *head, uint32_t len, piece_rd_t rd, uint32_t tempo_x10, uint32_t mute, uint32_t solo)
{
    piece_view_t v;
    uint32_t ch, g = pl_gen + 1u;               /* (the generation the switch starts) */
    pl_nx = 0;
    PL_BARRIER();
    if (!pl_rd) {
        piece_view(head, &v);
        for (ch = 0; ch < v.nch; ch++) {
            uint32_t n = v.ch[ch].nev < PL_WN ? v.ch[ch].nev : PL_WN;
            pl_whi[ch] = 0;
            PL_BARRIER();
            pl_wg[ch] = g;
            pl_wlo[ch] = 0;
            if (!rd(pc_u32(head + PIECE_HDR + ch * PIECE_CHREC + 12u), pl_win[ch], n * PIECE_EV)) pl_whi[ch] = n;
        }
    }
    pl_arm(head, len, rd, tempo_x10, mute, solo, 0);
}
static uint32_t player_swaps(void) { return pl_swaps; }        /* live switches made so far */
/* (held: player_hold() first) the playing piece's bytes now live at p, copied unchanged: read from there on */
static void player_moved(const uint8_t *p)
{
    uint32_t ch;
    pl_piece = p;
    if (!pl_rd) { player_edited(); return; }
    piece_view(p, &pl_v);                       /* (US-58) a streamed piece switched to: its head at p now */
    for (ch = 0; ch < pl_v.nch; ch++) pl_v.ch[ch].ev = 0;
    pl_mw.rd = pl_rd;
    pl_mw.at = pl_mw.n = 0;
    PL_BARRIER();
    pl_hold = 0;
    pl_snapshots();                             /* (from flash, not held: bar 1 needs none, a section edge comes later) */
}
/* the tick channel ch is playing of its own (with a loop length, it runs behind the piece's) */
static uint32_t player_local(uint32_t ch) { return ch < PIECE_MAX_CH ? pl_pos - (uint32_t)pl_off[ch] : 0u; }
static void player_stop(void) { pl_want_run = 0; }
static void player_tempo(uint32_t x10) { pl_tempo = x10 < 300u ? 300u : x10 > 3000u ? 3000u : x10; }
static void player_mute(uint32_t ch, int on) { if (ch < PIECE_MAX_CH) pl_mute = on ? pl_mute | 1u << ch : pl_mute & ~(1u << ch); }
static void player_solo(uint32_t ch, int on) { if (ch < PIECE_MAX_CH) pl_solo = on ? pl_solo | 1u << ch : pl_solo & ~(1u << ch); }
static void player_midi(int on) { pl_mo = on != 0; }                   /* (US-69) MIDI out of what plays, from the next block */
static uint32_t player_pos(void) { return pl_pos; }
static int player_playing(void) { return pl_state != 0; }
/* sections: queue section s (the last launch wins; stopped: it plays from its start at PLAY); loop the playing one */
static void player_launch(uint32_t s) { if (pl_loaded && s < pl_v.nsect) pl_q = (((pl_q >> 8) + 1u) << 8) | s; }
static void player_section_loop(int on) { pl_sloop = on != 0; }
static uint32_t player_section(void) { return pl_secv; }       /* the section playing, or PL_NONE */
static uint32_t player_queued(void) { return (pl_q >> 8) != pl_qdone ? (pl_q & 255u) : PL_NONE; }

/* the notes due at pl_tick: note-offs first, then note-ons of audible channels */
static void pl_seek(uint32_t t)                 /* (just started, at tick 0) skip to tick t */
{
    uint32_t ch;
    for (ch = 0; ch < pl_v.nsect && piece_sect_start(&pl_v, ch) <= t; ch++) pl_sec = ch;   /* (24 at most) */
    pl_secv = pl_sec;
    for (ch = 0; ch < pl_v.nch; ch++) {
        if (pl_v.ch[ch].steps) pl_place(ch, t, t - pl_base(), 0);
        else while (pl_has[ch] == 1u && pl_next[ch].tick < t) { PL_STEP(); pl_first(ch); }
    }
    pl_tick = pl_pos = t;
}

/* (US-45) ENERGY: vel x (100 + e) / 100, rounded, 1..127; e = 0: the piece's own */
static uint32_t pl_vel(uint32_t vel)
{
    int32_t e = pl_energy + (pl_accl ? 25 : 0), v;     /* (US-83: the DROP's bar) */
    if (!e) return vel;
    v = ((int32_t)vel * (100 + e) + 50) / 100;
    return (uint32_t)(v < 1 ? 1 : v > 127 ? 127 : v);
}

/* (US-45) the macros, from the main loop: clamped; heard from the next note */
static void player_macros(int32_t energy, uint32_t swing)
{
    pl_energy = energy < -50 ? -50 : energy > 50 ? 50 : energy;
    pl_mswing = swing > 100u ? 100u : swing;
}

static void pl_on(uint32_t ch, uint32_t pitch, uint32_t vel, uint32_t end, uint32_t slide)
{
    if (pl_noff < PL_MAXOFF) {
        PL_NOTE_ON(ch, pitch, pl_vel(vel));
        PL_TRACE(ch, pitch, pl_vel(vel));
        pl_mo_note(ch, pitch, pl_vel(vel));
        if (slide) PL_SLIDE(ch);
        pl_offs[pl_noff].off = end + (slide ? PL_SLIDE_T : 0u);   /* (already past, for a swung note: the next tick) */
        pl_offs[pl_noff].ch = (uint8_t)ch;
        pl_offs[pl_noff].pitch = (uint8_t)pitch;
        pl_noff++;
    } else {
        pl_dropped++;
    }
}

/* accumulator units a note of channel ch due now starts late: swung, on an odd 1/16 */
static uint32_t pl_swing(uint32_t ch)
{
    uint32_t sw = pl_v.ch[ch].swing;
    if (pl_mswing > sw) sw = pl_mswing;          /* (US-45) the SWING macro: at least this */
    if (!sw || pl_tick % (2u * PL_STEPT) != PL_STEPT) return 0;
    return swing_units((int32_t)sw, PL_STEPT * PL_SUB) * (PL_TICK_UNITS / PL_SUB);
}

/* (the end of a block) the swung notes due by now start */
static void pl_swung(void)
{
    uint32_t i;
    for (i = 0; i < pl_nsw;) {
        const pl_swn_t *q = &pl_swq[i];
        if (q->tick < pl_tick || (q->tick == pl_tick && q->acc <= pl_acc)) {
            pl_on(q->ch, q->pitch, q->vel, q->end, q->slide);
            pl_swq[i] = pl_swq[--pl_nsw];
        } else {
            i++;
        }
    }
}

/* (US-83) a piece's note pitch as heard: moved by the key, but a kit's */
static uint32_t pl_pitch(uint32_t ch, uint32_t p)
{
    int32_t v = (int32_t)p + pl_xp;
    if (!pl_xp || (pl_kits >> ch & 1u)) return p;
    return (uint32_t)(v < 0 ? 0 : v > 127 ? 127 : v);
}
/* (US-83) the drums' own notes under a pad: BUILD hats and cymbals only, FILL the kick only, BREAK kick + hats */
static uint32_t pl_pkeep(uint32_t ch, uint32_t p)
{
    uint32_t kick = p == 35u || p == 36u, hat = p == 42u || p == 44u || p == 46u, snare = p >= 37u && p <= 40u;
    uint32_t tom = p == 41u || p == 43u || p == 45u || p == 47u || p == 48u || p == 50u;
    if (!pl_pp || ch != pl_drum) return 1;
    if (pl_pp & PP_BUILD) return !kick && !snare && !tom;
    if (pl_pp & PP_FILL) return kick;
    return kick || hat;
}
static const uint8_t PL_FILLP[16] = {38, 38, 38, 38, 38, 38, 38, 38, 50, 50, 48, 48, 45, 45, 43, 43};   /* snare, toms down */
#define PL_BUILDT (4u * PL_BAR)                 /* BUILD's rise: 4 bars */
/* (US-83, the interrupt, each tick before its notes) the pads on their grid, their notes, the FILTER, the key */
static void pl_perform(void)
{
    uint32_t held = pl_pheld, on = 0, k, cut = 127u, d = pl_drum;
    int dok = d != PL_NONE && pl_audible(d, pl_mute_on, pl_solo_on);
    for (k = 0; k < 3u; k++) if ((held >> k & 1u) || pl_ptap[k] != pl_pseen[k]) on |= 1u << k;
    if (pl_accl) pl_accl--;
    if (pl_tick % PL_BAR == 0u) {               /* the bar line: the key; pads let go end (FILL, BUILD: a crash) */
        uint32_t off = pl_pp & ~on;
        pl_xp = pl_xpw < -6 ? -6 : pl_xpw > 6 ? 6 : pl_xpw;
        pl_pp &= ~off;
        if (off & PP_BREAK) {                   /* (the parts come back on this downbeat, not a block later) */
            pl_mute_on &= ~pl_bmask | pl_mute;
            pl_solo_on |= pl_solo & pl_bmask;
        }
        if (off & PP_BUILD) { pl_accl = PL_BAR; pl_drops++; }   /* the DROP */
        if ((off & (PP_FILL | PP_BUILD)) && dok) pl_on(d, 49u, 116u, pl_tick + PIECE_PPQ, 0u);
        if (pl_pp & PP_BUILD) pl_bbar++;
    }
    if (pl_tick % PL_STEPT == 0u) {             /* the 1/16 grid: pads pressed start */
        uint32_t nw = on & ~pl_pp;
        for (k = 0; k < 3u; k++) pl_pseen[k] = pl_ptap[k];
        if (nw & PP_FILL) pl_ft = 0;
        if (nw & PP_BUILD) pl_bt = pl_bbar = 0;
        pl_pp |= nw;
    }
    if (pl_pp & PP_BUILD) {
        uint32_t iv = 4u * PL_STEPT >> (pl_bbar < 3u ? pl_bbar : 3u), r = pl_bt < PL_BUILDT ? pl_bt : PL_BUILDT;
        if (dok && pl_tick % iv == 0u) pl_on(d, 38u, 60u + r * 60u / PL_BUILDT, pl_tick + iv / 2u, 0u);
        cut = 30u + r * 97u / PL_BUILDT;
        pl_bt++;
    } else if (pl_pp & PP_FILL) {
        if (pl_tick % PL_STEPT == 0u) {
            k = pl_ft++;
            if (dok && (k >= 4u || !(k & 1u))) pl_on(d, PL_FILLP[k % 16u], 72u + 42u * (k < 15u ? k : 15u) / 15u, pl_tick + PL_STEPT / 2u, 0u);
        }
    }
    if ((pl_pp & PP_BREAK) && !(pl_pp & PP_BUILD)) cut = 48u;
    if (cut != pl_cut) { pl_cut = cut; PL_DARK(~pl_kits & 0xFFu, cut); }
    pl_ppv = pl_pp | (pl_bbar < 3u ? pl_bbar : 3u) << 8;
    pl_xpv = pl_xp;
}
/* (US-83) stopped: every pad off, the key back, the FILTER open; presses made meanwhile forgotten */
static void pl_perform_clear(void)
{
    uint32_t k;
    pl_pp = pl_accl = 0;
    pl_xp = 0;
    for (k = 0; k < 3u; k++) pl_pseen[k] = pl_ptap[k];
    if (pl_cut != 127u) { pl_cut = 127u; PL_DARK(0xFFu, 127u); }
    pl_ppv = 0;
    pl_xpv = 0;
}
/* (US-83, main loop) the pads held (PP_* bits), a pad pressed (0 FILL, 1 BREAK, 2 BUILD), the key wanted */
static void player_pads(uint32_t held) { pl_pheld = held & 7u; }
static void player_pad_tap(uint32_t k) { if (k < 3u) pl_ptap[k]++; }
static void player_key(int32_t k) { pl_xpw = k < -6 ? -6 : k > 6 ? 6 : k; }

static void pl_due(uint32_t ch);
static void pl_events(void)
{
    uint32_t i, ch;
    for (i = 0; i < pl_noff;) {
        if (pl_offs[i].off <= pl_tick) {
            PL_NOTE_OFF(pl_offs[i].ch, pl_offs[i].pitch);
            pl_mo_note(pl_offs[i].ch, pl_offs[i].pitch, 0u);
            pl_offs[i] = pl_offs[--pl_noff];
        } else {
            i++;
        }
    }
    for (ch = 0; ch < pl_v.nch; ch++) {
        if (pl_tick == pl_wrap[ch]) {           /* a loop length: back to its start */
            pl_cur[ch] = pl_bcur[ch];
            pl_first(ch);
            pl_off[ch] += (int32_t)pl_lp[ch];
            pl_wrap[ch] += pl_lp[ch];
        }
        pl_due(ch);
    }
}

/* channel ch's notes due now (streamed: also those that waited for their window, late) */
static void pl_due(uint32_t ch)
{
    uint32_t t;
    if (pl_has[ch] == 2u) pl_has[ch] = (uint8_t)pl_get(ch, &pl_cur[ch], &pl_next[ch]);
    while (pl_has[ch] == 1u && ((t = pl_next[ch].tick + (uint32_t)pl_off[ch]) == pl_tick || (pl_rd && t < pl_tick))) {
        const piece_note_t *n = &pl_next[ch];
        if (t != pl_tick && !pl_jmp[ch]) pl_late++;
        if (pl_audible(ch, pl_mute_on, pl_solo_on) && pl_pkeep(ch, n->pitch)) {
            uint32_t d = pl_swing(ch), pt = pl_pitch(ch, n->pitch);
            if (d && pl_nsw < PL_SWQ) {
                pl_swn_t *q = &pl_swq[pl_nsw++];
                q->tick = pl_tick + d / PL_TICK_UNITS;
                q->acc = d % PL_TICK_UNITS;
                q->end = pl_tick + n->dur;
                q->ch = (uint8_t)ch; q->pitch = (uint8_t)pt; q->vel = n->vel; q->slide = n->slide;
            } else {
                pl_on(ch, pt, n->vel, pl_tick + n->dur, n->slide);
            }
        }
        pl_has[ch] = (uint8_t)pl_get(ch, &pl_cur[ch], &pl_next[ch]);
    }
    if (pl_has[ch] != 2u) pl_jmp[ch] = 0;
}

/* (the interrupt, a tick just passed, the piece has sections) a launch due at this bar line or this section's end
 * jumps; else at the playing section's end, loop on, it starts again; else the next section begins. 1 = jumped */
static uint32_t pl_section_edge(void)
{
    uint32_t q = player_queued(), end = pl_sec == PL_NONE ? piece_sect_start(&pl_v, 0) : piece_sect_end(&pl_v, pl_sec);
    uint32_t edge = pl_tick >= end;
    if (q != PL_NONE && (edge || pl_tick % PL_BAR == 0u)) {
        pl_qdone = pl_q >> 8;
        pl_jump(q, 0);
        return 1;
    }
    if (!edge) return 0;
    if (pl_sloop && pl_sec != PL_NONE) { pl_jump(pl_sec, 1); return 1; }
    if (pl_tick < pl_v.len_ticks) {
        uint32_t ch;
        pl_secv = pl_sec = pl_sec == PL_NONE ? 0u : pl_sec + 1u;
        for (ch = 0; ch < pl_v.nch; ch++) if (pl_v.ch[ch].steps) pl_place(ch, pl_tick, 0, 0);   /* (a snapshot each) */
    }
    return 0;
}

/* (the interrupt, at a bar line) the armed piece takes over from its bar 1: what sounds lets go, launches forgotten */
static void pl_swap(void)
{
    uint32_t acc = pl_acc, ch, was = pl_rd != 0;
    pl_release_all();
    pl_mo_all();                                /* (US-69) the old piece's channels, before the new one's first notes */
    pl_piece = pl_nx;
    pl_nx = 0;
    pl_rd = 0;
    piece_view(pl_piece, &pl_v);
    pl_late = 0;
    if (pl_nx_rd) {                             /* (US-58) streamed: the windows of the generation it starts */
        pl_gen++;
        pl_heads(pl_piece);
        for (ch = 0; ch < PIECE_MAX_CH; ch++) {
            pl_jmp[ch] = 0;
            if (was) pl_whi[ch] = 0;            /* (the playing piece's: none shows; the main loop fills them) */
        }
        pl_len = pl_nx_len;
        pl_rd = pl_nx_rd;
    }
    pl_tempo = pl_nx_tempo;
    pl_mute = pl_mute_on = pl_nx_mute;
    pl_solo = pl_solo_on = pl_nx_solo;
    pl_sloop = 0;
    pl_qdone = pl_q >> 8;
    pl_rewind(0);
    pl_mo_map();
    pl_acc = acc;                               /* (the part of a tick already counted: no drift at the switch) */
    PL_SWITCH();
    pl_swaps++;
}

/* the audio interrupt, once a block of nframes (32) */
static void player_tick(uint32_t nframes)
{
    uint32_t ch, mute = pl_mute, solo = pl_solo, want = pl_want_run, mo = pl_mo;
    if (!pl_loaded || pl_hold) return;
    if (pl_pp & PP_BREAK) {                     /* (US-83) BREAK: but drums and bass silent, the mutes kept as set */
        mute |= pl_bmask;
        solo &= ~pl_bmask;
        if (pl_solo && !solo) mute = 0xFFu;
    }
    if (mo != pl_mo_on) {                       /* (US-69) MIDI out turned on, or off (what it sent: let go) */
        if (!mo) pl_mo_all();
        else if (pl_running && PL_MIDI(0xFAu, 0u, 0u)) { pl_mo_clk = 0; PL_MIDI(0xF8u, 0u, 0u); }   /* (on while playing) */
        pl_mo_on = mo;
    }
    pl_mo_flush();                              /* (all-notes-off a full ring held back) */
    if (mute != pl_mute_on || solo != pl_solo_on) {         /* channels that fall silent let go of their notes */
        for (ch = 0; ch < PIECE_MAX_CH; ch++)
            if (pl_audible(ch, pl_mute_on, pl_solo_on) && !pl_audible(ch, mute, solo)) {
                uint32_t i;
                PL_CH_OFF(ch);
                for (i = 0; i < pl_noff;) {
                    if (pl_offs[i].ch == ch) { pl_mo_note(ch, pl_offs[i].pitch, 0u); pl_offs[i] = pl_offs[--pl_noff]; }
                    else i++;
                }
                if (pl_mo_on) pl_mo_ano |= 1u << pl_moch[ch];   /* (US-69) and an all-notes-off on its channel */
                for (i = 0; i < pl_nsw;) {
                    if (pl_swq[i].ch == ch) pl_swq[i] = pl_swq[--pl_nsw];
                    else i++;
                }
            }
        pl_mute_on = mute;
        pl_solo_on = solo;
    }
    if (!want) {
        if (pl_running) {                       /* stop: silence at once, back to the start; a launch is forgotten */
            pl_qdone = pl_q >> 8;
            pl_release_all();
            pl_perform_clear();
            PL_HUSH();
            if (pl_mo_on) { PL_MIDI(0xFCu, 0u, 0u); pl_mo_all(); }   /* (US-69) stop, every channel let go */
            pl_rewind(0);
            pl_running = 0;
            pl_state = 0;
        }
        return;
    }
    if (!pl_running) {
        pl_running = 1;
        pl_state = 1;
        pl_mo_clk = 0;
        if (pl_mo_on && PL_MIDI(0xFAu, 0u, 0u)) PL_MIDI(0xF8u, 0u, 0u);   /* (US-69) start, the first clock with the first notes */
        if (player_queued() != PL_NONE) { pl_qdone = pl_q >> 8; pl_jump(pl_q & 255u, 0); }   /* launched while stopped */
        else if (pl_start) pl_seek(pl_start);
        pl_pos = pl_tick;
        pl_perform();
        pl_events();                            /* the first tick sounds at once */
    }
    pl_acc += pl_tempo * PIECE_PPQ * nframes;
    while (pl_acc > PL_TICK_UNITS) {            /* a tick due exactly at the next block's start waits for it */
        pl_acc -= PL_TICK_UNITS;
        pl_tick++;
        if (pl_mo_on && ++pl_mo_clk >= PIECE_PPQ / 24u) { pl_mo_clk = 0; PL_MIDI(0xF8u, 0u, 0u); }   /* (US-69) 24 a quarter */
        if (pl_nx && ((pl_tick % PL_BAR == 0u && !pl_nx_end) || pl_tick >= pl_v.len_ticks)) { pl_swap(); pl_perform(); pl_events(); continue; }
        /* (unless a launch or a section loop jumped) the end: loop (keeping the part of a tick already counted), or stop */
        if (!(pl_v.nsect && pl_section_edge()) && pl_tick >= pl_v.len_ticks) {
            uint32_t acc = pl_acc;
            pl_release_all();
            pl_rewind(!pl_v.nsect && pl_loop);
            pl_acc = acc;
            if (!pl_loop) {
                pl_perform_clear();
                if (!pl_ring) PL_HUSH();
                if (pl_mo_on) { PL_MIDI(0xFCu, 0u, 0u); pl_mo_all(); }
                pl_want_run = 0;
                pl_running = 0;
                pl_state = 0;
                return;
            }
        }
        pl_perform();
        pl_events();
    }
    if (pl_rd)                                  /* (streamed) a window that came: its waiting notes, now */
        for (ch = 0; ch < pl_v.nch; ch++) if (pl_has[ch] == 2u) pl_due(ch);
    pl_swung();
    pl_pos = pl_tick;
}
