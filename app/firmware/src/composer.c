/* SPDX-License-Identifier: GPL-3.0-only */
/* COMPOSER: an FM-1 firmware that keeps a library of up to 8-channel pieces composed on a computer
 * (fm1c pushes them over USB-MIDI), plays them, lets you pick each channel's sound.
 * Built on Dinghy (zvenson) / Felucca (Leo Kuroshita, Hugelton Instruments) / SLOOP (isod89): platform.c, everything below it.
 * Sound engines: Felucca-Engines (MIT), app/engines. The chip's rules: docs/RULES.md.
 *
 * LIBRARY: SELECT turns, ALGORITHM a page of four (US-68), PLAY opens the piece, playing it; REC: MIDI OUT on / off (US-69:
 * whatever plays also goes out as USB MIDI, player.c); SAVE: NEW SONG (US-38), an empty piece of the channels,
 * roles, tempo and bars set up there, saved at once as NEW n and opened in PLAYER.
 * PLAYER: PLAY starts / stops; KNOB1 (or SELECT) picks a channel, PRESETS its sound in its category, ALGORITHM the
 * category (US-72: KEYS PADS BASS LEADS BELLS STRINGS VOICES DRONES FX; a drum channel: DRUMS, the 35 kits),
 * KNOB2 the tempo, KNOB3 / KNOB4 its voice (US-30: AUTO = the sound's SLOOP mode + glide, POLY, MONO, LEGATO) / glide,
 * saved in the piece (SAVE); white keys F3..F4 (1..8) mute a channel, holding SEL a key solos it; SAVE keeps the sounds, mutes,
 * tempo for this piece; HOME goes back to the library (and stops). Holding SEL: OCT+ adds a channel, OCT- removes the
 * selected one once PLAY says yes (US-39). A piece with sections: the keys above F4 (F#4..G5)
 * launch section 1..14 (OCT+ 15..24), at the next bar line; SEQ loops the playing section.
 * PERFORM (US-83): with KEYS off the black keys F#3 G#3 A#3 (held) FILL, BREAK, BUILD (let go: the DROP), C#4 / D#4 the
 * key -1 / +1 semitone at the next bar line; live only, never saved; a stop clears them.
 * KEYS (US-24, live.c): ARP turns it on / off: the 27 keys then play the selected channel's sound in the piece's key
 * (OCT- / OCT+ move them, ENV cycles the auto-chords, KNOB3 the scale, KNOB4 the root). MIDI IN (USB or the jack)
 * plays on any screen but LIBRARY, as sent.
 * STEPS (US-25, steps.c): LFO opens it from PLAYER: the 8 channels x 16 steps from the playing section's start (4
 * pages, 64 steps); SELECT moves, KNOB1 the channel, a note key adds / removes that note in the step, KNOB2 / KNOB3
 * length (steps) / velocity, KNOB4 the channel's loop length, ALGORITHM its swing, ENV the step's SLIDE (US-30: it
 * glides into the next step's note); edits also while playing.
 * REC (US-26, live.c): from PLAYER, a bar of clicks, then what is played live on the selected channel goes into it
 * (GLO: OVERDUB / REPLACE, ALGORITHM with KEYS on or in the pass: the quantize grid); REC again, PLAY or leaving the PLAYER ends the pass.
 * NEW TAKE (US-71): in PLAYER, on a piece composed here, GLO gives the selected part a new take (gen_part), every
 * other part as it is, heard from the next time round (its loop) without a stop (REC's OVERDUB / REPLACE: GLO during a
 * pass, or on another piece).
 * LIVE SEND (US-34): a piece sent while one plays takes over at the next bar line (footer NEXT: <name>, then
 * LIVE: <name>), keeping the sounds, mutes, solos and effects changed here; it is saved to the library once stopped. */
#define APP_NAME "COMPOSER"
static void app_idle(void);
#include <stdint.h>
static int app_sysex(const uint8_t *p, uint32_t n);
static volatile uint8_t midi_in_lost;           /* (SLOOP 2.8.3) a MIDI note message did not fit the ring (midi_uart.c) */
#define LCD_IDLE app_idle
#define APP_SYSEX app_sysex
#include "platform.c"
#ifndef UI_TIMED
#define UI_TIMED(what, draw) draw                /* (host mode: HOST_UI_TIME=1 logs how long a draw took) */
#endif

#ifdef DINGHY_HOST
#define POOL
#define LIB_READ(off, p, n) host_fl_read(off, p, n)
#define LIB_ERASE(off) host_fl_erase(off)
#define LIB_WRITE(off, p, n) host_fl_write(off, p, n)
#else
#define POOL __attribute__((section(".pool")))
#endif
#define XF_POOL POOL
#include "piece.h"
#include "synth.c"
static void lv_apply(void);
#define PL_SWITCH() lv_apply()
#define PL_MIDI midi_send                       /* (US-69) MIDI out of the playing piece: the USB ring (platform.c) */
#define PL_MIDI_ROOM() midi_out_room()
#define PL_DARK(mask, cut) fx_dark(mask, cut)   /* (US-83) BREAK / BUILD: the parts' FILTER */
#include "player.c"
#include "edit.c"
#include "gen.c"                                /* US-65: the composer (text2midi's, in C) */
#include "feel.c"                               /* US-74: its style's sounds and a human feel */
#include "song.c"                               /* US-76: SONG, an energy arc over its sections */
#include "evolve.c"                             /* (US-87) EVOLVE: the song grows forever from itself */
#include "steps.c"
static void lib_tidy_say(void);
#define LIB_HOLD() player_playing()             /* (US-63) no tidying while music plays */
#define LIB_TIDYING() lib_tidy_say()
#include "lib.c"
static void lv_put_begins(void);
#define XF_PUT_BEGINS() lv_put_begins()
static void long_deleting(uint32_t id);
#define XF_DELETING(id) long_deleting(id)
#include "xfer.c"
#include "ui.c"
static void post(uint32_t op, uint32_t ch, uint32_t a, uint32_t b);
#ifdef DINGHY_HOST                              /* (US-84 tests: what a key played) */
#define LK_ON(ch, note, vel) do { printf("%6u ms  KEY ON %u %u\n", fm1_ms, (unsigned)(ch), (unsigned)(note)); post(SC_LIVE_ON, ch, note, vel); } while (0)
#else
#define LK_ON(ch, note, vel) post(SC_LIVE_ON, ch, note, vel)
#endif
#define LK_OFF(ch, note) post(SC_LIVE_OFF, ch, note, 0)
#include "follow.c"                             /* (US-84) KEYS FOLLOW: the chord sounding now */
#include "live.c"                               /* the live keyboard, MIDI IN */

#include "prefs.c"                              /* each piece's choices, in blob 0 */
_Static_assert(sizeof prefs <= SECTOR_MAX, "prefs fit a blob");
_Static_assert(sizeof fxprefs <= SECTOR_MAX, "the effects fit a blob");
_Static_assert(sizeof envprefs <= SECTOR_MAX, "(US-101) the envelopes fit a blob");
_Static_assert(sizeof mix_states <= SECTOR_MAX, "per-song mixer state fits a blob");
_Static_assert(PREF_FXN == FX_N, "prefs keep every effect");
_Static_assert(sizeof devprefs <= SECTOR_MAX, "the FM-1's settings fit a blob");

/* ---- state ---- */
static uint8_t play_buf[PIECE_MAX_BYTES] POOL;  /* the piece being played, copied out of flash */
static volatile uint8_t idle_ok;
static uint32_t scr, cur, top, dirty = D_ALL;
static uint32_t loaded_id = 0xFFFFFFFFu, sel, mute, solo, tempo_x10;
static uint32_t rm_ask;                         /* US-39: the channel + 1 a removal waits on (0: none) */
/* US-67 (decision 94): gen_made, the piece in the PLAYER was composed here (ns_generate) and NEW SONG's knobs still
 * describe it: ENV (AGAIN) composes another from them; ag_ask, AGAIN's unsaved question is up (ENV again composes,
 * any other button keeps the piece) */
static uint32_t gen_made, ag_ask;
static void again(void);
/* US-71 (decision 98): the piece composed here as it was composed (its options with gen_vary's choices, seed, bars),
 * for GLO's new take of one part; rg_take: the takes so far (each press its own); rg_wait: a MORPH armed in xf_buf
 * for the piece's end (player_next_at_end); rg_big: till when PLAYER says rg_msg ("NEW BASS") */
static gen_opts_t gen_o;
static uint32_t gen_seed, gen_bars, rg_take, rg_big, rg_recorded;
static uint32_t gen_form;                       /* (US-76) the piece composed here is a SONG: the arc, played once */
static volatile uint32_t rg_wait;
static char rg_msg[16], rg_say[40];
static void regen(void);
static void rg_done(void);
static void rg_now(void);
static void rg_cancel(void);
static void rg_settle(void);
/* US-77 (decision 104) MORPH, a piece composed here: SEL held + KNOB1 DENSITY (mo_d 0..4: 1/5..5/5, 3/5 as composed),
 * KNOB2 CHORDS (mo_c: 0 as composed, then gen_morph_chords' steps), PRESETS GROOVE (mo_g: 0 as composed .. 7); the
 * settings heard (mo_ad, mo_ac, mo_ag); mo_due: a turn waits to be composed, from mo_t + MO_SETTLE (turns coalesce) */
#define MO_SETTLE 250u
static uint32_t mo_d = 2, mo_c, mo_g, mo_ad = 2, mo_ac, mo_ag, mo_due, mo_t;
static void mo_turn(int32_t dd, int32_t dc, int32_t dg);
static void mo_poll(void);
static void mo_reset(void) { mo_d = mo_ad = 2; mo_c = mo_ac = mo_g = mo_ag = mo_due = 0; }
static void mo_opts(gen_opts_t *o, uint32_t d, uint32_t c);
/* (US-87, decision 112) EVOLVE: ev_on, the playing piece evolves (NEW SONG's SEQ = EVOLVE, or SEQ held 0.6 s in
 * PLAYER); ev_run, a session is on (from PLAY to STOP); the piece as it was kept at xf_buf's top (ev_olen B, 0: not
 * kept: too big, or xf_buf taken); a move made in xf_buf (ev_prep) is heard at the bar line ev_due */
#define EV_ORIG_MAX 12288u
#define EV_HOLD_MS 600u
#define SV_HOLD_MS 1000u                        /* (2.0.2) HOLD SAVE: a copy (a save point) */
static uint32_t sv_t, sv_used;
static ev_t ev;
static ev_move_t ev_mv;
static uint32_t ev_pads, ev_pos, ev_on, ev_run, ev_pk, ev_bar, ev_since, ev_prep, ev_due, ev_pbar, ev_olen, ev_none, ev_seq_t, ev_seq_used, ev_loop0, ev_ring0;
static int ev_len;
static uint8_t ev_snd0[PIECE_MAX_CH], ev_level_hand;
/* (US-88) the screen shows the thinking: the move heard at ev_card (fm1_ms, 0: none) said on a card EV_CARD_MS, its
 * part lit, a sound move's OLD -> NEW on its row (ev_osnd, 255: none); the footer says what to press (EV_FOOT) */
#define EV_CARD_MS 4000u
static const char EV_FOOT[] = "";             /* (US-111, the user: "remove SAVE KEEPS THIS completely that line is useless": the footer blank but for the news) */
static uint32_t ev_card, ev_ph, ev_sn, ev_st;
static uint8_t ev_osnd = 255;
static void ev_drop(void) { ev_on = ev_run = ev_prep = ev_pads = 0; }   /* (another piece: nothing to give back) */
static void ev_lost(void) { ev_olen = 0; ev_prep = ev_pads = 0; }     /* (xf_buf used by a take or a morph) */
static void ev_rebase(void);
static EV_NI void ev_toggle(void);
static EV_NI void ev_turn(int32_t d);
static EV_NI void ev_poll(void);
static EV_NI void ev_save(void);                /* (US-88) */
static void pf_reset(void);                     /* (US-83) PERFORM: the pads off, the key 0 */
static void mix_fx(uint32_t r, uint32_t style, uint8_t *v);   /* (US-89) AUTO-MIX: a composed part's effects */
static void ed_fit(void);                       /* (US-83) EDIT opens where the notes are */
/* EDIT: the cursor's tick, grid (index into GRID), the keys' octave, the next new note, unsaved edits, HOME armed */
static const uint16_t GRID[4] = {12, 24, 48, 96};
static uint32_t ed_tick, ed_gi = 1, ed_len = 24, ed_vel = 100, edited, fx_dirty, discard, preview;
static int32_t ed_octs;
static uint8_t role[PIECE_MAX_CH], snd[PIECE_MAX_CH];
static uint8_t fxv[PIECE_MAX_CH][FX_N];          /* FX: each channel's effects; (US-89) the page shown: MIX EFFECTS FILTER */
static uint32_t fxpage;
#define FX_PAGES 5u                             /* (US-91) MIX, EFFECTS, FILTER, (US-101) ADSR, SONG */
#define FX_ENV 3u
#define FX_SONG 4u
static uint8_t envv[PIECE_MAX_CH][4];          /* (US-101) each part's ATTACK DECAY SUSTAIN RELEASE: 0 its sound's, else value + 1 */
static uint8_t long_mix[PIECE_MAX_CH][2];       /* VOLUME / PAN for a streamed, read-only piece */
static uint32_t sloop, spage;                   /* PLAYER: section loop on; the sections the keys launch (14 a page) */
static int32_t mac_e;                           /* ENERGY -50..+50, SWING 0..100 */
static uint32_t mac_s;
static char mac_txt[16];
static char snext[24];                          /* "NEXT VERSE1" */
static uint32_t st_step, st_base, st_len = 1, st_vel = 100, st_play;   /* STEPS: cursor, start tick, next note; playhead */
static uint32_t rc_seen, rc_shown;              /* REC: the recorder's edits taken in; its state on screen */
#define SECT_KEY0 13u                           /* F#4: the first key above the mute keys */
#define SECT_KEYS 14u
#define OCT_BUTTONS (1u << BTN_OCT_DOWN | 1u << BTN_OCT_UP)
static const char *status = "";
static uint32_t act_shown;                      /* (US-108) the PLAYER's lit parts as drawn */
static char title[PIECE_NAME + 1];
static uint32_t title_at;                       /* (US-110) when a piece was opened: its name flashes on the footer */

static void app_audio(int32_t *out, uint32_t n)
{
    uint32_t i;
    for (i = 0; i + CTL <= n; i += CTL) {
        synth_apply();
        player_tick(CTL);
        rc_audio(out + 2u * i, CTL);            /* (the count-in's click) */
        synth_render(out + 2u * i, CTL);
    }
}

#define SPLASH_MS 1200u
static uint32_t splash_on = 1;                /* the start screen is up: the first screen waits (US-55) */
static int app_sysex(const uint8_t *p, uint32_t n) { splash_on = 0; return xfer_frame(p, n, fm1_ms, player_playing()); }
static void lib_tidy_say(void)                  /* (US-63) LIBRARY's footer while entries move; redrawn after */
{
    if (scr == 0 && !splash_on) u_status(LIB_STATUS_Y, "TIDYING LIBRARY", C_ACC);
    dirty |= D_FOOT;
}

/* MIDI IN: notes on the piece's channels (live.c), as long as the synth's queue has room for what one may post (so a
 * call from a redraw never waits); a lost note message (the main loop only): every MIDI note ends */
static void ic_midi(uint32_t st, uint32_t d1, uint32_t d2);
static void midi_in(int main_loop)
{
    uint8_t st, d1, d2;
    while (sq_w - sq_r <= 32u - 2u && midi_get(&st, &d1, &d2))
        if (scr && scr != 5u) lk_midi(st, d1, d2, sel, pl_v.nch);   /* (not in LIBRARY or NEW SONG: no piece open) */
        else if (scr == 5u) ic_midi(st, d1, d2);                /* (US-82: NEW SONG, your idea being played) */
    if (main_loop && midi_in_lost) {
        midi_in_lost = 0;
        lk_midi_off();
    }
}

static void app_idle(void)
{
    if (idle_ok) midi_in(0);
    player_stream();                            /* (US-48: a long redraw keeps the windows filled too) */
}

static uint32_t status_n;                       /* (each set_status: LIBRARY shows what its own buttons said) */
static const char *lib_msg;
static uint32_t lib_msg_at;
static uint32_t br_big;                         /* (US-72) till when PLAYER shows the sound browser's card */
static void set_status(const char *s) { status = s; status_n++; dirty |= D_FOOT; br_big = 0; }   /* (a word: the card goes) */
static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* (US-48) a piece longer than play_buf: its head in play_buf, the rest streamed from flash (player.c); play only */
#define LONG_NONE 0xFFFFFFFFu
static uint32_t long_id = LONG_NONE, late_seen;
/* (US-58) two readers: long_rd[long_at] reads the playing piece, the other a set's next one (long_nx_len bytes, 0:
 * none armed streamed); they trade places at its switch */
static uint32_t long_ids[2] = {LONG_NONE, LONG_NONE}, long_at, long_nx_len;
static int long_read(uint32_t k, uint32_t off, uint8_t *dst, uint32_t n)
{
    int i = lib_find(long_ids[k]);
    return i < 0 ? LIB_NONE : lib_pread((uint32_t)i, off, dst, n);
}
static int long_rd0(uint32_t off, uint8_t *dst, uint32_t n) { return long_read(0, off, dst, n); }
static int long_rd1(uint32_t off, uint8_t *dst, uint32_t n) { return long_read(1, off, dst, n); }
static const piece_rd_t long_rd[2] = {long_rd0, long_rd1};
#define GONE_SAY "DELETED: OPEN ANOTHER"     /* (US-64) PLAY on a long piece deleted under it: nothing plays */
static int play_only(void)                      /* 1: the piece is streamed, the edit refused (nothing changed) */
{
    if (long_id == LONG_NONE) return 0;
    set_status("TOO LONG TO EDIT: PLAY ONLY");
    return 1;
}

static void post(uint32_t op, uint32_t ch, uint32_t a, uint32_t b)
{
    while (synth_post(op, ch, a, b)) platform_poll();   /* (the audio interrupt drains it within 6 ms) */
}

static void set_tempo(uint32_t x10)               /* the player's and the delay's */
{
    player_tempo(x10);
    post(SC_TEMPO, 0, x10 & 255u, x10 >> 8);
}

/* ALGORITHM turned d clicks on channel ch (US-98; PRESETS before): the next sound in its type (US-72, synth.c cat_walk); a drum channel
 * (DRUMS, PERC) walks DRUMS (the kits) only, the rest never it: a sound of the other kind goes to that kind's first */
static uint32_t ch_kit(uint32_t ch) { return role[ch] == ROLE_DRUMS || role[ch] == ROLE_PERC; }
static uint32_t sound_turn(uint32_t ch, int32_t d)
{
    uint32_t kit = ch_kit(ch), s = snd[ch];
    if ((cat_of(s) == CAT_DRUMS) != kit) return cat_first(kit ? CAT_DRUMS : CAT_KEYS);
    return cat_walk(s, d);
}

/* (US-72, decision 99) the sound browser in PLAYER: ALGORITHM turns the selected channel's category, PRESETS the sound
 * in it; br_big: till when the knob bar's place shows the category and the sound large (each turn 1.5 s); br_last:
 * each channel's last sound (id + 1; 0: none) in each category, where ALGORITHM lands coming back (until another
 * piece opens or a channel is added / removed) */
static uint8_t br_last[PIECE_MAX_CH][CAT_N];
static char br_cat[24], br_txt[48];
#define BR_MS 2500u                             /* (US-85: 1.5 s was missed while turning) */
static void br_show(void)                       /* "PADS 3/6  #118", and the footer "PADS 3/6  #118  SOFT PAD"; (US-85)
                                                 * #n: the sound's own number of all, to find it again; the card in PLAYER,
                                                 * the footer on every screen PRESETS turns a sound on */
{
    uint32_t s = snd[sel], c = cat_of(s);
    ui_fmt(br_cat, sizeof br_cat, "%s %u/%u  #%u", c < CAT_N ? CAT_NAME[c] : "?", cat_pos(s), cat_size(c), s + 1u);
    ui_fmt(br_txt, sizeof br_txt, "%s  %s", br_cat, sound_name(s));
    set_status(br_txt);
    if (scr == 1u) br_big = (fm1_ms + BR_MS) | 1u;
}
static void br_forget(void) { __builtin_memset(br_last, 0, sizeof br_last); br_big = 0; }

static const char *const VM_NAME[VM_N] = {"POLY", "AUTO", "MONO", "LEGATO", "UNISON", "MONO LO", "MONO HI", "LEG LO",
                                          "LEG HI", "UNI LO", "UNI HI"};   /* (US-60: LO / HI the note priority) */
static const uint8_t *ch_rec(uint32_t ch) { return play_buf + PIECE_HDR + ch * PIECE_CHREC; }

/* channel ch's voice as its sound plays it: SLOOP's mode (V_POLY / V_MONO / V_LEGATO) and glide (synth.c voice_apply) */
static void voice_of(uint32_t ch, int16_t *m, int16_t *g)
{
    int16_t gm;
    uint32_t vm = piece_mode(play_buf, ch);
    vm = vm_voice(vm);                          /* (US-60: the voice, whatever its note priority) */
    *m = vm == VM_MONO ? V_MONO : vm == VM_LEGATO ? V_LEGATO : vm == VM_UNISON ? V_UNISON : V_POLY;
    *g = (int16_t)ch_rec(ch)[PIECE_CH_GLIDE];
    if (vm == VM_AUTO) sloop_voice(sounds[snd[ch]].e, sounds[snd[ch]].pr, m, g, &gm);
    if (sounds[snd[ch]].e->oneshot) *m = V_POLY, *g = 0;
}

static void voice_post(uint32_t ch)             /* the piece's voice of channel ch to the synth (US-89: and its level) */
{
    post(SC_VOICE, ch, piece_mode(play_buf, ch), ch_rec(ch)[PIECE_CH_GLIDE]);
    post(SC_LEVEL, ch, ch_rec(ch)[PIECE_CH_VOL], ch_rec(ch)[PIECE_CH_PAN]);   /* (an undone VOLUME / PAN too) */
}

/* the footer: "VOICE 2 AUTO LEGATO GLIDE 36" (AUTO: what the sound brings) */
static void voice_status(uint32_t ch)
{
    static const char *const V_NAME[3] = {"POLY", "MONO", "LEGATO"};
    static char b[40];
    int16_t m, g;
    voice_of(ch, &m, &g);
    if (piece_mode(play_buf, ch) == VM_AUTO) ui_fmt(b, sizeof b, "VOICE %u AUTO %s GLIDE %u", ch + 1u, V_NAME[m], (uint32_t)g);
    else ui_fmt(b, sizeof b, "VOICE %u %s GLIDE %u", ch + 1u, VM_NAME[piece_mode(play_buf, ch)], (uint32_t)g);
    set_status(b);
}

/* KNOB3 (dm) / KNOB4 (dg) in PLAYER: the selected channel's voice mode AUTO, POLY, MONO, LEGATO, (US-60) UNISON, each
 * of the last three LAST then LO then HI (its note priority) (turning, it stops at the ends), its glide 0..127; a glide turned in AUTO overrides it with the mode the sound plays. An edit of the piece:
 * SAVE keeps it */
static void voice_turn(int32_t dm, int32_t dg)
{
    static const uint8_t ORDER[VM_N] = {VM_AUTO, VM_POLY, VM_MONO, VM_MONO_LO, VM_MONO_HI, VM_LEGATO, VM_LEGATO_LO,
                                        VM_LEGATO_HI, VM_UNISON, VM_UNISON_LO, VM_UNISON_HI};
    uint32_t vm = piece_mode(play_buf, sel), i, g = ch_rec(sel)[PIECE_CH_GLIDE];
    int r = ED_OK;
    if (play_only()) return;
    for (i = 0; i < VM_N && ORDER[i] != vm; i++) {}
    if (dm) vm = ORDER[clampi((int32_t)i + dm, 0, (int32_t)VM_N - 1)];
    if (dg) {
        if (vm == VM_AUTO) {
            int16_t m, gg;
            voice_of(sel, &m, &gg);
            vm = m == V_MONO ? VM_MONO : m == V_LEGATO ? VM_LEGATO : VM_POLY;
            g = (uint32_t)gg;
        }
        g = (uint32_t)clampi((int32_t)g + dg, 0, (int32_t)PIECE_MAX_GLIDE);
    }
    edit_mark();
    if (vm != piece_mode(play_buf, sel)) r = edit_chan(play_buf, sel, PIECE_CH_MODE, vm);
    if (r == ED_OK && g != ch_rec(sel)[PIECE_CH_GLIDE]) r = edit_chan(play_buf, sel, PIECE_CH_GLIDE, g);
    if (r == ED_OK) { edited = 1; discard = 0; dirty |= D_HEAD; }
    voice_post(sel);
    voice_status(sel);
}

static uint32_t add_on;                         /* (US-85) PLAYER: the `+ NEW PART` row picked */
/* (US-95) a sound picked by hand while EVOLVE plays: the part's, kept when EVOLVE stops (the song it restores takes
 * it), and EVOLVE never moves that part's sound again this session */
static void ev_hand(uint32_t ch)
{
    if (!ev_run || ch >= PIECE_MAX_CH) return;
    ev_snd0[ch] = snd[ch];
    ev.hand |= (uint8_t)(1u << ch);
    ev.snd[ch] = snd[ch];
}
static void chan_add(void);
/* (US-96) a turn of PRESETS or ALGORITHM on the `+ NEW PART` row: the part is added (as a key adds it) and the turn is
 * its, never the part above's; 0: none added (streamed, or the piece full: said), the turn goes nowhere */
static int add_by_turn(void)
{
    uint32_t n = pl_v.nch;
    add_on = 0;
    dirty |= D_STRIPS;
    if (play_only()) return 0;
    rg_settle();
    chan_add();
    return sel == n;
}
static void sound_next(int32_t d)               /* PRESETS: the selected channel's next sound, heard at once */
{
    if (add_on && !add_by_turn()) return;
    snd[sel] = (uint8_t)sound_turn(sel, d);
    post(SC_SOUND, sel, snd[sel], 0);           /* (0: the role kept) */
    ev_hand(sel);
    br_show();                                  /* (US-85: EDIT, STEPS too: the footer) */
}

static void cat_next(int32_t d)                 /* (US-72) ALGORITHM in PLAYER: the selected channel's next category */
{
    uint32_t s, c, to;
    if (add_on && !add_by_turn()) return;       /* (US-96) on `+ NEW PART`: the new part's category */
    s = snd[sel]; c = cat_of(s); to = cat_turn(c, d, ch_kit(sel));
    if (c < CAT_N) br_last[sel][c] = (uint8_t)(s + 1u);
    if (to != c) {                              /* (a drums channel stays in DRUMS: only shown) */
        s = br_last[sel][to] ? br_last[sel][to] - 1u : cat_first(to);
        snd[sel] = (uint8_t)s;
        post(SC_SOUND, sel, s, 0);
        ev_hand(sel);
    }
    br_show();
}

/* ---- setlists (US-46) ----
 * Up to SET_MAX library pieces (by id) in an order, kept in blob 2. LIBRARY: ARP adds the selected piece, GLO clears
 * the set, SEQ plays it: the first piece opens and plays; in its last bar the next is read into xf_buf and armed as a
 * live send (lv_prepare: no new playback path), so it takes over at the end with no gap; lv_take then treats it as
 * the library piece it is (loaded_id, not unsaved). The last piece plays once and stops (SET DONE). Any stop, a piece
 * pushed meanwhile or HOME ends the set. Pieces gone from the library drop out when the set starts. */
#define SET_MAX 16u
#define SET_MAGIC 0x31544553u                   /* "SET1" */
#define SET_NONE 0xFFFFFFFFu
static struct { uint32_t magic, n, id[SET_MAX]; } setl;
static uint32_t set_on, set_at, set_take = SET_NONE;   /* a set playing; its piece playing; the next one armed */
static char set_msg[48];

static void set_load(void)
{
    if (blob_load(2, &setl, sizeof setl) || setl.magic != SET_MAGIC || setl.n > SET_MAX) {
        __builtin_memset(&setl, 0, sizeof setl);
        setl.magic = SET_MAGIC;
    }
}
static int set_save(void) { setl.magic = SET_MAGIC; return blob_save(2, &setl, sizeof setl); }

/* Saving an edit replaces the library ID. Keep existing setlist positions linked to the song. */
static int set_relink(uint32_t old_id, uint32_t new_id)
{
    uint32_t i, changed = 0;
    for (i = 0; i < setl.n; i++) {
        if (setl.id[i] != old_id) continue;
        setl.id[i] = new_id;
        changed = 1;
    }
    if (!changed) return 0;
    if (!set_save()) return 0;
    for (i = 0; i < setl.n; i++) if (setl.id[i] == new_id) setl.id[i] = old_id;
    return -1;
}

static void set_say(const char *what, uint32_t k, const char *name)   /* "SET 2/3 NAME", "SET 3: NAME", "SKIPPED NAME" */
{
    char n[PIECE_NAME + 1];
    uint32_t i;
    for (i = 0; i < PIECE_NAME && name[i]; i++) n[i] = name[i] >= 32 && name[i] <= 126 ? name[i] : '?';
    n[i] = 0;
    if (what[0] == 'P') ui_fmt(set_msg, sizeof set_msg, "SET %u/%u %s", (unsigned)(k + 1u), (unsigned)setl.n, n);
    else if (what[0] == 'A') ui_fmt(set_msg, sizeof set_msg, "SET %u: %s", (unsigned)k, n);
    else ui_fmt(set_msg, sizeof set_msg, "SKIPPED %s", n);
    set_status(set_msg);
}


/* ---- live send (US-34) ----
 * A piece staged while playing (xfer.c) is armed in the player, which switches to it at the next bar line in the
 * interrupt (player.c pl_swap) and calls lv_apply() there: the synth's set-up for it, prepared here beforehand (lv_tab),
 * so its first note already has its sound. The main loop then copies its bytes into play_buf (lv_take: no second piece
 * buffer, only this table) and treats it as an unsaved piece: saved, with its choices, when playback stops.
 *
 * What carries over, channel by channel ("changed on the device", 34.2): this firmware keeps no per-piece edit flags
 * for the mix, but each choice has a value the piece itself gives, so a channel counts as changed exactly when its
 * current value differs from that: its sound vs the piece's sound (as open_piece resolves it), its effects vs the
 * role's defaults (fx_defaults), a mute or solo always (a piece holds none). A choice SAVEd earlier for the playing
 * piece (prefs) counts too: it was made on the device. Changed: kept on the same channel of the new piece (a sound
 * only if it fits the new channel: a drum kit on a drum channel, a melodic sound on a melodic one), else the new
 * piece's own. Voice mode / glide, volume / pan and tempo are the piece's own (they live in its bytes). A channel the
 * new piece lacks is dropped: its notes let go, its mute / solo cleared, the default silent set-up as open_piece's.
 *
 * Unsaved edits are never dropped (decision 53): while the playing piece has edits not in the library or a SAVE
 * waiting for the stop (edited), the staged piece does not switch (footer NEXT AT STOP: <name>); once
 * stopped, the old piece's edits go as a stop always takes them (saved if SAVE was pressed, else kept open), then the
 * staged piece is saved, newest at the top of LIBRARY (xfer_poll runs after the stop's own save). A live piece not
 * yet saved (lv_unsaved) is not an edit (decision 55): the next piece still switches at the bar, and the replaced one
 * is not saved (fm1c / Studio say so). */
typedef struct { uint8_t role, snd, mode, glide, vol, pan, fx[FX_N], env[4]; } lv_ch_t;
static lv_ch_t lv_tab[PIECE_MAX_CH];            /* the next piece's synth set-up (the main loop writes, lv_apply reads) */
static volatile uint32_t lv_tempo;
static int32_t lv_energy, lv_swing;
static uint32_t lv_puts, lv_swaps, lv_unsaved;  /* the staged piece armed, the switch taken; the live piece not yet
                                                 * in the library (saved at the stop; not a device edit: holds nothing) */
static char lv_msg[40];                         /* "NEXT: name" / "LIVE: name" */

static uint32_t own_sound(uint32_t s, uint32_t r) { return s < sound_count ? s : sound_default(r); }

/* the footer: what (NEXT / LIVE) and the piece's name, in the screen font's characters (32..126) */
static void lv_status(const char *what, const char *name)
{
    char n[PIECE_NAME + 1];
    uint32_t k;
    for (k = 0; k < PIECE_NAME && name[k]; k++) n[k] = name[k] >= 32 && name[k] <= 126 ? name[k] : '?';
    n[k] = 0;
    ui_fmt(lv_msg, sizeof lv_msg, "%s: %s", what, n);
    set_status(lv_msg);
}

/* the set-up the staged piece starts with, from what plays now (main loop; again each pass while it waits, so a
 * change made meanwhile goes along); arm: hand it to the player */
static void lv_prepare(int arm)
{
    piece_view_t v;
    const pref_t *pref = set_take != SET_NONE ? pref_find(set_take) : 0;
    const fxpref_t *fx = set_take != SET_NONE ? fxpref_find(set_take) : 0;
    const mix_state_t *mix = mix_state_find(set_take);
    uint32_t ch, keep = 0, k, next_mute, next_solo;
    piece_view(xf_buf, &v);
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {
        lv_ch_t *t = &lv_tab[ch];
        uint32_t r = v.ch[ch].role, s = own_sound(v.ch[ch].sound, r), kit = r == ROLE_DRUMS || r == ROLE_PERC;
        uint8_t dfx[FX_N];
        int was = ch < pl_v.nch && ch < v.nch;  /* (a channel both pieces have) */
        t->role = (uint8_t)r; t->mode = v.ch[ch].mode; t->glide = v.ch[ch].glide; t->vol = v.ch[ch].vol; t->pan = v.ch[ch].pan;
        if (pref) s = own_sound(pref->sound[ch], r);
        else if (set_take == SET_NONE && was && snd[ch] != own_sound(pl_v.ch[ch].sound, role[ch]) &&
                 (uint32_t)!!sounds[snd[ch]].e->oneshot == kit) s = snd[ch];
        t->snd = (uint8_t)s;
        if (fx) {
            fxpref_get(fx, ch, t->fx);
            for (k = 0; k < FX_N; k++) t->fx[k] = (uint8_t)fx_clamp(k, t->fx[k]);
        }
        else {
            fx_defaults(role[ch], dfx);
            for (k = 0; k < FX_N && dfx[k] == fxv[ch][k]; k++) {}
            if (set_take == SET_NONE && was && k < FX_N) __builtin_memcpy(t->fx, fxv[ch], sizeof t->fx);
            else fx_defaults(r, t->fx);
        }
        envpref_get(set_take, ch, t->env);
        if (mix && long_nx_len) {
            if (mix->levels[ch][0] <= 127u) t->vol = mix->levels[ch][0];
            if (mix->levels[ch][1] <= 127u) t->pan = mix->levels[ch][1];
        }
        if (ch < v.nch) keep |= 1u << ch;
    }
    lv_tempo = pref && pref->tempo_x10 ? pref->tempo_x10 : v.tempo_x10;
    lv_energy = mix ? clampi(mix->energy, -50, 50) : set_take == SET_NONE ? mac_e : 0;
    lv_swing = mix ? clampi(mix->swing, 0, 100) : set_take == SET_NONE ? (int32_t)mac_s : 0;
    next_mute = keep & (pref ? pref->mute : set_take == SET_NONE ? mute : 0u);
    next_solo = keep & (mix ? mix->solo : set_take == SET_NONE ? solo : 0u);
    if (arm && long_nx_len) player_next_stream(xf_buf, long_nx_len, long_rd[long_at ^ 1u], lv_tempo, next_mute, next_solo);
    else if (arm) player_next(xf_buf, lv_tempo, next_mute, next_solo);
    if (arm) lv_status("NEXT", v.name);
    else { pl_nx_mute = next_mute; pl_nx_solo = next_solo; }
}

/* (the interrupt, at the switch) the synth set up for the new piece, before its first note */
static void lv_apply(void)
{
    uint32_t ch, k;
    if (rg_wait) return;                        /* (US-71) a new take: the same channels, sounds, effects and tempo */
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {
        const lv_ch_t *t = &lv_tab[ch];
        if (chs[ch].sound != t->snd || ch_role[ch] != t->role) { synth_role(ch, t->role); synth_sound(ch, t->snd); }
        synth_voice(ch, t->mode, t->glide);
        synth_level(ch, t->vol, t->pan);
        for (k = 0; k < FX_N; k++) synth_fx(ch, k, t->fx[k]);
        for (k = 0; k < 4u; k++) env_stage[ch][k] = t->env[k];
        synth_env(ch);
    }
    synth_tempo(lv_tempo);
    player_macros(lv_energy, lv_swing);
}

/* the player switched: its bytes into play_buf (the interrupt waits meanwhile), the screens follow the new piece.
 * Never waits on the synth's queue (it runs from a SysEx frame too, lv_put_begins) */
static void lv_take(void)
{
    uint32_t ch, k, n;
    if (player_swaps() == lv_swaps) return;
    lv_swaps = player_swaps();
    if (rc.mode) rc_end(play_buf, ED_OK);       /* (a recording pass ends with the piece it was in) */
    n = long_nx_len ? PIECE_HEAD_MAX : pc_u32(xf_buf + 40);   /* (US-58: a set's long next piece: its head) */
    player_hold();
    for (k = 0; k < n; k++) play_buf[k] = xf_buf[k];
    player_moved(play_buf);
    if (rg_wait) {                              /* (US-71) a new take of one part: the same piece, edited */
        rg_wait = 0;
        for (ch = 0; ch < PIECE_MAX_CH; ch++) { player_mute(ch, (int)(mute >> ch & 1u)); player_solo(ch, (int)(solo >> ch & 1u)); }
        set_tempo(tempo_x10);                   /* (turned while it waited: as turned) */
#ifdef DINGHY_HOST
        printf("%6u ms  REGEN SWITCH tick %u\n", fm1_ms, player_pos());   /* (tests: where it took over) */
#endif
        rg_done();
        return;
    }
    ev_drop();                                  /* (US-87: another piece) */
    if (long_nx_len) long_at ^= 1u;             /* (its reader now reads the playing piece) */
    long_id = long_nx_len ? long_ids[long_at] : LONG_NONE;   /* (US-48: a live-sent piece is all in RAM) */
    long_nx_len = 0;
    xfer_taken();
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {
        role[ch] = lv_tab[ch].role;
        snd[ch] = lv_tab[ch].snd;
        for (k = 0; k < FX_N; k++) fxv[ch][k] = lv_tab[ch].fx[k];
        __builtin_memcpy(envv[ch], lv_tab[ch].env, sizeof envv[ch]);
        long_mix[ch][0] = lv_tab[ch].vol;
        long_mix[ch][1] = lv_tab[ch].pan;
    }
    mute = pl_nx_mute;
    solo = pl_nx_solo;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) { player_mute(ch, (int)(mute >> ch & 1u)); player_solo(ch, (int)(solo >> ch & 1u)); }
    tempo_x10 = lv_tempo;
    mac_e = lv_energy; mac_s = (uint32_t)lv_swing;
    for (k = 0; k < PIECE_NAME + 1u; k++) title[k] = pl_v.name[k];
    title_at = fm1_ms | 1u;
#ifdef DINGHY_HOST
    printf("%6u ms  TITLE %s\n", fm1_ms, title);
#endif
    loaded_id = 0xFFFFFFFFu;                    /* (not in the library yet) */
    edited = fx_dirty = discard = 0;            /* no device edits on it yet */
    lv_unsaved = 1;                             /* saved when playback stops (save_all); replaced before: not saved */
    edit_forget();
    rm_ask = 0;                                 /* (a removal asked of the old piece: forgotten) */
    gen_made = ag_ask = add_on = 0;                      /* (US-67: not composed here) */
    rg_recorded = 0;
    lk_keys_off();
    lk_open(&pl_v);
    if (sel >= pl_v.nch) sel = 0;
    sloop = spage = 0;
    ed_tick = st_base = st_step = 0;
    lv_status("LIVE", pl_v.name);
    if (set_take != SET_NONE) {                 /* (US-46) a set's next piece: the library piece it is */
        int i = lib_find(set_take);
        loaded_id = set_take;
        lv_unsaved = 0;
        set_take = SET_NONE;
        set_at++;
        if (i >= 0) cur = (uint32_t)i;
        if (set_at + 1u >= setl.n) pl_loop = 0; /* (the last: plays once) */
        set_say("P", set_at, pl_v.name);
    }
    dirty = D_ALL;
}

/* (xfer.c) a new put begins: a switch already made is taken first; one still waiting gives way to the newer */
static void lv_put_begins(void)
{
    lv_take();
    if (set_take != SET_NONE) { set_take = SET_NONE; set_on = 0; pl_loop = 1; }   /* (US-46) a push ends the set */
    long_nx_len = 0;
    if (pl_nx) { player_next(0, 0, 0, 0); rg_wait = 0; set_status(""); }   /* (US-71: a new take waiting too) */
}

/* (main loop) a staged piece armed while playing, its set-up kept current; stopped, nothing waits (xfer.c saves it).
 * Unsaved edits on the playing piece: not armed (or withdrawn), it waits for the stop */
static void lv_poll(uint32_t playing)
{
    uint32_t hold = edited, fresh;
    lv_take();
    if (!playing) {                             /* (US-71: a new take waiting: now) */
        if (pl_nx) { player_next(0, 0, 0, 0); if (rg_wait) rg_now(); }
        return;
    }
    if (xf_state != XS_STAGED) return;
    fresh = xf_puts != lv_puts;
    lv_puts = xf_puts;
    if (hold) {
        if (fresh || pl_nx) lv_status("NEXT AT STOP", (const char *)xf_buf + 16);
        if (pl_nx) player_next(0, 0, 0, 0);
    } else if (fresh || !pl_nx) lv_prepare(1);
    else lv_prepare(0);
}

/* open library entry i: copy it to RAM (or its head: streamed), check it, load the player, apply the saved choices */
static void piece_opened(uint32_t id);
static int open_piece(uint32_t i)
{
    const lib_entry_t *e = lib_entry(i);
    int n;
    if (!e) return -1;
    if (mac_e || mac_s) { mac_e = 0; mac_s = 0; player_macros(0, 0); }   /* (US-45) a new piece: no macros */
    player_stop();
    while (player_playing()) platform_poll();
    long_id = long_ids[long_at] = e->len > sizeof play_buf ? e->id : LONG_NONE;
    if (long_id != LONG_NONE ? lib_pread(i, 0, play_buf, PIECE_HEAD_MAX) || piece_check_at(play_buf, e->len, long_rd[long_at]) ||
                                   player_load_stream(play_buf, e->len, long_rd[long_at])
                             : (n = lib_read(i, play_buf, sizeof play_buf)) < 0 || piece_check(play_buf, (uint32_t)n) ||
                                   player_load(play_buf)) {
        long_id = LONG_NONE;
        set_status("CANNOT READ THIS PIECE");
        return -1;
    }
    piece_opened(e->id);
    return 0;
}

/* a piece just loaded into the player (from the library: id, its saved choices applied; else 0xFFFFFFFF, none) */
static void piece_opened(uint32_t id)
{
    const pref_t *pf;
    const mix_state_t *mix = mix_state_find(id);
    uint32_t ch;
    late_seen = 0;
    ev_drop();                                  /* (US-87) */
    loaded_id = id;
    lk_keys_off();
    lk_midi_off();
    lk_open(&pl_v);
    edit_forget();
    edited = fx_dirty = discard = 0;
    ed_tick = 0;
    rm_ask = 0;
    gen_made = ag_ask = add_on = 0;                      /* (US-67: set again by ns_generate when it composed this one) */
    rg_recorded = 0;
    if (gen_form) { gen_form = 0; pl_loop = 1; pl_ring = 0; }   /* (US-76: a SONG's play-once went with it) */
    rg_cancel();                                /* (US-71: a new take of the piece before: gone with it) */
    mo_reset();                                 /* (US-77: a morph waiting: gone with it) */
    br_forget();                                /* (US-72: the browser's places were that piece's) */
    pf_reset();                                 /* (US-83: the pads, the key: that piece's performance) */
    pf = id != 0xFFFFFFFFu ? pref_find(id) : 0;
    post(SC_ALL_OFF, 0, 0, 0);
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {      /* (piece_view: unused channels are OTHER, default sound, volume 0) */
        uint32_t s = pf ? pf->sound[ch] : pl_v.ch[ch].sound;
        role[ch] = pl_v.ch[ch].role;
        snd[ch] = (uint8_t)(s < sound_count ? s : sound_default(role[ch]));
        post(SC_SOUND, ch, snd[ch], role[ch] + 1u);
        post(SC_VOICE, ch, pl_v.ch[ch].mode, pl_v.ch[ch].glide);
        long_mix[ch][0] = mix && long_id != LONG_NONE && mix->levels[ch][0] <= 127u ? mix->levels[ch][0] : pl_v.ch[ch].vol;
        long_mix[ch][1] = mix && long_id != LONG_NONE && mix->levels[ch][1] <= 127u ? mix->levels[ch][1] : pl_v.ch[ch].pan;
        post(SC_LEVEL, ch, long_mix[ch][0], long_mix[ch][1]);
    }
    {
        const fxpref_t *fp = id != 0xFFFFFFFFu ? fxpref_find(id) : 0;
        uint32_t k;
        for (ch = 0; ch < PIECE_MAX_CH; ch++) {
            if (fp) fxpref_get(fp, ch, fxv[ch]);   /* (US-89: BASS, TREBLE packed in) */
            else fx_defaults(role[ch], fxv[ch]);
            for (k = 0; k < FX_N; k++) fxv[ch][k] = (uint8_t)fx_clamp(k, fxv[ch][k]);
            while (synth_fx_post(ch, fxv[ch])) platform_poll();
            envpref_get(id, ch, envv[ch]);      /* (US-101: none kept, or a piece not in the library: its sounds' own) */
            while (synth_env_post(ch, envv[ch])) platform_poll();
        }
    }
    mute = pf ? pf->mute : 0u;
    solo = mix ? mix->solo & ((1u << pl_v.nch) - 1u) : 0u;
    mac_e = mix ? clampi(mix->energy, -50, 50) : 0;
    mac_s = mix ? (uint32_t)clampi(mix->swing, 0, 100) : 0;
    player_macros(mac_e, (int32_t)mac_s);
    sloop = spage = 0;
    player_section_loop(0);
    tempo_x10 = pf && pf->tempo_x10 ? pf->tempo_x10 : pl_v.tempo_x10;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) {
        player_mute(ch, (int)(mute >> ch & 1u));
        player_solo(ch, (int)(solo >> ch & 1u));
    }
    set_tempo(tempo_x10);
    for (ch = 0; ch < PIECE_NAME + 1u; ch++) title[ch] = pl_v.name[ch];
    title_at = fm1_ms | 1u;
#ifdef DINGHY_HOST
    printf("%6u ms  TITLE %s\n", fm1_ms, title);
#endif
    sel = 0;
}

/* LIBRARY: ARP adds the selected piece, GLO clears the set */
static void set_add(uint32_t i)
{
    const lib_entry_t *e = lib_entry(i);
    if (!e) return;
    if (setl.n >= SET_MAX) { set_status("SET FULL (16)"); return; }
    setl.id[setl.n++] = e->id;
    if (set_save()) { setl.n--; set_status("SAVE FAILED"); return; }
    set_say("A", setl.n, e->name);
}

/* drop the set's pieces the library no longer has; how many went */
static uint32_t set_prune(void)
{
    uint32_t k, m = 0, gone;
    for (k = 0; k < setl.n; k++) if (lib_find(setl.id[k]) >= 0) setl.id[m++] = setl.id[k];
    gone = setl.n - m;
    setl.n = m;
    if (gone) set_save();
    return gone;
}

/* play the set from its k-th piece: one that cannot be read is skipped */
static void set_start(uint32_t k)
{
    static char gone_msg[32];
    uint32_t gone = set_prune();
    int i;
    if (!setl.n) { set_status(gone ? "THE SET'S PIECES LEFT THE LIBRARY" : "SET IS EMPTY"); return; }
    for (; k < setl.n; k++) {
        i = lib_find(setl.id[k]);
        if (i >= 0 && !open_piece((uint32_t)i)) break;
        if (i >= 0) set_say("S", 0, lib_entry((uint32_t)i)->name);
    }
    if (k >= setl.n) { set_status("SET DONE"); return; }
    cur = (uint32_t)i;
    set_on = 1;
    set_at = k;
    set_take = SET_NONE;
    pl_loop = setl.n == 1u ? 0u : 1u;           /* (the last piece plays once) */
    scr = 1;
    player_play();
    dirty = D_ALL;
    set_say("P", k, pl_v.name);
    if (gone) { ui_fmt(gone_msg, sizeof gone_msg, "%u PIECE%s LEFT THE SET", (unsigned)gone, gone > 1u ? "S" : ""); set_status(gone_msg); }
}

/* (main loop, a set playing) in the last bar: the next piece armed as a live send, or (unreadable) skipped. A long
 * one (US-58): its head in xf_buf, checked where it lies, armed streamed through the reader the playing piece is not
 * using */
static void set_poll(void)
{
    uint32_t pos = player_pos(), end = pl_v.len_ticks, k = long_at ^ 1u;
    const char *skipped = 0;
    if (!set_on || set_take != SET_NONE || pl_nx || set_at + 1u >= setl.n || edited) return;
    if (xf_state != XS_IDLE || pos + 4u * PIECE_PPQ < end) return;
    while (set_at + 1u < setl.n) {
        int i = lib_find(setl.id[set_at + 1u]), n = -1;
        const lib_entry_t *e = i < 0 ? 0 : lib_entry((uint32_t)i);
        long_nx_len = 0;
        if (e && e->len > sizeof play_buf) {
            long_ids[k] = e->id;
            if (!lib_pread((uint32_t)i, 0, xf_buf, PIECE_HEAD_MAX) && !piece_check_at(xf_buf, e->len, long_rd[k])) long_nx_len = e->len;
        } else if (e) {
            n = lib_read((uint32_t)i, xf_buf, sizeof xf_buf);
        }
        if (long_nx_len || (n >= 0 && !piece_check(xf_buf, (uint32_t)n))) {
            set_take = setl.id[set_at + 1u];
            lv_prepare(1);
            if (skipped) set_say("S", 0, skipped);   /* (US-58: what was skipped stays said until the next plays) */
            else set_say("P", set_at, pl_v.name);   /* (lv_prepare says NEXT: the footer keeps what plays) */
            return;
        }
        if (e) set_say("S", 0, skipped = e->name);
        set_at++;                               /* (unreadable: the one after it) */
    }
    pl_loop = 0;                                /* (none left to follow: this one plays out) */
}

static int mix_state_save(uint32_t id)
{
    mix_state_t *p = mix_state_find(id);
    uint32_t i;
    if (id == UINT32_MAX) return -1;
    if (!p) {
        for (i = 0; i < N_MIX_STATE; i++) {
            if (lib_find(mix_states.p[i].id) >= 0) continue;
            p = &mix_states.p[i];
            break;
        }
        if (!p) return -1;
    }
    p->id = id;
    __builtin_memcpy(p->levels, long_mix, sizeof long_mix);
    p->energy = (int8_t)mac_e;
    p->swing = (uint8_t)mac_s;
    p->solo = (uint8_t)solo;
    return blob_save(5, &mix_states, sizeof mix_states);
}

/* (2.0.2) a NEW song (EVOLVE's SAVE, NEW SONG, a song not yet in the library) leaves LIB_KEEP sectors free: room to
 * save an edited song over itself (the new copy goes in before the old one goes) and to tidy, so the library is never
 * jammed full from the FM-1 itself. A computer's push may still use it all */
#define LIB_KEEP 3u
_Static_assert(sizeof prefs <= SECTOR_MAX && sizeof fxprefs <= SECTOR_MAX && sizeof envprefs <= SECTOR_MAX &&
               sizeof mix_states <= SECTOR_MAX && sizeof devprefs <= SECTOR_MAX && sizeof setl <= SECTOR_MAX,
               "(2.0.2) every settings blob fits its one sector, or SAVE would always fail");
static uint32_t lib_left(void)                 /* new songs of one sector the FM-1 still takes */
{
    uint32_t f = lib_free() / LIB_SECTOR;
    return f > LIB_KEEP ? f - LIB_KEEP : 0u;
}
static int32_t lib_put_new(const char *name, const uint8_t *buf, uint32_t len)
{
    if (len >= 1u && len <= LIB_MAX && (LIB_HDR + len + LIB_SECTOR - 1u) / LIB_SECTOR > lib_left()) return LIB_FULL;
    return lib_put(name, buf, len);
}
#define FULL_SAY "LIBRARY FULL: HOME, FX DELETES"
/* after a new song is kept: its own words, or (5 or fewer left) how many more fit */
static const char *saved_say(const char *say)
{
    static char m[32];
    uint32_t n = lib_left();
    if (n > 5u) return say;
    ui_fmt(m, sizeof m, n ? "SAVED: ROOM FOR %u MORE" : "SAVED: LIBRARY NOW FULL", n);
    return m;
}

static int save_prefs(uint32_t id, uint32_t mutes)
{
    pref_put(id, tempo_x10, snd, mutes);
    fxpref_put(id, (const uint8_t (*)[FX_N])fxv);
    envpref_put(id, (const uint8_t (*)[4])envv);
    return blob_save(0, &prefs, sizeof prefs) || blob_save(1, &fxprefs, sizeof fxprefs) || blob_save(4, &envprefs, sizeof envprefs) ||
           mix_state_save(id);
}

/* Keep the previous entry while committing an edited piece and its choices under the new ID. */
/* (2.0.2) what SAVE would keep: the notes, sounds, effects, envelopes, tempo and mutes as heard */
static uint32_t moment_key(uint32_t mutes)
{
    uint32_t c = lib_crc(0, play_buf, pc_u32(play_buf + 40));
    c = lib_crc(c, snd, sizeof snd);
    c = lib_crc(c, &fxv[0][0], sizeof fxv);
    c = lib_crc(c, &envv[0][0], sizeof envv);
    c = lib_crc(c, (const uint8_t *)&tempo_x10, sizeof tempo_x10);
    return lib_crc(c, (const uint8_t *)&mutes, sizeof mutes);
}
static uint32_t saved_key, saved_for = 0xFFFFFFFFu;   /* (2.0.2) the moment SAVE last kept, and in which song */

/* SAVE (2.0.2, the user: "save button should always save on existing song only"): the song open is saved over (its new
 * copy written, then the old one deleted: one entry, same name); a song not yet in the library is kept once, then saved
 * over from then on. Nothing changed since the last SAVE: nothing written. HOLD SAVE (save_point) keeps a copy */
static void save_all(void)
{
    uint32_t mutes = mute | (ev_run ? ev.mute : 0u);
    if (ev_run && !edited && !lv_unsaved && saved_for == loaded_id && lib_find(loaded_id) >= 0 && moment_key(mutes) == saved_key) {
        set_status("ALREADY SAVED");
        return;
    }
    if (edited || lv_unsaved || ev_run) {
        uint32_t len = pc_u32(play_buf + 40);
        int32_t id = lib_find(loaded_id) < 0 ? lib_put_new(title, play_buf, len) : lib_put(title, play_buf, len);
        if (id >= 0 && (save_prefs((uint32_t)id, mutes) || set_relink(loaded_id, (uint32_t)id))) {
            lib_del((uint32_t)id);
            id = LIB_EIO;
        }
        if (lv_unsaved) {
            lv_unsaved = 0;
            edited = 1;
            xfer_saved(id);
        }
        if (id < 0) { set_status(id == LIB_FULL ? FULL_SAY : "SAVE FAILED"); return; }
#ifdef DINGHY_HOST
        printf("%6u ms  SAVE %d %u %08X\n", fm1_ms, (int)id, len, pc_u32(play_buf + len - 4u));
#endif
        lib_del(loaded_id);
        loaded_id = (uint32_t)id;
        edited = 0;
        if (ev_run) {
            __builtin_memcpy(ev_snd0, snd, sizeof ev_snd0);
            mute = mutes;
            ev_rebase();
        }
        cur = 0;                                /* (newest first: it is the top entry now) */
        dirty |= D_HEAD;
        saved_key = moment_key(mute | (ev_run ? ev.mute : 0u));
        saved_for = loaded_id;
    } else if (save_prefs(loaded_id, mutes)) { set_status("SAVE FAILED"); return; }
    fx_dirty = 0;
    set_status(saved_say("SAVED"));
    {   /* (US-104) a part with no notes: its keys were heard, not recorded */
        static char b[40];
        uint32_t ch;
        for (ch = 0; ch < pl_v.nch && pc_u32(ch_rec(ch) + 8); ch++) {}
        if (ch < pl_v.nch) { ui_fmt(b, sizeof b, "SAVED \xC2\xB7 PART %u EMPTY: USE REC", ch + 1u); set_status(b); }
    }
}

static void keys_status(uint32_t octave_button)                   /* "KEYS D DOR TRIAD OCT+1" / "KEYS OFF" */
{
    static char b[40];
    if (lk.on) lk_label(b, sizeof b, octave_button != 0);
    else ui_fmt(b, sizeof b, "KEYS OFF");
    set_status(b);
}

/* US-84 (SPEC decision 113) KEYS FOLLOW. ENV with KEYS on: off, FOLLOW, TRIAD, 7TH, 9TH, SUS4, POWER, off. FOLLOW: the
 * chord at the playhead (follow.c, a 16th ahead, from the CHORDS / PAD parts; the KEY pad's key) read each 16th in
 * the main loop, lk.fl for the next key pressed (a held note keeps sounding); shown large: `FOLLOW · Am7`, or
 * `FOLLOW: SCALE` (no CHORDS / PAD part, a streamed piece, none heard yet): the keys play the scale */
static uint32_t fl_at = 0xFFFFFFFFu;            /* the 16th last read (0xFFFFFFFF: read at the next pass) */
static char fl_txt[20];
static void fl_cycle(void)
{
    if (lk.follow) { lk.follow = 0; lk.t.p[P_CHORD] = 1; }
    else if (!lk.t.p[P_CHORD]) { lk.follow = 1; lk.fl.root = -1; fl_at = 0xFFFFFFFFu; }
    else lk.t.p[P_CHORD] = (int16_t)((lk.t.p[P_CHORD] + 1) % 6);
    dirty |= D_POS;
}
static void fl_poll(void)                       /* (main loop) the chord sounding, each 16th */
{
    uint32_t at[PIECE_MAX_CH], ch, pos, r = FL_NONE;
    fl_chord_t c = lk.fl;
    if (!lk.on || !lk.follow) return;
    pos = player_pos() / FL_WIN;
    if (pos == fl_at) return;
    fl_at = pos;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) at[ch] = player_local(ch) - player_pos() % FL_WIN;
    if (long_id == LONG_NONE) r = fl_infer(&pl_v, at, pl_xpv, &c);   /* (streamed: its notes are not all here: the scale) */
    if (r == FL_NONE) c.root = -1;
    if (r != FL_QUIET && (c.root != lk.fl.root || c.shape != lk.fl.shape || c.n != lk.fl.n || __builtin_memcmp(c.tone, lk.fl.tone, sizeof c.tone)))
        { lk.fl = c; dirty |= D_POS; }
    if (lk.fl.root < 0) ui_fmt(fl_txt, sizeof fl_txt, "FOLLOW: SCALE");
    else { char n[10]; fl_name(&lk.fl, n, sizeof n); ui_fmt(fl_txt, sizeof fl_txt, "FOLLOW \xC2\xB7 %s", n); }
}

static void seq_toggle(void)                    /* SEQ: the section loop */
{
    if (!pl_v.nsect) set_status("NO SECTIONS");
    else { sloop ^= 1u; player_section_loop((int)sloop); set_status(sloop ? "SECTION LOOP ON" : "SECTION LOOP OFF"); }
    dirty |= D_SECT;
}

static void play_save(uint32_t pressed)         /* PLAY, SAVE: as in PLAYER */
{
    if (pressed & 1u << BTN_PLAY) {
        if (player_playing()) { player_stop(); set_status("STOPPED"); }
        else { player_play(); set_status(player_gone() ? GONE_SAY : "PLAYING"); }
    }
    if (pressed & 1u << BTN_SAVE) save_all();   /* (US-104) at once, playing or not: a power cut or HOME next loses nothing */
}

/* REC: what the recorder did shows (the piece edited, the footer, the REC mark) */
static void rc_sync(void)
{
    if (rc.ops != rc_seen) {
        rc_seen = rc.ops;
        rg_recorded |= 1u << rc.ch;
        edited = 1;
        discard = 0;
    }
    if (rc.msg) { set_status(rc.msg); rc.msg = 0; }
    if (rc.mode != rc_shown) { rc_shown = rc.mode; dirty |= D_ALL; }
}

static const uint8_t WHITE_KEY[8] = {0, 2, 4, 6, 7, 9, 11, 12};   /* F3 G3 A3 B3 C4 D4 E4 F4: fm1_in.notes bits */

/* US-39: add / remove a channel (PLAYER, holding SEL: OCT+ adds one after the last, OCT- removes the selected one,
 * once PLAY says yes). The per-channel choices (sound, effects, mute, solo) move with their channels; an edit. */
static const uint8_t NS_ROLES[PIECE_MAX_CH];
static void chan_synth(uint32_t ch)             /* channel ch's set-up to the synth */
{
    post(SC_SOUND, ch, snd[ch], role[ch] + 1u);
    voice_post(ch);                             /* (and its level, as the piece has it now) */
    while (synth_fx_post(ch, fxv[ch])) platform_poll();
    while (synth_env_post(ch, envv[ch])) platform_poll();   /* (US-101) */
    player_mute(ch, (int)(mute >> ch & 1u));
    player_solo(ch, (int)(solo >> ch & 1u));
}
static void chan_add(void)
{
    static char b[40];
    uint32_t n = pl_v.nch, r = ROLE_OTHER, i, k;
    int e;
    for (i = 0; i < PIECE_MAX_CH && r == ROLE_OTHER; i++) {   /* the first of NEW SONG's roles the piece lacks */
        for (k = 0; k < n && role[k] != NS_ROLES[i]; k++) {}
        if (k == n) r = NS_ROLES[i];
    }
    if (n >= PIECE_MAX_CH) { set_status("8 CHANNELS MAX"); return; }
    if (ev_run) ev_lost();                      /* (US-95) a part added while EVOLVE plays: STOP keeps the song as heard */
    if (rc.mode) rc_end(play_buf, ED_OK);
    player_hold();
    e = edit_chan_add(play_buf, r, 255u);
    player_edited();
    if (e) { set_status("PIECE FULL"); return; }
    role[n] = (uint8_t)r;
    snd[n] = (uint8_t)sound_default(r);
    br_forget();
    fx_defaults(r, fxv[n]);
    __builtin_memset(envv[n], 0, 4);            /* (US-101: its sound's own envelope) */
    mute &= ~(1u << n); solo &= ~(1u << n);
    chan_synth(n);
    sel = n;
    edited = 1;
    lk.on = 1;                                  /* (US-85) a part added is a part to play: the keys play it at once, in
                                                 * its role's sound (PRESETS another), REC records them into it */
    ui_fmt(b, sizeof b, "PART %u %s: KEYS PLAY IT", n + 1u, ROLE_NAME[r < ROLE_COUNT ? r : ROLE_OTHER]);
    set_status(b);
    dirty |= D_ALL;
}
static void chan_remove(uint32_t k)
{
    static char b[40];
    uint32_t n = pl_v.nch, j, f, lo;
    if (ev_run) ev_lost();                      /* (US-95) a part removed while EVOLVE plays: STOP keeps the song as heard */
    if (rc.mode) rc_end(play_buf, ED_OK);
    player_hold();
    if (edit_chan_remove(play_buf, k)) { player_edited(); set_status("A SONG NEEDS 1 CHANNEL"); return; }
    player_edited();
    br_forget();
    for (j = k; j + 1u < n; j++) {
        role[j] = role[j + 1u]; snd[j] = snd[j + 1u];
        for (f = 0; f < FX_N; f++) fxv[j][f] = fxv[j + 1u][f];
        for (f = 0; f < 4u; f++) envv[j][f] = envv[j + 1u][f];
    }
    __builtin_memset(envv[n - 1u], 0, 4);
    role[n - 1u] = pl_v.ch[n - 1u].role;        /* (piece_view: an unused channel) */
    snd[n - 1u] = (uint8_t)sound_default(role[n - 1u]);
    fx_defaults(role[n - 1u], fxv[n - 1u]);
    lo = (1u << k) - 1u;
    mute = (mute & lo) | (mute >> (k + 1u) << k);
    solo = (solo & lo) | (solo >> (k + 1u) << k);
    rg_recorded = (rg_recorded & lo) | (rg_recorded >> (k + 1u) << k);
    post(SC_ALL_OFF, 0, 0, 0);                  /* its notes let go at once; the moved channels' set-ups follow them */
    for (j = 0; j < PIECE_MAX_CH; j++) chan_synth(j);
    if (sel >= pl_v.nch) sel = pl_v.nch - 1u;
    edited = 1;
    ui_fmt(b, sizeof b, "CH %u REMOVED", k + 1u);
    set_status(b);
    dirty |= D_ALL;
}

/* (US-78) SEL held in PLAYER on a piece composed here: the footer's GROOVE; let go, the word it replaced (unless
 * something was said meanwhile) */
static uint32_t sel_in;
static const char *sel_prev = "";
static char sel_g[24];
static void sel_let_go(void)
{
    if (!sel_in) return;
    sel_in = 0;
    if (status == sel_g) set_status(sel_prev);
}

/* US-83 (decision 110) PERFORM: in PLAYER with KEYS off, the black keys below the section keys (unused there) play
 * the piece live, never written to it (player.c does it): F#3 FILL, G#3 BREAK, A#3 BUILD (held: on from the next 1/16;
 * let go: off at the next bar line; BUILD's end is the DROP), C#4 / D#4 the key -1 / +1 (at the next bar line,
 * -6..+6, kits never moved). Said large in the position's place while held (`FILL`, `BREAK`, `BUILD 2/4`, `DROP!`
 * for a beat, `KEY +2  D MAJ` 1 s). Stopped, another piece: all off, the key 0 */
static const uint8_t PF_KEY[5] = {1, 3, 5, 8, 10};   /* F#3 G#3 A#3 C#4 D#4: fm1_in.notes bits */
#define PF_HINT "BLACK: FILL BREAK BUILD KEY-+"
#define PF_AGAIN_MS 1000u                       /* (US-109) then this long: "PLAYING · ENV AGAIN" (a composed song) */
static uint32_t pf_sn, pf_st;
static char ns_msg[40];                         /* (NEW SONG's line for a song composed, below) */
static int pf_plain(const char *s)              /* a line that says nothing to act on */
{
    const char *p = "PLAYING";
    uint32_t i;
    if (s == ns_msg || !s[0]) return 1;
    for (i = 0; p[i] && s[i] == p[i]; i++) {}
    return !p[i] && !s[i];
}
static int32_t pf_key;
static uint32_t pf_kbig, pf_dbig, pf_drops;
static char pf_txt[24], pf_ktxt[24], pf_said[24];
static void pf_reset(void) { pf_key = 0; player_key(0); player_pads(0); pf_kbig = pf_dbig = 0; pf_drops = pl_drops; }
static uint32_t pf_held(void)                   /* the pads held, as player.c's bits (FILL only with a drums part) */
{
    uint32_t k, b = 0;
    for (k = 0; k < 3u; k++) if (fm1_in.notes >> PF_KEY[k] & 1u) b |= 1u << k;
    return pl_drum == PL_NONE ? b & ~(uint32_t)PP_FILL : b;
}
static void pf_input(uint32_t keys)
{
    uint32_t k;
    for (k = 0; k < 5u; k++) {
        int32_t want;
        if (!(keys >> PF_KEY[k] & 1u)) continue;
        if (!player_playing()) { set_status("PLAY FIRST, THEN BLACK KEYS"); continue; }
        if (k == 0u && pl_drum == PL_NONE) { set_status("NO DRUMS"); continue; }
        if (k < 3u) { player_pad_tap(k); continue; }
        want = pf_key + (k == 3u ? -1 : 1);
        pf_key = clampi(want, -6, 6);
        player_key(pf_key);
        if (gen_made) ui_fmt(pf_ktxt, sizeof pf_ktxt, "KEY %s%u  %s %s", pf_key > 0 ? "+" : pf_key < 0 ? "-" : "",
                             (uint32_t)(pf_key < 0 ? -pf_key : pf_key), NS_KEY[(uint32_t)((int32_t)gen_o.key + 12 + pf_key) % 12u],
                             gen_o.mood ? "MIN" : "MAJ");
        else ui_fmt(pf_ktxt, sizeof pf_ktxt, "KEY %s%u", pf_key > 0 ? "+" : pf_key < 0 ? "-" : "", (uint32_t)(pf_key < 0 ? -pf_key : pf_key));
        pf_kbig = (fm1_ms + 1000u) | 1u;
        set_status(want > 6 ? "KEY +6 IS THE HIGHEST" : want < -6 ? "KEY -6 IS THE LOWEST" : "KEY CHANGES AT THE NEXT BAR");
    }
}
/* (main loop) what the position's place says for the pads and the key now (0: nothing); a change redraws it */
static const char *pf_big(uint32_t playing)
{
    uint32_t v = pl_ppv, i;
    const char *t = 0;
    if (pl_drops != pf_drops) { pf_drops = pl_drops; pf_dbig = (fm1_ms + 600000u / (tempo_x10 ? tempo_x10 : 1200u)) | 1u; }
    if (pf_dbig && (int32_t)(fm1_ms - pf_dbig) >= 0) pf_dbig = 0;
    if (pf_kbig && (int32_t)(fm1_ms - pf_kbig) >= 0) pf_kbig = 0;
    if (!playing) t = 0;
    else if (pf_dbig) t = "DROP!";
    else if (v & PP_BUILD) { ui_fmt(pf_txt, sizeof pf_txt, "BUILD %u/4", (v >> 8 & 3u) + 1u); t = pf_txt; }
    else if (v & PP_FILL) t = "FILL";
    else if (v & PP_BREAK) t = "BREAK";
    else if (pf_kbig) t = pf_ktxt;
    for (i = 0; t && t[i] && t[i] == pf_said[i]; i++) {}
    if (t ? t[i] != pf_said[i] : pf_said[0] != 0) {
        for (i = 0; t && t[i] && i + 1u < sizeof pf_said; i++) pf_said[i] = t[i];
        pf_said[i] = 0;
        dirty |= D_POS;
    }
    return t;
}

static void mac_turn(int32_t de, int32_t ds)     /* ENERGY and SWING, heard at once */
{
    int32_t old_e = mac_e;
    uint32_t old_s = mac_s;
    if (de) { mac_e = clampi(mac_e + de, -50, 50); ui_fmt(mac_txt, sizeof mac_txt, "ENERGY %s%u", mac_e > 0 ? "+" : mac_e < 0 ? "-" : "", (unsigned)(mac_e < 0 ? -mac_e : mac_e)); }
    if (ds) { mac_s = (uint32_t)clampi((int32_t)mac_s + ds, 0, 100); ui_fmt(mac_txt, sizeof mac_txt, "SWING %u", (unsigned)mac_s); }
    if (de || ds) { player_macros(mac_e, mac_s); set_status(mac_txt); }
    if (mac_e != old_e || mac_s != old_s) { fx_dirty = 1; discard = 0; }
}
#define ADD_SAY "PLAY A KEY: A NEW PART"
static void part_mute_toggle(uint32_t ch, int white_key)
{
    static char msg[40];
    uint32_t mask = 1u << ch;
    mute ^= mask;
    player_mute(ch, (int)(((mute | (ev_run ? ev.mute : 0u)) & mask) != 0u));
    ui_fmt(msg, sizeof msg, mute & mask ? (white_key ? "%s MUTED \xC2\xB7 ARP PLAYS KEYS" : "%s MUTED") : "%s ON",
           ROLE_NAME[role[ch] < ROLE_COUNT ? role[ch] : ROLE_OTHER]);
    set_status(msg);
    dirty |= D_STRIPS;
}

static void player_input(uint32_t pressed, uint32_t keys)
{
    int32_t d;
    uint32_t k;
    if (add_on && !rc.mode && pressed & 1u << BTN_GLO) { set_status("ADD A PART FIRST"); return; }
    if (add_on && (keys || (pressed & 1u << BTN_ARP))) {   /* (US-85) `+ NEW PART` picked: a key (or ARP) adds it, the
                                                 * keys on, and that key already plays in it */
        add_on = 0;
        pressed &= ~(1u << BTN_ARP);
        if (play_only()) return;
        rg_settle();
        chan_add();
    } else if (add_on && pressed) { add_on = 0; dirty |= D_STRIPS; }
    if (rm_ask && (pressed & 1u << BTN_PLAY)) { k = rm_ask - 1u; rm_ask = 0; rg_settle(); chan_remove(k); return; }   /* yes (any
                                                 * other button: the main loop keeps it) */
    if (gen_made && !lk.on && (pressed & 1u << BTN_ENV)) { again(); return; }   /* (US-67) AGAIN (KEYS: ENV is the chord) */
    if ((fm1_in.buttons & 1u << BTN_SEL) && (pressed & OCT_BUTTONS)) {
        static char b[40];
        if (play_only()) return;
        rg_settle();                            /* (US-71: an edit: a new take still waiting is heard first) */
        if (pressed & 1u << BTN_OCT_UP) chan_add();
        else if (pl_v.nch < 2u) set_status("A SONG NEEDS 1 CHANNEL");
        else { rm_ask = sel + 1u; ui_fmt(b, sizeof b, "REMOVE CH %u? PLAY = YES", sel + 1u); set_status(b); }
        return;
    }
    if (rc.mode && (pressed & (1u << BTN_PLAY | 1u << BTN_REC))) {   /* the pass (or its count-in) ends */
        rc_end(play_buf, ED_OK);
        pressed &= ~(1u << BTN_REC);
    }
    if ((pressed & 1u << BTN_REC) && !play_only()) { rg_settle(); if (ev_run) ev_lost(); rc_arm(sel); }   /* (US-95: a take recorded kept) */
    if (pressed & 1u << BTN_GLO) {
        if (!rc.mode) regen();
        else { rc.replace ^= 1u; rc_label(); }
    }
    if ((d = fm1_enc_take(ENC_ALGORITHM))) { sound_next(d); dirty |= D_STRIPS; }   /* (US-98, decision 125) the sound,
                                                 * in its type (PRESETS the type); KEYS on or off, playing or not */
    if (pressed & 1u << BTN_PLAY) {
        if (player_playing()) { player_stop(); set_status("STOPPED"); }
        else { player_play(); set_status(player_gone() ? GONE_SAY : "PLAYING"); }
    }
    if (pressed & 1u << BTN_SAVE) { sv_t = fm1_ms | 1u; sv_used = 0; }   /* (2.0.2) SAVE: the song saved over when let go;
                                                 * held SV_HOLD_MS, a copy of this moment kept as a new song (a save point) */
    if (sv_t) {
        if (!(fm1_in.buttons >> BTN_SAVE & 1u)) { if (!sv_used) save_all(); sv_t = 0; }
        else if (!sv_used && fm1_ms - (sv_t & ~1u) >= SV_HOLD_MS) { sv_used = 1; ev_save(); }
    }
    if ((pressed & 1u << BTN_EDIT) && !play_only()) {
        uint32_t g = GRID[ed_gi];
        rg_settle();
        if (player_playing()) ed_tick = player_pos() - player_pos() % (16u * g);
        ed_tick -= ed_tick % g;
        ed_fit();                               /* (US-83) at the channel's notes */
        scr = 2;
        dirty = D_ALL;
        lk_keys_off();
        set_status(player_playing() ? "STOP TO EDIT" : "");
        return;
    }
    if ((pressed & 1u << BTN_LFO) && !play_only()) {   /* STEPS, from the playing section's start */
        uint32_t s;
        rg_settle();
        s = player_section();
        st_base = s < pl_v.nsect ? piece_sect_start(&pl_v, s) : 0u;
        st_step = 0;
        scr = 4;
        dirty = D_ALL;
        lk_keys_off();
        fm1_enc_take(ENC_ALGORITHM);
        fm1_enc_take(ENC_KNOB4);
        set_status("");
        return;
    }
    if (pressed & 1u << BTN_FX) {               /* the selected channel's effects */
        scr = 3;
        fxpage = 0;                             /* (US-89) MIX first; the footer: what to press */
        set_status("");
        dirty = D_ALL;
        lk_keys_off();
        return;
    }
    if (pressed & 1u << BTN_ARP) {              /* KEYS */
        lk.on ^= 1u;
        if (!lk.on) lk_keys_off();
        else if (gen_made && ch_kit(sel)) {     /* (US-85) a song composed here opens on its drums: the keys play
                                                 * along on its LEAD (else its first pitched part), not a kit */
            uint32_t c, to = PIECE_MAX_CH;
            for (c = 0; c < pl_v.nch; c++) if (role[c] == ROLE_LEAD) { to = c; break; }
            for (c = 0; to == PIECE_MAX_CH && c < pl_v.nch; c++) if (!ch_kit(c)) to = c;
            if (to < pl_v.nch) { sel = to; dirty |= D_STRIPS; }
        }
        dirty |= D_POS;                         /* (US-67: ENV AGAIN shown only with KEYS off) */
        keys_status(0);
    }
    if (lk.on) {
        int32_t ds = fm1_enc_take(ENC_KNOB3), dr = fm1_enc_take(ENC_KNOB4);
        uint32_t ch0 = (uint32_t)lk.t.p[P_CHORD] | (uint32_t)lk.follow << 4, sc0 = lk_scale(), r0 = (uint32_t)lk.t.p[P_ROOT];
        sel_let_go();
        if (ds) lk_key((uint32_t)lk.t.p[P_ROOT], (uint32_t)(((int32_t)lk_scale() + ds) % 17 + 17) % 17u);
        if (dr) lk_key((uint32_t)(((int32_t)lk.t.p[P_ROOT] + dr) % 12 + 12), lk_scale());
        if (pressed & 1u << BTN_ENV) fl_cycle();   /* (US-84) off, FOLLOW, TRIAD .. POWER */
        if (pressed & 1u << BTN_OCT_UP && lk.oct < 3) lk.oct++;
        if (pressed & 1u << BTN_OCT_DOWN && lk.oct > -3) lk.oct--;
        if ((pressed & OCT_BUTTONS) || ch0 != ((uint32_t)lk.t.p[P_CHORD] | (uint32_t)lk.follow << 4) ||
            sc0 != lk_scale() || r0 != (uint32_t)lk.t.p[P_ROOT])
            keys_status(pressed & OCT_BUTTONS);
    } else if (fm1_in.buttons & 1u << BTN_SEL) {   /* (US-45) SEL held: KNOB3 ENERGY, KNOB4 SWING; (US-77) MORPH:
                                                 * KNOB1 DENSITY, KNOB2 CHORDS, PRESETS GROOVE */
        int32_t de = fm1_enc_take(ENC_KNOB3), ds = fm1_enc_take(ENC_KNOB4);
        int32_t md = fm1_enc_take(ENC_KNOB1), mc = fm1_enc_take(ENC_KNOB2), mg = fm1_enc_take(ENC_PRESETS);
        if (!sel_in) {                          /* (US-78) just pressed, a piece composed here: the footer says GROOVE
                                                 * (the knob bar shows the rest); a turn's word replaces it */
            sel_in = 1;
            if (gen_made) {
                sel_prev = status;
                ui_fmt(sel_g, sizeof sel_g, "PRESETS: GROOVE %u/%u", mo_g + 1u, GEN_MORPH_GROOVES);
                set_status(sel_g);
            }
        }
        if (md || mc || mg) mo_turn(md, mc, mg);
        mac_turn(de, ds);
    } else {                                    /* the selected channel's voice */
        int32_t dm = fm1_enc_take(ENC_KNOB3), dg = fm1_enc_take(ENC_KNOB4);
        sel_let_go();
        if (ev_on && dg) { ev_turn(dg); dg = 0; }   /* (US-87) EVOLVE on: KNOB4 the personality, not the glide */
        if (dm || dg) { rg_settle(); voice_turn(dm, dg); }
    }
    if ((d = fm1_enc_take(ENC_KNOB1) + fm1_enc_take(ENC_SELECT))) {
        int32_t m = (int32_t)pl_v.nch + (pl_v.nch < PIECE_MAX_CH && !play_only() && !rc.mode ? 1 : 0);   /* (US-85) the
                                                 * `+ NEW PART` row: one more stop in the round, after the last part */
        int32_t at = (((add_on ? (int32_t)pl_v.nch : (int32_t)sel) + d) % m + m) % m;
        add_on = at == (int32_t)pl_v.nch;
        if (add_on) set_status(ADD_SAY);
        else sel = (uint32_t)at;
        if (br_big) br_show();                  /* (US-72: the browser up: now the channel picked) */
        dirty |= D_STRIPS;
    }
    if ((d = fm1_enc_take(ENC_PRESETS))) {        /* (US-98) the sound's type (category); a REC pass (its count-in
                                                 * too): REC's grid (US-94's, moved with the type) */
        if (rc.mode) { rc.quant = (uint32_t)clamp((int32_t)rc.quant + d, 0, 4); rc_label(); }
        else { cat_next(d); dirty |= D_STRIPS; }
    }
    if ((d = fm1_enc_take(ENC_KNOB2))) {
        int32_t t = (int32_t)tempo_x10 + d * 10;
        tempo_x10 = (uint32_t)(t < 300 ? 300 : t > 3000 ? 3000 : t);
        set_tempo(tempo_x10);
        dirty |= D_HEAD;
    }
    if (pressed & 1u << BTN_SEQ) { ev_seq_t = fm1_ms | 1u; ev_seq_used = 0; }   /* (US-87) SEQ: the section loop
                                                 * when let go; held EV_HOLD_MS, EVOLVE on / off */
    if (ev_seq_t) {
        if (!(fm1_in.buttons >> BTN_SEQ & 1u)) { if (!ev_seq_used) seq_toggle(); ev_seq_t = 0; }
        else if (!ev_seq_used && fm1_ms - (ev_seq_t & ~1u) >= EV_HOLD_MS) { ev_seq_used = 1; ev_toggle(); }
    }
    if (lk.on) {                                /* KEYS: the keys play, nothing else */
        lk_keys(fm1_in.notes, keys, sel);
        return;
    }
    pf_input(keys);                             /* (US-83) the black keys perform */
    if (pressed & OCT_BUTTONS) {
        if (pl_v.nsect > SECT_KEYS) {
            spage = pressed & 1u << BTN_OCT_UP ? 1u : 0u;
            set_status(spage ? "KEYS: SECTIONS 15-24" : "KEYS: SECTIONS 1-14");
        } else set_status("OCTAVE: PRESS ARP FOR KEYS");
    }
    for (k = 0; k < SECT_KEYS; k++) {           /* launch: at the next bar line; stopped, it plays from its start */
        uint32_t s = spage * SECT_KEYS + k;
        piece_sname_t n;
        if (!(keys >> (SECT_KEY0 + k) & 1u) || s >= pl_v.nsect) continue;
        player_launch(s);
        piece_sect_name(&pl_v, s, n);
        ui_fmt(snext, sizeof snext, "%s %s", player_playing() ? "NEXT" : "PLAYING", n);
        if (!player_playing()) player_play();
        set_status(snext);
        dirty |= D_SECT;
    }
    for (k = 0; k < 8u; k++) {
        if (!(keys >> WHITE_KEY[k] & 1u) || k >= pl_v.nch) continue;
        if (fm1_in.buttons & 1u << BTN_SEL) { solo ^= 1u << k; player_solo(k, (int)(solo >> k & 1u)); }
        else part_mute_toggle(k, 1);
        dirty |= D_STRIPS;
    }
}

/* US-89 (SPEC decision 114) FX: the selected channel's MIX, pages of four knobs, all heard at once: MIX (VOLUME PAN
 * BASS TREBLE), EFFECTS (SPACE ECHO WIDTH DRIVE), FILTER (CUTOFF RESONANCE), (US-101) ADSR, SONG. FX the next page (SONG: MIX again),
 * SELECT the channel (the page kept), HOME / LFO back to PLAYER; PLAY and SAVE as in PLAYER. VOLUME and PAN are the
 * piece's own (its channel record, or a separate override if streamed). SAVE also keeps effects and ADSR. */
static const uint8_t FX_PAGE[3][4] = {{0, 0, FX_BASS, FX_TREB}, {FX_REV, FX_DLY, FX_CHO, FX_DRIVE}, {FX_CUT, FX_RESO, FX_N, FX_N}};
static void mix_level(uint32_t at, int32_t d)   /* MIX's VOLUME / PAN: the channel record, gliding (no click) */
{
    uint32_t v;
    int32_t to;
    rg_settle();
    v = long_id != LONG_NONE ? long_mix[sel][at - PIECE_CH_VOL] : ch_rec(sel)[at];
    if (at == PIECE_CH_PAN) {                   /* (PAN steps L50 .. C .. R50: a step about 1.3 of 0..127) */
        int32_t p = (int32_t)v - 64, st = p > 0 ? (p * 50 + 31) / 63 : -((-p * 50 + 32) / 64);
        st = clampi(st + d, -50, 50);
        to = 64 + (st > 0 ? (st * 63 + 25) / 50 : -((-st * 64 + 25) / 50));
    } else to = clampi((int32_t)v + d, 0, 127);
    if ((uint32_t)to == v) return;
    if (long_id != LONG_NONE) {
        long_mix[sel][at - PIECE_CH_VOL] = (uint8_t)to;
        fx_dirty = 1;
        discard = 0;
        post(SC_MIX, sel, long_mix[sel][0], long_mix[sel][1]);
    } else {
        edit_mark();
        if (edit_chan(play_buf, sel, at, (uint32_t)to) == ED_OK) {
            edited = fx_dirty = 1;
            discard = 0;
            if (ev_run) {
                if (ev_olen && xf_state == XS_IDLE) ed_chan(xf_buf + sizeof xf_buf - ev_olen, sel, at, (uint32_t)to, 0);
                if (xf_state == XS_IDLE && ev_prep && ev_len > 0) ed_chan(xf_buf, sel, at, (uint32_t)to, 0);
                if (at == PIECE_CH_VOL) ev_level_hand |= (uint8_t)(1u << sel);
            }
        }
        post(SC_MIX, sel, ch_rec(sel)[PIECE_CH_VOL], ch_rec(sel)[PIECE_CH_PAN]);
    }
}
/* (US-101) the ENVELOPE page: a sound shaped by ADSR (not a kit, not FM6's own envelopes); part ch's value k now */
static int env_own(uint32_t id) { return id < sound_count && !sounds[id].e->oneshot && !sounds[id].e->ownenv; }
static uint32_t env_at(uint32_t ch, uint32_t k) { return envv[ch][k] ? envv[ch][k] - 1u : sounds[snd[ch]].pr->env[k]; }
static void fx_input(uint32_t pressed, uint32_t keys)
{
    static const uint8_t KNOB[4] = {ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4};
    int32_t d;
    uint32_t k;
    int32_t dp;
    play_save(pressed & ~(1u << BTN_SAVE));
    lk_keys(fm1_in.notes, keys, sel);           /* (US-105) the keys play the selected part on every page, KEYS on or
                                                 * off: heard while the knobs turn (FX takes no keys for anything else) */
    dp = fm1_enc_take(ENC_PRESETS);
    if (pressed & 1u << BTN_FX) { fxpage = (fxpage + 1u) % FX_PAGES; dirty = D_ALL; set_status(""); }
    if (fxpage == FX_SONG) {                    /* (US-91) the whole song, in sight: MORPH and the feel (were SEL held) */
        int32_t k1 = fm1_enc_take(ENC_KNOB1), k2 = fm1_enc_take(ENC_KNOB2);
        (void)fm1_enc_take(ENC_SELECT);
        if (k1 || k2 || dp) { mo_turn(k1, k2, dp); dirty |= D_STRIPS | D_HEAD; }
        k1 = fm1_enc_take(ENC_KNOB3); k2 = fm1_enc_take(ENC_KNOB4);
        if (k1 || k2) { mac_turn(k1, k2); dirty |= D_STRIPS; }
        return;
    }
    if ((d = fm1_enc_take(ENC_SELECT))) {       /* (US-89: the channel, on SELECT; KNOB2 before) */
        sel = (uint32_t)(((int32_t)sel + d) % (int32_t)pl_v.nch + (int32_t)pl_v.nch) % pl_v.nch;
        dirty = D_ALL;
        set_status("");
    }
    if (fxpage == FX_ENV) {                     /* (US-101) ATTACK DECAY SUSTAIN RELEASE, from the sound's own */
        for (k = 0; k < 4u; k++) {
            if (!(d = fm1_enc_take(KNOB[k]))) continue;
            if (!env_own(snd[sel])) { set_status(sounds[snd[sel]].e->oneshot ? "A KIT: EACH DRUM SHAPES ITSELF" : "THIS SOUND SHAPES ITSELF"); continue; }
            uint32_t old = env_at(sel, k), val = (uint32_t)clampi((int32_t)old + d, 0, 127);
            if (old == val) continue;
            envv[sel][k] = (uint8_t)(val + 1u);
            fx_dirty = 1; discard = 0;
            while (synth_env_post(sel, envv[sel])) platform_poll();
            dirty |= D_STRIPS;
        }
        return;
    }
    for (k = 0; k < 4u; k++) {
        uint32_t f = FX_PAGE[fxpage][k];
        if (!(d = fm1_enc_take(KNOB[k])) || f == FX_N) continue;
        if (!fxpage && k < 2u) { mix_level(k ? PIECE_CH_PAN : PIECE_CH_VOL, d); dirty |= D_STRIPS; continue; }
        uint8_t old = fxv[sel][f];
        if (f == FX_BASS || f == FX_TREB) fxv[sel][f] = (uint8_t)fx_clamp(f, (uint32_t)(uint8_t)(int8_t)clampi((int8_t)fxv[sel][f] + d, -FX_EQ_DB, FX_EQ_DB));
        else fxv[sel][f] = (uint8_t)fx_clamp(f, (uint32_t)clampi((int32_t)fxv[sel][f] + d, 0, 255));
        if (old == fxv[sel][f]) continue;
        fx_dirty = 1; discard = 0;
        while (synth_fx_post(sel, fxv[sel])) platform_poll();
        dirty |= D_STRIPS;
    }
}

/* the notes of the selected channel starting in the cursor's step: up to 16 */
static uint32_t cell_notes(piece_note_t *out)
{
    piece_cur_t c;
    piece_note_t n;
    uint32_t k = 0, g = GRID[ed_gi];
    piece_cursor(&pl_v.ch[sel], &c);
    while (piece_next(&c, &n) && n.tick < ed_tick + g)
        if (n.tick >= ed_tick && k < 16u) out[k++] = n;
    return k;
}

static uint32_t ed_low(void) { return (uint32_t)(53 + 12 * ed_octs); }   /* F3 key's pitch */

/* (US-83) EDIT opens where the notes are: the octave (OCT -3..+3) whose 27 rows hold the most of the channel's notes
 * in the cursor's bar, else of the whole channel (a kit: its kick, snare, hats); a tie keeps the octave shown, else
 * the one nearest 0; no notes: as it was */
static void ed_fit(void)
{
    uint32_t all[7] = {0}, bar[7] = {0}, b0 = ed_tick - ed_tick % (4u * PIECE_PPQ), nb = 0, o, m = 0, best = 7;
    const uint32_t *u;
    piece_cur_t c;
    piece_note_t n;
    if (sel >= pl_v.nch) return;
    piece_cursor(&pl_v.ch[sel], &c);
    while (piece_next(&c, &n)) {
        uint32_t in = n.tick >= b0 && n.tick < b0 + 4u * PIECE_PPQ;
        nb += in;
        for (o = 0; o < 7u; o++)
            if (n.pitch + 36u >= 53u + 12u * o && n.pitch + 36u < 53u + 12u * o + ROLL_KEYS) { all[o]++; bar[o] += in; }
    }
    u = nb ? bar : all;
    for (o = 0; o < 7u; o++) if (u[o] > m) m = u[o];
    if (!m || u[ed_octs + 3] == m) return;
    for (o = 0; o < 7u; o++)
        if (u[o] == m && (best == 7u || (o > 3u ? o - 3u : 3u - o) < (best > 3u ? best - 3u : 3u - best))) best = o;
    ed_octs = (int32_t)best - 3;
}

static void previews_end(void)                  /* EDIT, STEPS: a preview ends with its key */
{
    uint32_t k;
    for (k = 0; preview >> k; k++)
        if ((preview >> k & 1u) && !(fm1_in.notes >> k & 1u)) { post(SC_NOTE_OFF, sel, ed_low() + k, 0); preview &= ~(1u << k); }
}

static void edited_now(int r)
{
    if (r == ED_OK) { edited = 1; discard = 0; player_refresh(); dirty |= D_ROLL | D_HEAD; set_status(""); }
    else set_status(r == ED_FULL ? "PIECE FULL" : "CANNOT EDIT THERE");
}

/* EDIT's part tools (US-31, SLOOP's EDIT + knobs): held EDIT turns KNOB1 SHIFT, KNOB2 X2 / 1/2, KNOB3 TRANSPOSE.
 * EDIT, SLOOP's own button, does nothing else on this screen; a press here arms it (the press that opened EDIT,
 * still held, does not). One hold = one undo (edit.c). (The font has no × or ½: X2, 1/2.) */
static uint32_t tl_on;
static int32_t tl_shift, tl_trans;              /* the hold's turns so far, for the footer */
static char tl_msg[24];
static void tools_input(uint32_t pressed, uint32_t playing)
{
    static const char *const WHY[13] = {"", "CANNOT EDIT THERE", "PIECE FULL", "", "", "", "", "",
                                        "DRUMS DO NOT TRANSPOSE", "EMPTY CHANNEL", "", "", "PART TOO BIG TO UNDO"};
    int32_t d[3];
    uint32_t k;
    if (pressed & 1u << BTN_EDIT) { tl_on = 1; tl_shift = tl_trans = 0; set_status("SHIFT  X2 1/2  TRANSPOSE"); }
    if (tl_on && !(fm1_in.buttons >> BTN_EDIT & 1u)) { tl_on = 0; edit_tools_end(); }
    if (!tl_on) return;
    d[0] = fm1_enc_take(ENC_KNOB1); d[1] = fm1_enc_take(ENC_KNOB2); d[2] = fm1_enc_take(ENC_KNOB3);
    if (!(d[0] | d[1] | d[2])) return;
    if (playing) { set_status("STOP TO EDIT"); return; }
    for (k = 0; k < 3u; k++) {
        int32_t c;
        int r = ED_OK;
        if (!d[k]) continue;
        if (k == 1u) for (c = d[1] < 0 ? -d[1] : d[1]; c-- > 0 && r == ED_OK;) r = edit_tool(play_buf, sel, ET_LEN, d[1], 0);
        else r = edit_tool(play_buf, sel, k ? ET_TRANS : ET_SHIFT, d[k], GRID[ed_gi]);
        if (r == ED_OK) {
            edited = 1; discard = 0; player_refresh(); dirty |= D_ROLL | D_HEAD;
            if (k == 1u) ui_fmt(tl_msg, sizeof tl_msg, d[1] > 0 ? "X2" : "1/2");
            else {
                int32_t v = k ? (tl_trans += d[2]) : (tl_shift += d[0]);
                ui_fmt(tl_msg, sizeof tl_msg, "%s %s%u", k ? "TRANSPOSE" : "SHIFT", v > 0 ? "+" : v < 0 ? "-" : "", (uint32_t)(v < 0 ? -v : v));
            }
            set_status(tl_msg);
        } else if (r == ED_RANGE) set_status(d[2] > 0 ? "A NOTE WOULD PASS G9" : "A NOTE WOULD PASS C-1");
        else if (r == ED_LONG) set_status(pl_v.ch[sel].steps ? "64 STEPS AT MOST" : "THE PART FILLS THE PIECE");
        else if (r == ED_SHORT) set_status("SHORTEST ALREADY");
        else set_status(WHY[r < 13 ? r : 1]);
    }
}

static void edit_octave(uint32_t pressed)
{
    static char label[16];
    int32_t step = (pressed & 1u << BTN_OCT_UP ? 1 : 0) - (pressed & 1u << BTN_OCT_DOWN ? 1 : 0);
    ed_octs = clampi(ed_octs + step, -3, 3);
    ui_fmt(label, sizeof label, "OCTAVE %s%u", ed_octs < 0 ? "-" : ed_octs > 0 ? "+" : "",
           (uint32_t)(ed_octs < 0 ? -ed_octs : ed_octs));
    set_status(label);
    dirty |= D_ROLL;
}

static void edit_input(uint32_t pressed, uint32_t keys)
{
    piece_note_t cn[16];
    uint32_t k, n, g = GRID[ed_gi], playing = (uint32_t)player_playing();
    int32_t d;
    if (pressed & 1u << BTN_PLAY) {
        if (playing) { player_stop(); set_status("STOPPED"); }
        else { player_play_from(ed_tick - ed_tick % (4u * PIECE_PPQ)); set_status(player_gone() ? GONE_SAY : "PLAYING FROM THIS BAR"); }
    }
    if (pressed & 1u << BTN_SAVE) save_all();   /* (US-104) at once, playing or not: a power cut or HOME next loses nothing */
    tools_input(pressed, playing);              /* (held: the knobs taken before their EDIT jobs below) */
    if ((d = fm1_enc_take(ENC_SELECT))) {       /* the cursor, a step a click, inside the piece */
        int32_t t = (int32_t)ed_tick + d * (int32_t)g, last = (int32_t)((pl_v.len_ticks - 1u) / g * g);
        ed_tick = (uint32_t)(t < 0 ? 0 : t > last ? last : t);
        dirty |= D_ROLL | D_HEAD;
    }
    if ((d = fm1_enc_take(ENC_KNOB1))) {         /* the grid; the cursor snaps to it */
        int32_t i = (int32_t)ed_gi + d;
        ed_gi = (uint32_t)(i < 0 ? 0 : i > 3 ? 3 : i);
        ed_tick -= ed_tick % GRID[ed_gi];
        dirty |= D_ROLL | D_HEAD;
    }
    if (pressed & OCT_BUTTONS) edit_octave(pressed);
    if ((d = fm1_enc_take(ENC_PRESETS))) sound_next(d);
    previews_end();
    {
        int32_t dl = fm1_enc_take(ENC_KNOB2), dv = fm1_enc_take(ENC_KNOB3);
        if ((dl || dv || keys) && playing) { set_status("STOP TO EDIT"); return; }
        n = cell_notes(cn);
        if (dl || dv) {                         /* length / velocity: of the notes in the step, also of new ones */
            int32_t len = (int32_t)(n ? cn[0].dur : ed_len) + dl * (int32_t)g, vel = (int32_t)(n ? cn[0].vel : ed_vel) + dv * 4;
            uint32_t i;
            int r = ED_OK;
            ed_len = (uint32_t)(len < 1 ? 1 : len > 65535 ? 65535 : len);
            ed_vel = (uint32_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
            edit_mark();                        /* one turn: one undo */
            for (i = 0; i < n && r == ED_OK; i++)
                r = edit_set(play_buf, sel, cn[i].tick, cn[i].pitch, ed_len, ed_vel | (cn[i].slide ? PIECE_SLIDE : 0u));
            if (n) edited_now(r);
            dirty |= D_FOOT;
        }
        for (k = 0; k < ROLL_KEYS; k++) {       /* a key: its note in the step goes, else a new one starts here */
            uint32_t p = ed_low() + k, i;
            int r;
            if (!(keys >> k & 1u)) continue;
            for (i = 0; i < n && cn[i].pitch != p; i++) {}
            edit_mark();
            if (i < n) r = edit_delete(play_buf, sel, cn[i].tick, p);
            else {
                r = edit_insert(play_buf, sel, ed_tick, p, ed_len, ed_vel);
                if (r == ED_OK) { post(SC_NOTE_ON, sel, p, ed_vel); preview |= 1u << k; }
            }
            edited_now(r);
            n = cell_notes(cn);
        }
    }
    if (pressed & 1u << BTN_FX) {               /* undo */
        uint32_t ch, t;
        if (playing) set_status("STOP TO EDIT");
        else if (edit_undo(play_buf, &ch, &t) == ED_OK) {
            sel = ch;
            voice_post(ch);                     /* (a voice change undone too) */
            if (t < pl_v.len_ticks) ed_tick = t - t % g;   /* (a tools hold: the cursor stays) */
            edited = 1;
            player_refresh();
            dirty |= D_ROLL | D_HEAD;
            set_status("UNDONE");
        } else set_status("NOTHING TO UNDO");
    }
}

/* STEPS: a change went through edit.c (r), the player told */
static void steps_now(int r)
{
    static const char *const WHY[6] = {"", "PAST THE END", "PIECE FULL", "", "EMPTY STEP", "4 NOTES A STEP"};
    if (r == ED_OK) { edited = 1; discard = 0; dirty |= D_ROLL | D_HEAD | D_FOOT; set_status(""); }
    else set_status(WHY[r]);
}

/* STEPS: every change also while playing (player_hold / player_edited around it); one gesture, one undo */
static void steps_input(uint32_t pressed, uint32_t keys)
{
    piece_note_t cn[ST_CHORD];
    const uint8_t *rec;
    uint32_t k, n, t0;
    int32_t d, dl, dv;
    int r;
    play_save(pressed);
    if (pressed & 1u << BTN_SEQ) seq_toggle();
    if ((d = fm1_enc_take(ENC_SELECT))) {
        st_step = (uint32_t)clampi((int32_t)st_step + d, 0, (int32_t)PIECE_MAX_STEPS - 1);
        dirty |= D_ROLL | D_HEAD | D_FOOT;
    }
    if ((d = fm1_enc_take(ENC_KNOB1))) {
        sel = (uint32_t)(((int32_t)sel + d) % (int32_t)pl_v.nch + (int32_t)pl_v.nch) % pl_v.nch;
        dirty |= D_ROLL | D_HEAD | D_FOOT;
    }
    if ((d = fm1_enc_take(ENC_PRESETS))) sound_next(d);
    if (pressed & OCT_BUTTONS) edit_octave(pressed);
    previews_end();
    t0 = st_base + st_step * ST_TICKS;
    n = steps_cell(play_buf, sel, t0, cn);
    dl = fm1_enc_take(ENC_KNOB2);
    dv = fm1_enc_take(ENC_KNOB3);
    if (dl || dv) {                             /* length / velocity: of the step's notes, also of new ones */
        st_len = (uint32_t)clampi((int32_t)(n ? (cn[0].dur + ST_TICKS - 1u) / ST_TICKS : st_len) + dl, 1, (int32_t)PIECE_MAX_STEPS);
        st_vel = (uint32_t)clampi((int32_t)(n ? cn[0].vel : st_vel) + dv * 4, 1, 127);
        if (n) { edit_mark(); player_hold(); r = steps_set(play_buf, sel, t0, st_len, st_vel); player_edited(); steps_now(r); }
        dirty |= D_FOOT;
    }
    rec = play_buf + PIECE_HDR + sel * PIECE_CHREC;
    dl = fm1_enc_take(ENC_KNOB4);
    dv = fm1_enc_take(ENC_ALGORITHM);
    if (dl || dv) {                             /* the channel's loop length (0: none), its swing */
        edit_mark();
        player_hold();
        r = dl ? edit_chan(play_buf, sel, PIECE_CH_STEPS, (uint32_t)clampi(rec[PIECE_CH_STEPS] + dl, 0, (int32_t)PIECE_MAX_STEPS)) : ED_OK;
        if (dv && r == ED_OK) r = edit_chan(play_buf, sel, PIECE_CH_SWING, (uint32_t)clampi(rec[PIECE_CH_SWING] + dv, 0, (int32_t)PIECE_MAX_SWING));
        player_edited();
        steps_now(r);
    }
    for (k = 0; k < ROLL_KEYS; k++) {           /* a key: its note in the step goes, else it starts there */
        uint32_t p = ed_low() + k, was = n;
        if (!(keys >> k & 1u)) continue;
        edit_mark();
        player_hold();
        r = steps_key(play_buf, sel, t0, p, st_len, st_vel);
        player_edited();
        n = steps_cell(play_buf, sel, t0, cn);
        if (n > was) { post(SC_NOTE_ON, sel, p, st_vel); preview |= 1u << k; }
        steps_now(r);
    }
    if (pressed & 1u << BTN_ENV) {              /* SLIDE on the step */
        edit_mark();
        player_hold();
        r = steps_slide(play_buf, sel, t0);
        player_edited();
        steps_now(r);
    }
    if (pressed & 1u << BTN_FX) {               /* undo */
        uint32_t ch, t;
        player_hold();
        r = edit_undo(play_buf, &ch, &t);
        player_edited();
        if (r == ED_OK) { sel = ch; voice_post(ch); edited = 1; dirty |= D_ROLL | D_HEAD | D_FOOT; set_status("UNDONE"); }
        else set_status("NOTHING TO UNDO");
    }
}

/* NEW SONG (US-38, scr 5): KNOB1 the channels (1..8), KNOB4 picks one (US-70; SELECT before), PRESETS its role,
 * KNOB2 the tempo, KNOB3 the length in bars; PLAY makes the empty piece (saved to the library at once, as NEW n) and
 * opens it in the PLAYER; HOME cancels.
 * US-66: a STYLE (EMPTY, then gen.c's 12; US-70: SELECT, KNOB4 before) and ALGORITHM the key and mood: PLAY then
 * composes the piece (gen.c, text2midi's composer) and opens it in the PLAYER, playing in a loop (US-70), not saved
 * (an edit: SAVE keeps it, as "STYLE n"); GLO, SURPRISE, picks the style, key, mood and tempo too. Over a piece not
 * saved: PLAY / GLO again to replace it. US-67: in the PLAYER, ENV (AGAIN) composes another from the same knobs.
 * US-70 (decision 97): every PLAY / GLO / ENV a seed never used before (gs_take), and the brief's own variety drawn
 * from it (gen_vary: each part's articulation, the progression) */
static const uint8_t NS_ROLES[PIECE_MAX_CH] = {ROLE_DRUMS, ROLE_BASS, ROLE_CHORDS, ROLE_LEAD, ROLE_PAD, ROLE_ARP,
                                               ROLE_COUNTER, ROLE_PERC};
static ns_t ns;
/* (US-98, decision 125) NEW SONG, the picked part: PRESETS its sound's type, STYLE'S first (255: the style's palette
 * picks, as before), then KEYS .. FX, DRUMS; ALGORITHM the sound in that type. A type picked sets the part's role (a
 * kit: DRUMS, a drone: DRONE, ...): the song is composed for it and keeps the sound; back on STYLE'S, the plan's role */
static const uint8_t CAT_ROLE[CAT_N] = {ROLE_CHORDS, ROLE_PAD, ROLE_BASS, ROLE_LEAD, ROLE_ARP, ROLE_PAD, ROLE_LEAD,
                                        ROLE_DRONE, ROLE_FX, ROLE_DRUMS};
static uint32_t ns_type(uint32_t pick, uint32_t base, int32_t d)   /* PRESETS: d types on, round (STYLE'S, KEYS .. DRUMS) */
{
    int32_t t = pick < sound_count ? (int32_t)sound_cat[pick] + 1 : 0, n = (int32_t)CAT_N + 1, step, k;
    uint32_t s, def = sound_default(base);
    for (; d; d -= step) {
        step = d > 0 ? 1 : -1;
        for (k = 0; k < n; k++) { t = (t + step + n) % n; if (!t || cat_size((uint32_t)t - 1u)) break; }   /* (an empty one passed) */
    }
    if (!t) return 255u;
    s = def < sound_count && sound_cat[def] == (uint32_t)t - 1u ? def : cat_first((uint32_t)t - 1u);   /* (the role's own, else the first) */
    return s;
}
static uint32_t ns_hand;                        /* (US-98) parts of the song composed last whose sound was picked */
static void ns_picks(uint8_t *b)                /* the picked sounds into piece b (its CRC again) */
{
    uint32_t i, nch = b[5];
    for (i = 0; i < nch && i < PIECE_MAX_CH && i < ns.n; i++)
        if (ns.pick[i] < sound_count) b[PIECE_HDR + i * PIECE_CHREC + 1u] = ns.pick[i];
    feel_seal(b);
}
static char ns_name[PIECE_NAME + 1];
static char ns_msg[40];
static uint32_t ns_ask, gen_rs = 0x2F6B3A91u;
static void ns_style_name(void) { ns.style_name = ns.style ? gen_style_name(ns.style - 1u) : "EMPTY"; }
static uint32_t ns_min_bars(void) { return ns.style ? gen_style_sections(ns.style - 1u) : 1u; }   /* (a section a bar) */

/* (US-70, decision 97) the composer's seeds, never the same twice, across presses and power cycles: n counts the
 * pieces composed (from 1, the number in a new piece's name); seed = fmix32(n + salt), a bijection, so no two counts
 * share a seed; salt is drawn once from the clock (the first piece ever). The count is reserved in flash 16 at a
 * time (blob 7: one write in 16 pieces); after a power cycle it resumes past the reserve, so none is used twice.
 * The same blob keeps the style last composed (NEW SONG opens on it; never on EMPTY; the first time ever POP);
 * (US-76) its bit 8: SONG was chosen (SEQ), else LOOP */
#define GS_MAGIC 0x32534447u                    /* "GDS2" */
#define GS_RESERVE 16u
static struct { uint32_t magic, next, salt, last; } gs;   /* next: the first count not reserved; last: style + 1 (| 256: SONG) */
static uint32_t gs_n;                           /* the next count; 0: not read from flash yet */
static uint32_t gs_mix(uint32_t h)              /* murmur3's finaliser: a bijection of 32 bits */
{
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h;
}
static void gs_load(void)
{
    if (gs_n) return;
    if (blob_load(7, &gs, sizeof gs) || gs.magic != GS_MAGIC || !gs.next) {
        gs.magic = GS_MAGIC;
        gs.next = 1u;
        gs.salt = gs_mix(fm1_ms * 2654435761u ^ gen_rs);
        gs.last = 0;
    }
    if ((gs.last & 255u) > gen_nstyles() || gs.last > 767u) gs.last = 0;   /* (US-87: bits 8-9 LOOP / SONG / EVOLVE) */
    gs_n = gs.next;
}
static uint32_t gs_take(uint32_t *n, uint32_t style)   /* (style: gen's + 1, kept as the last used; | 256: SONG) */
{
    gs_load();
    if (gs_n >= gs.next || gs.last != style) {
        if (gs_n >= gs.next) gs.next = gs_n + GS_RESERVE;
        gs.last = style;
        blob_save(7, &gs, sizeof gs);
    }
    *n = gs_n++;
    return gs_mix(*n + gs.salt);
}
static gen_idea_t idea;                         /* (US-82) the idea set on NEW SONG (n 0: none; never kept in flash) */
static void ns_hint(void)
{
    set_status(!ns.style ? "PLAY MAKES IT  HOME CANCELS" : idea.n ? "GLO SURPRISE \xC2\xB7 WITH YOUR IDEA" : "PLAY \xC2\xB7 REC IDEA \xC2\xB7 GLO SURPRISE");
}
static void newsong_open(void)
{
    uint32_t i;
    if (!ns.style) {                            /* (US-66: a style's set-up is kept, to compose again from it;
                                                 * US-70: never EMPTY at first: the style last composed, else POP) */
        gs_load();
        ns.style = gs.last & 255u ? gs.last & 255u : 1u;
        ns.song = gs.last ? gs.last >> 8 & 3u : 2u;   /* (US-76: LOOP or SONG, as last composed; US-87: 2 EVOLVE;
                                                 * decision 117: nothing composed yet: EVOLVE, the flagship) */
        if (ns.song > 2u) ns.song = 0;
        ns.n = 4u; ns.sel = 0; ns.bars = 8u;    /* (8 bars a loop: US-70 sets the length) */
        ns.tempo_x10 = gen_style_tempo(ns.style - 1u) * 10u;
        ns.km = (ns.km & ~1u) | gen_style_mood(ns.style - 1u);
        if (ns.bars < ns_min_bars()) ns.bars = ns_min_bars();
        for (i = 0; i < PIECE_MAX_CH; i++) { ns.role[i] = ns.base[i] = NS_ROLES[i]; ns.pick[i] = 255u; }
    }
    ns_style_name();
    ns_ask = 0;
    scr = 5u;
    dirty = D_ALL;
    ns_hint();
}
static int ns_taken(const char *nm)            /* a library piece of this name? */
{
    uint32_t i, k;
    for (i = 0; i < lib_count(); i++) {
        const lib_entry_t *e = lib_entry(i);
        for (k = 0; e && e->name[k] == nm[k] && nm[k]; k++) {}
        if (e && e->name[k] == nm[k]) return 1;
    }
    return 0;
}
static uint32_t ns_rand(void)
{
    gen_rs ^= fm1_ms * 2654435761u;
    gen_rs ^= gen_rs << 13; gen_rs ^= gen_rs >> 17; gen_rs ^= gen_rs << 5;
    return gen_rs;
}
/* compose the piece the knobs describe (how: NS_PLAY; NS_GLO, surprise: their style, key, mood and tempo picked first;
 * NS_AGAIN, US-67: the PLAYER's ENV, which asked about an unsaved piece itself) and play it */
enum { NS_PLAY, NS_GLO, NS_AGAIN };
static void ns_generate(uint32_t how)
{
    gen_opts_t o;
    uint32_t seed, bars = 0, i, surprise = how == NS_GLO, count, want;
    int n;
    if (xf_state != XS_IDLE) { set_status("BUSY: A PIECE IS ARRIVING"); return; }   /* (gen.c works in xf_buf) */
    if (how != NS_AGAIN && (edited || fx_dirty || lv_unsaved) && !discard && !ns_ask) {
        ns_ask = 1;
        set_status(surprise ? "UNSAVED: GLO AGAIN TO REPLACE" : "UNSAVED: PLAY AGAIN TO REPLACE");
        return;
    }
    ns_ask = 0;
    if (surprise) {
        uint32_t st = ns_rand() % gen_nstyles(), t = gen_style_tempo(st);
        ns.style = st + 1u;
        ns.km = ns_rand() % 12u * 2u + (ns_rand() % 4u ? gen_style_mood(st) : 1u - gen_style_mood(st));
        ns.tempo_x10 = (uint32_t)clampi((int32_t)t + (int32_t)(ns_rand() % 21u) - 10, 40, 240) * 10u;
        ns_style_name();
        if (ns.bars < ns_min_bars()) ns.bars = ns_min_bars();
    }
    __builtin_memset(&o, 0, sizeof o);
    o.style = (uint8_t)(ns.style - 1u);
    o.mood = (uint8_t)(ns.km & 1u);
    o.key = (uint8_t)(ns.km / 2u);
    o.tempo = (uint16_t)(ns.tempo_x10 / 10u);
    o.bars = (uint16_t)ns.bars;
    o.parts = (uint8_t)ns.n;
    for (i = 0; i < ns.n; i++) o.role[i] = ns.role[i];
    o.work = xf_buf;
    o.work_len = sizeof xf_buf;
    o.idea = idea.n ? &idea : 0;                /* (US-82) your idea: the lead states it (morph, takes, AGAIN keep it) */
    if (mac_e || mac_s) { mac_e = 0; mac_s = 0; player_macros(0, 0); }
    player_stop();
    while (player_playing()) platform_poll();
    if (set_take != SET_NONE || set_on) { set_take = SET_NONE; set_on = 0; pl_loop = 1; }
    long_nx_len = 0;
    if (pl_nx) player_next(0, 0, 0, 0);
    long_id = long_ids[long_at] = LONG_NONE;
    seed = gs_take(&count, ns.style | ns.song << 8);                    /* (stopped: the flash write, one in 16, sounds nothing out) */
    gen_vary(&o, seed);
    ui_fmt(ns_name, sizeof ns_name, "%s %u", gen_style_name(o.style), count);
    o.name = ns_name;
#ifdef DINGHY_HOST
    printf("%6u ms  GEN %u %u\n", fm1_ms, count, seed);   /* (tests: which seed made it) */
#endif
    n = gen_song_bars(&o, seed, play_buf, sizeof play_buf, &bars);
    if (n > 0) feel_apply(play_buf, o.style, seed);   /* (US-74, decision 101: gen.c's piece, then the style's sounds, the feel) */
    if (n > 0) ns_picks(play_buf);              /* (US-98) the sounds picked on NEW SONG, over the style's */
    if (n > 0 && ns.song == 1u) {                     /* (US-76) the arc; (US-83) the last chorus a semitone up */
        song_arc(play_buf, play_buf, seed, sizeof play_buf);
        song_lift(play_buf, play_buf, o.style);
        n = (int)pc_u32(play_buf + 40);
    }
    if (n < 0 || piece_check(play_buf, (uint32_t)n) || player_load(play_buf)) {
        edit_blank(play_buf, ns.n, ns.role, ns.tempo_x10, ns.bars * PIECE_PPQ * 4u, "NEW");   /* (play_buf was its
                                                 * scratch: an empty piece in the player; the library is untouched) */
        player_load(play_buf);
        piece_opened(0xFFFFFFFFu);
        lv_unsaved = 0;
        set_status(n == GEN_EEMPTY ? "NOTHING TO PLAY: ADD A PART" : "COULD NOT COMPOSE IT");
        return;
    }
    piece_opened(0xFFFFFFFFu);
    for (i = 0; i < pl_v.nch; i++) {            /* (US-89) AUTO-MIX: the effects by role and style (the levels: feel.c) */
#ifndef FEEL_NO_MIX                             /* (a build without AUTO-MIX, to hear the difference: feel.c's too) */
        mix_fx(role[i], o.style, fxv[i]);
#endif
        while (synth_fx_post(i, fxv[i])) platform_poll();
        __builtin_memset(envv[i], 0, 4);        /* (US-101) a new song: the sounds' own envelopes */
        while (synth_env_post(i, envv[i])) platform_poll();
    }
    edited = 1;                                 /* (not in the library: an edit, kept by SAVE, asked about by HOME) */
    gen_made = 1;                               /* (US-67: ENV composes another) */
    for (ns_hand = 0, i = 0; i < ns.n; i++) if (ns.pick[i] < sound_count) ns_hand |= 1u << i;   /* (US-98: EVOLVE leaves them) */
    gen_o = o;                                  /* (US-71: GLO's new takes compose from these) */
    gen_o.name = 0;
    gen_o.work = 0;
    gen_seed = seed;
    gen_bars = bars;
    rg_take = 0;
    mo_reset();                                 /* (US-77: as composed) */
    discard = 0;
    lv_unsaved = 0;
    scr = 1;
    gen_form = ns.song == 1u;
    pl_loop = ns.song != 1u;                    /* (US-70) it plays in a loop until stopped; (US-76) a SONG once, then STOP */
    pl_ring = ns.song == 1u;
    player_play();
    ev_on = ns.song == 2u;                      /* (US-87) EVOLVE: from PLAY on, it grows */
    bars = (pl_v.len_ticks + 4u * PIECE_PPQ - 1u) / (4u * PIECE_PPQ);   /* (the piece's: a score cut to fit is shorter) */
    want = ns.bars < ns_min_bars() ? ns_min_bars() : ns.bars;
    if (bars < want) ui_fmt(ns_msg, sizeof ns_msg, "CUT TO %u BARS: 32 KB IS FULL", bars);
    else ui_fmt(ns_msg, sizeof ns_msg, "%s %s %s %u BPM %u BARS", gen_style_name(o.style), NS_KEY[o.key], o.mood ? "MIN" : "MAJ",
                (uint32_t)o.tempo, bars);
    set_status(ns_msg);
    dirty = D_ALL;
}
/* US-89 (SPEC decision 114) AUTO-MIX, effects: a composed part's SPACE (reverb), ECHO, WIDTH (chorus), BASS, TREBLE
 * by role (feel.c mix_levels: its volume, pan), then the style: AMBIENT / CINEMA more SPACE, TECHNO / DNB / TRAP
 * drier. FILTER open, RESO and DRIVE 0 as fx_defaults */
static const int8_t MIX_FX[ROLE_COUNT][5] = {   /* SPACE ECHO WIDTH BASS TREBLE */
    [ROLE_LEAD] = {28, 20, 0, 0, 0}, [ROLE_COUNTER] = {30, 12, 10, 0, 0}, [ROLE_CHORDS] = {40, 0, 24, 0, 0},
    [ROLE_PAD] = {66, 0, 40, -3, 0}, [ROLE_BASS] = {8, 0, 0, 0, -3}, [ROLE_DRUMS] = {0, 0, 0, 0, 0},
    [ROLE_PERC] = {16, 0, 0, 0, 0}, [ROLE_ARP] = {28, 40, 0, 0, 0}, [ROLE_DRONE] = {60, 0, 30, -3, 0},
    [ROLE_FX] = {56, 30, 0, 0, 0}, [ROLE_OTHER] = {20, 0, 0, 0, 0},
};
static void mix_fx(uint32_t r, uint32_t style, uint8_t *v)
{
    const int8_t *m = MIX_FX[r < ROLE_COUNT ? r : ROLE_OTHER];
    int32_t sp = m[0], ec = m[1];
    fx_defaults(r, v);
    if (style == 11u || style == 12u) { if (r != ROLE_DRUMS && r != ROLE_BASS) sp += 20, ec += ec ? 8 : 0; else sp += 8; }   /* CINEMA, AMBIENT */
    else if (style == 3u || style == 13u || style == 4u) sp = sp / 2, ec = ec / 2;   /* TECHNO, DNB, TRAP: drier */
    v[FX_REV] = (uint8_t)sp, v[FX_DLY] = (uint8_t)ec, v[FX_CHO] = (uint8_t)m[2];
    v[FX_BASS] = (uint8_t)m[3], v[FX_TREB] = (uint8_t)m[4];
}

/* (US-67, decision 94) PLAYER, a piece composed here: ENV composes another from the same knobs and a new seed, and
 * opens it playing, as PLAY on NEW SONG. Not saved (an edit), the first press asks and does nothing else; ENV again
 * composes, any other button keeps the piece (the main loop). Refused
 * as ns_generate refuses: a piece arriving (BUSY), nothing to play */
static void again(void)
{
    if (xf_state != XS_IDLE) { ag_ask = 0; set_status("BUSY: A PIECE IS ARRIVING"); return; }
    if (rc.mode) { rc_end(play_buf, ED_OK); ag_ask = 0; return; }   /* (a pass: this press ends it, as REC would) */
    if ((edited || fx_dirty || lv_unsaved) && !ag_ask) { ag_ask = 1; set_status("UNSAVED: ENV AGAIN = NEW"); return; }
    ag_ask = 0;
    ns_generate(NS_AGAIN);
    while (gen_made && pl_want_run && !player_playing()) platform_poll();   /* (started before the main loop looks:
                                                 * else it would see the old one's stop, not a new one playing) */
}

/* US-71 (decision 98) PLAYER, a piece composed here: GLO, a new take of the selected part. gen_part composes that
 * part alone (its draws salted by the take) in xf_buf; the piece is then put together there from play_buf's bytes
 * with only that channel's events replaced (every other part note for note as it plays, edits and set-up included),
 * and applied at the current playhead, as an edit is heard. The synth keeps sounding and follows the new notes from
 * there. A take with no notes, or the very notes playing, gives way to the next (8 at most). */
static void rg_done(void)                       /* the new take is the piece now */
{
    edit_forget();                              /* (the undo log was the old part's) */
    edited = 1;                                 /* (unsaved: SAVE keeps it, HOME asks) */
    discard = 0;
    ag_ask = 0;
    rg_big = (fm1_ms + 1500u) | 1u;
    if (ev_run) ev_rebase();                    /* (US-87: the take is part of the seed now) */
    if (player_playing()) ui_fmt(rg_say, sizeof rg_say, "%s PLAYING", rg_msg);
    else ui_fmt(rg_say, sizeof rg_say, "%s", rg_msg);
    set_status(rg_say);
    dirty |= D_POS | D_STRIPS;
}
static void rg_now(void)                        /* (main loop) xf_buf's piece into play_buf, heard as an edit is */
{
    uint32_t k, n = pc_u32(xf_buf + 40);
    player_hold();
    for (k = 0; k < n; k++) play_buf[k] = xf_buf[k];
    player_edited();
    rg_wait = 0;
#ifdef DINGHY_HOST
    printf("%6u ms  REGEN NOW\n", fm1_ms);
#endif
    rg_done();
}
static void rg_cancel(void)                     /* (the player stopped) a take waiting is dropped: another piece came */
{
    if (rg_wait) { rg_wait = 0; player_next(0, 0, 0, 0); lv_swaps = player_swaps(); }
    rg_big = 0;
}
static void rg_settle(void)                     /* an edit comes: a take waiting is heard now (mid-bar), not lost */
{
    if (!rg_wait) return;
    player_next(0, 0, 0, 0);
    lv_take();                                  /* (switched meanwhile: taken) */
    if (rg_wait) rg_now();
}

/* Keep the pitches of a recorded or imported part. Bend the timing within each beat and move the accents.
 * A monotonic warp preserves chord onsets and event order. Explicit step grids and long rest deltas stay put. */
static uint32_t rg_variation(uint8_t *out, const piece_ch_t *part, uint32_t len, uint32_t take, int kit)
{
    uint32_t i, tick = 0, prev = 0, warp = !part->steps;
    uint32_t pivot = take & 1u ? 60u : 36u;
    for (i = 0; i < part->nev; i++)
        if (pc_u16(part->ev + i * PIECE_EV) > 65511u) warp = 0;
    for (i = 0; i < part->nev; i++, out += PIECE_EV) {
        const uint8_t *e = part->ev + i * PIECE_EV;
        uint32_t at, phase, dur = pc_u16(e + 2), vel = e[5] & 127u;
        tick += pc_u16(e);
        at = tick;
        phase = tick % PIECE_PPQ;
        if (warp) {
            uint32_t bend = phase < 48u ? phase * pivot / 48u : pivot + (phase - 48u) * (96u - pivot) / 48u;
            at = tick - phase + bend;
            if (at >= len) at = len - 1u;
        }
        ed_w16(out, at - prev);
        prev = at;
        out[4] = e[4];
        if (e[4] != PIECE_REST) {
            int32_t accent = 12 + (int32_t)(gs_mix(take ^ tick ^ e[4]) % 17u);
            int32_t v = clampi((int32_t)vel + ((phase + take) & 1u ? accent : -accent), 1, 127);
            vel = (uint32_t)(v == (int32_t)vel ? (vel > 64u ? v - accent : v + accent) : v);
            if (!kit) dur = (take & 1u) ? (dur * 3u + 3u) / 4u : dur + dur / 4u;
            if (dur > len - at) dur = len - at;
            if (dur > 65535u) dur = 65535u;
        }
        ed_w16(out + 2, dur);
        out[5] = (uint8_t)((e[5] & 128u) | vel);
    }
    return part->nev;
}

static void regen(void)
{
    uint8_t *x = xf_buf;
    const uint32_t cap = sizeof xf_buf;
    uint32_t k = sel, len = pl_v.len_ticks, kept = 0, tries, i, j, cnt = 0, eo = 0, off, oe, was, total;
    uint32_t seed = gen_seed, bars = gen_bars;
    const uint8_t *c = play_buf + PIECE_HDR + k * PIECE_CHREC;
    int n = GEN_EEMPTY;
    gen_opts_t mo;
    uint8_t recipe[PIECE_CHREC];
    piece_cur_t cur;
    piece_note_t first;
    int empty, use_generator;
    if (k >= pl_v.nch || play_only()) return;
    piece_cursor(&pl_v.ch[k], &cur);
    empty = !piece_next(&cur, &first);
    use_generator = empty || (gen_made && !(rg_recorded >> k & 1u));
    if (use_generator && !empty && c[4] == 9u) {    /* both drum and percussion recipes can share the kit MIDI channel */
        for (j = 0; j < pl_v.nch; j++)
            if (j != k && pl_v.ch[j].role == c[0] && pl_v.ch[j].src == c[4]) use_generator = 0;
    }
    if (gen_made) mo_opts(&mo, mo_ad, mo_ac);    /* the song as morphed: its density and chords */
    else if (empty) {
        __builtin_memset(&mo, 0, sizeof mo);
        bars = (uint32_t)clampi((int32_t)((len + 383u) / 384u), 1, GEN_MAX_BARS);
        mo.bars = (uint16_t)bars;
        mo.key = (uint8_t)lk.t.p[P_ROOT];
        mo.mood = lk_scale() == 2u;
        mo.tempo = (uint16_t)clampi((int32_t)(tempo_x10 / 10u), GEN_MIN_TEMPO, GEN_MAX_TEMPO);
        seed = piece_crc32(play_buf, pc_u32(play_buf + 40) - 4u);
    }
    if (empty) {
        __builtin_memcpy(recipe, c, sizeof recipe);
        recipe[4] = 255u;
        mo.parts = 1;
        mo.role[0] = c[0];
        mo.art[0] = GEN_ART_NORMAL;
    }
    ev_lost();                                  /* (US-87: xf_buf is the take's) */
    if (rg_wait) { player_next(0, 0, 0, 0); lv_take(); rg_wait = 0; }   /* (one waiting: switched, or it gives way) */
    if (xf_state != XS_IDLE) { set_status("BUSY: A PIECE IS ARRIVING"); return; }   /* (xf_buf is the piece's) */
    for (tries = 0; tries < 8u && use_generator; tries++) {
        const uint8_t *e, *o = pl_v.ch[k].ev;
        uint32_t tk = 0;
        n = gen_part(&mo, seed, bars, empty ? recipe : c, ++rg_take, x, cap);
        if (n == GEN_EEMPTY) continue;
        if (n < 0) break;
        feel_groove(x, seed, len);              /* felt as the song is, so "the very notes playing" compares */
        if (gen_form) { song_arc(x, play_buf, gen_seed, cap); song_lift(x, play_buf, gen_o.style); }   /* (US-76, US-83: the song's
                                                 * arc and lift on the take too) */
        cnt = pc_u32(x + PIECE_HDR + 8);
        eo = pc_u32(x + PIECE_HDR + 12);
        e = x + eo;
        for (kept = 0; kept < cnt; kept++) { tk += pc_u16(e + kept * PIECE_EV); if (tk >= len) break; }   /* (the piece's length) */
        if (!kept) { n = GEN_EEMPTY; continue; }
        if (kept != pl_v.ch[k].nev) break;
        for (i = 0; i < kept * PIECE_EV && e[i] == o[i]; i++) {}
        if (i < kept * PIECE_EV) break;
        n = GEN_EEMPTY;                         /* (the notes playing: another) */
    }
    if (n <= 0 && !empty) {
        kept = rg_variation(x, &pl_v.ch[k], len, ++rg_take, (int)ch_kit(k));
        eo = 0;
        n = (int)(kept * PIECE_EV);
    }
    if (n <= 0 && empty) {                     /* a short piece can end before the generated role enters */
        uint32_t pulse = ch_kit(k) || role[k] == ROLE_ARP ? 48u : 96u, at, prev = 0, i2;
        uint32_t root = (role[k] == ROLE_BASS || role[k] == ROLE_DRONE ? 36u : 60u) + (uint32_t)lk.t.p[P_ROOT];
        static const uint8_t KIT[4] = {36, 42, 38, 46};
        eo = 0;
        for (i2 = 0; i2 < 4u && (at = i2 * pulse) < len; i2++) {
            uint8_t *e = x + i2 * PIECE_EV;
            ed_w16(e, at - prev);
            ed_w16(e + 2, at + pulse > len ? len - at : pulse);
            e[4] = (uint8_t)(ch_kit(k) ? KIT[i2] : root + (i2 & 1u ? 7u : 0u));
            e[5] = (uint8_t)(i2 & 1u ? 72u : 92u);
            prev = at;
        }
        kept = i2;
        n = (int)(kept * PIECE_EV);
    }
#ifdef DINGHY_HOST
    printf("%6u ms  REGEN ch %u take %u: %d\n", fm1_ms, k, rg_take, n);   /* (tests: which take, made or why not) */
#endif
    was = pc_u32(play_buf + 40);
    off = pc_u32(c + 12);
    oe = pl_v.ch[k].nev * PIECE_EV;
    total = was - oe + kept * PIECE_EV;
    if (total > cap) { set_status("32 KB IS FULL: NO NEW TAKE"); return; }
    ed_mv(x, cap - kept * PIECE_EV, eo, kept * PIECE_EV);   /* (the new events to the top, then the piece below them) */
    for (i = 0; i < off; i++) x[i] = play_buf[i];
    ed_mv(x, off, cap - kept * PIECE_EV, kept * PIECE_EV);
    for (i = off + oe; i + 4u < was; i++) x[i - oe + kept * PIECE_EV] = play_buf[i];
    ed_w32(x + PIECE_HDR + k * PIECE_CHREC + 8, kept);
    for (j = k + 1u; j < pl_v.nch; j++) {
        uint8_t *p = x + PIECE_HDR + j * PIECE_CHREC + 12;
        ed_w32(p, pc_u32(p) - oe + kept * PIECE_EV);
    }
    ed_w32(x + 40, total);
    ed_seal(x);
    if (piece_check(x, total)) { set_status("COULD NOT MAKE A NEW TAKE"); return; }
    ui_fmt(rg_msg, sizeof rg_msg, "NEW %s", ROLE_NAME[role[k] < ROLE_COUNT ? role[k] : ROLE_OTHER]);
    rg_now();
}

/* US-77 (decision 104) MORPH: SEL held, a piece composed here, KNOB1 / KNOB2 / PRESETS turn DENSITY / CHORDS /
 * GROOVE. Said large at once (`DENSITY 4/5`); the turns settle (MO_SETTLE: the last setting wins), then the whole song
 * is composed again in xf_buf (gen_morph: gen.c's song for those settings, then feel.c and a SONG's arc, as
 * ns_generate made it), every channel's set-up kept from play_buf (sound, level, pan, voice, glide, tempo), checked and
 * armed for the piece's end (player_next_at_end, rg_wait: from bar 1, no stop); stopped, a section
 * looping or a SONG: at once. The settings as composed give back the song's very bytes. Too big for one 32 KB
 * buffer: said, the setting back to what plays. GLO takes and note edits made since are composed over (a morph is of
 * the song as composed); an unsaved edit as a take is */
static void mo_opts(gen_opts_t *o, uint32_t d, uint32_t c)
{
    *o = gen_o;
    o->energy = (int8_t)((int32_t)d - 2);
    gen_morph_chords(o, c);
}
static void mo_back(void)                       /* not made: the settings back to what plays */
{
    mo_d = mo_ad; mo_c = mo_ac; mo_g = mo_ag;
    mo_due = 0;
    rg_big = 0;
    dirty |= D_POS | D_FOOT;                    /* (the knob bar's DENSITY / CHORDS back too) */
}
static void mo_turn(int32_t dd, int32_t dc, int32_t dg)
{
    uint32_t nc = gen_morph_nchords(&gen_o);
    if (!gen_made) { set_status("MORPH: SONGS MADE HERE ONLY"); return; }
    if (dd) { mo_d = (uint32_t)clampi((int32_t)mo_d + dd, 0, 4); ui_fmt(rg_msg, sizeof rg_msg, "DENSITY %u/5", mo_d + 1u); }
    if (dc) { mo_c = (uint32_t)clampi((int32_t)mo_c + dc, 0, (int32_t)nc - 1); ui_fmt(rg_msg, sizeof rg_msg, "CHORDS %u/%u", mo_c + 1u, nc); }
    if (dg) { mo_g = (uint32_t)clampi((int32_t)mo_g + dg, 0, GEN_MORPH_GROOVES - 1); ui_fmt(rg_msg, sizeof rg_msg, "GROOVE %u/%u", mo_g + 1u, GEN_MORPH_GROOVES); }
    if (rg_wait) { player_next(0, 0, 0, 0); lv_take(); rg_wait = 0; }   /* (one waiting: switched, or it gives way) */
    mo_due = 1;
    mo_t = fm1_ms;
    rg_big = (fm1_ms + 1500u) | 1u;
    set_status(rg_msg);
    dirty |= D_POS;
}
static void mo_poll(void)                       /* (main loop) the turns settled: the song composed again */
{
    uint8_t *x = xf_buf;
    const uint32_t cap = sizeof xf_buf;
    uint32_t ch, nb;
    gen_opts_t o;
    int n;
    if (!mo_due || (int32_t)(fm1_ms - mo_t) < (int32_t)MO_SETTLE || rc.mode) return;
    mo_due = 0;
    if (!gen_made) return;
    if (mo_d == mo_ad && mo_c == mo_ac && mo_g == mo_ag) {   /* (turned back to what plays: nothing to make) */
        ui_fmt(rg_say, sizeof rg_say, "%s PLAYING", rg_msg);
        set_status(rg_say);
        return;
    }
    if (xf_state != XS_IDLE) { set_status("BUSY: A PIECE IS ARRIVING"); mo_back(); return; }   /* (xf_buf is the piece's) */
    mo_opts(&o, mo_d, mo_c);
    ev_lost();                                  /* (US-87: xf_buf is the morph's) */
    n = gen_morph(&o, gen_seed, gen_bars, mo_g, title, x, cap);
#ifdef DINGHY_HOST
    printf("%6u ms  MORPH %u %u %u: %d\n", fm1_ms, mo_d, mo_c, mo_g, n);   /* (tests: which setting, made or why not) */
#endif
    if (n == GEN_EFULL || n == GEN_ESPACE) { set_status("TOO MANY NOTES TO MORPH"); mo_back(); return; }
    if (n > 0) {
        feel_apply(x, o.style, gen_seed);       /* (as ns_generate: the style's sounds, the feel; a SONG's arc) */
        if (gen_form) { song_arc(x, x, gen_seed, cap); song_lift(x, x, o.style); }
        n = (int)pc_u32(x + 40);
    }
    if (n > 0 && x[5] != pl_v.nch) n = GEN_EARG;   /* (a channel added or gone here: not this song's parts) */
    for (ch = 0; n > 0 && ch < pl_v.nch; ch++) {   /* each channel's set-up as it plays */
        uint8_t *c = x + PIECE_HDR + ch * PIECE_CHREC;
        const uint8_t *p = ch_rec(ch);
        if (c[0] != p[0] || c[4] != p[4]) { n = GEN_EARG; break; }
        c[1] = p[1]; c[2] = p[2]; c[3] = p[3]; c[5] = p[5]; c[6] = p[6]; c[7] = p[7];
    }
    if (n > 0) {
        for (nb = 0; nb < 4u; nb++) { x[8 + nb] = play_buf[8 + nb]; x[PIECE_VOICES + nb] = play_buf[PIECE_VOICES + nb]; }
        ed_seal(x);
    }
    if (n <= 0 || piece_check(x, (uint32_t)n)) { set_status("COULD NOT MORPH IT"); mo_back(); return; }
    mo_ad = mo_d; mo_ac = mo_c; mo_ag = mo_g;
    if (!player_playing() || sloop || gen_form) { rg_now(); return; }   /* (a SONG never comes round: at once) */
    rg_big = (fm1_ms + 1500u) | 1u;
    rg_wait = 1;                                /* (before the arm: the switch reads it) */
    player_next_at_end(x, tempo_x10, mute, solo);
    ui_fmt(rg_say, sizeof rg_say, "%s FROM BAR 1", rg_msg);
    set_status(rg_say);
    dirty |= D_POS;
}

/* ---- (US-87, decision 112) EVOLVE ----
 * The playing piece grows forever from itself (evolve.c): a move is made in xf_buf in the bar before a phrase
 * boundary (the UI loop: nothing new in the audio interrupt), then heard from the bar line as an edit is (player_hold,
 * the bytes, player_edited: each part goes on from where it is), or a sound / level / mute posted to the synth at the
 * bar line (synth_sound fades the notes it cuts: no click). The piece as it was stays at xf_buf's top while it fits
 * (EV_ORIG_MAX); STOP (or EVOLVE off) gives it back, sounds and levels too. Never the library's bytes: a piece not
 * kept (too big) stays as evolved, then a new unsaved piece (SAVE makes it a new one), never written over its origin */
static void ev_say_head(void) { dirty |= D_HEAD | D_POS; }   /* (US-88: the header names the personality) */
static int ev_fits(uint32_t ch, uint32_t s)    /* the engine pool can switch channel ch to sound s (a dry run of eng_claim) */
{
    uint32_t e = eng_id(sounds[s].e), i, fm = 0, freeb = 0;
    if (e == ENG_NONE) return 1;
    for (i = 0; i < eng_pool_n; i++) {
        uint32_t mine = eng_blk[ch] == i + 1u;
        if (!eng_pool_own[i] || mine) freeb++;
        else if (eng_pool_own[i] == ENGI_FM6 + 1u) fm++;
    }
    return freeb && !(e == ENGI_FM6 && fm >= ENG_FM6_MAX);
}
static EV_NI void ev_mutes(void)                      /* the user's mutes and EVOLVE's thinned parts */
{
    uint32_t ch, m = ev_run ? ev.mute : 0u;
    for (ch = 0; ch < PIECE_MAX_CH; ch++) player_mute(ch, (int)((mute | m) >> ch & 1u));
}
static EV_NI void ev_keep(void)                       /* the piece as it plays now, kept at xf_buf's top (when it fits) */
{
    uint32_t n = pc_u32(play_buf + 40), k;
    ev_olen = 0;
    if (n > EV_ORIG_MAX || xf_state != XS_IDLE || long_id != LONG_NONE) return;
    for (k = 0; k < n; k++) xf_buf[sizeof xf_buf - n + k] = play_buf[k];
    ev_olen = n;
}
static void ev_rebase(void) { ev_keep(); ev_prep = 0; }
static EV_NI void ev_start(void)
{
    uint32_t ch;
    if (long_id != LONG_NONE || !pl_v.nch) { ev_on = 0; set_status("EVOLVE: NOT FOR LONG PIECES"); return; }
    if (set_on || set_take != SET_NONE) { set_on = 0; set_take = SET_NONE; }   /* (it plays on: the set ends) */
    ev_keep();
    for (ch = 0; ch < PIECE_MAX_CH; ch++) ev_snd0[ch] = snd[ch];
    ev_level_hand = 0;
    ev.fits = ev_fits;
    ev_begin(&ev, play_buf, gen_made ? gen_o.style : EV_NONE, ev_pk, snd);
    ev.hand = gen_made ? (uint8_t)ns_hand : 0;   /* (US-98) the sounds picked on NEW SONG: EVOLVE never moves them */
    ev_loop0 = pl_loop; ev_ring0 = pl_ring;
    pl_loop = 1; pl_ring = 0;                   /* (forever) */
    ev_run = 1; ev_prep = 0; ev_none = 0;
    ev_since = ev.every > 4u ? ev.every - 4u : 0u;   /* (the first move after 4 bars: it is alive from the start) */
    ev_bar = player_pos() / (4u * PIECE_PPQ);
    ev_plan(&ev, play_buf);
    ev_card = 0; ev_osnd = 255;                 /* (US-88) */
    ev_say_head();
    set_status(EV_FOOT);
#ifdef DINGHY_HOST
    printf("%6u ms  EVOLVE START %s kept %u\n", fm1_ms, ev_pers_name(ev.cur), ev_olen);
#endif
}
static EV_NI void ev_end(void)                        /* the song as it was: notes, sounds, levels, mutes */
{
    uint32_t ch, k, playing = player_playing();
    ev_run = ev_prep = ev_pads = 0;
    pl_loop = ev_loop0; pl_ring = ev_ring0;
    if (ev_olen && xf_state == XS_IDLE) {
        if (playing) player_hold();
        for (k = 0; k < ev_olen; k++) play_buf[k] = xf_buf[sizeof xf_buf - ev_olen + k];
        if (playing) player_edited(); else player_refresh();
        for (ch = 0; ch < pl_v.nch; ch++) {
            if (snd[ch] != ev_snd0[ch]) { snd[ch] = ev_snd0[ch]; post(SC_SOUND, ch, snd[ch], 0); }
            post(SC_LEVEL, ch, pl_v.ch[ch].vol, pl_v.ch[ch].pan);
        }
        edit_forget();
    } else {                                    /* (not kept: the evolved piece stays, a new one, never its origin's) */
        loaded_id = 0xFFFFFFFFu;
        edited = 1; discard = 0;
    }
    ev_olen = 0;
    ev_mutes();
    dirty |= D_ALL;
#ifdef DINGHY_HOST
    printf("%6u ms  EVOLVE END after %u moves\n", fm1_ms, ev.moves);
#endif
}
static EV_NI void ev_toggle(void)
{
    if (play_only()) return;
    ev_on ^= 1u;
    if (ev_on) set_status(player_playing() ? "EVOLVE ON" : "EVOLVE ON: PLAY STARTS IT");
    else set_status("EVOLVE OFF: SONG AS IT WAS");
    dirty |= D_ALL;
}
static EV_NI void ev_turn(int32_t d)                  /* KNOB4: AUTO, GROW, DREAM, REMIX, JAZZ, CINEMA, MINIMAL */
{
    static char b[32];
    ev_pk = (uint32_t)(((int32_t)ev_pk + d) % (int32_t)EP_N + (int32_t)EP_N) % EP_N;
    ev_set_pers(&ev, ev_pk);
    if (ev_run && !ev_prep) ev_plan(&ev, play_buf);   /* (the next move: the new personality's) */
    ui_fmt(b, sizeof b, "EVOLVE: %s", ev_pers_name(ev_pk));
    set_status(b);
    if (ev_run) ev_say_head();
    dirty |= D_FOOT | D_HEAD;
}
static EV_NI void ev_apply(void)                      /* (at the bar line) the move made in xf_buf, heard */
{
    uint32_t k, ch = ev_mv.ch;
    if (ev_len > 0) {
        player_hold();
        for (k = 0; k < (uint32_t)ev_len; k++) play_buf[k] = xf_buf[k];
        player_edited();
        edit_forget();
    }
    ev_osnd = 255;
    ev_card = fm1_ms + !fm1_ms;                 /* (US-88) said on the card from now (0: none) */
    if (ev_mv.snd != EV_NONE && ch < pl_v.nch) {   /* (a sound move, or a chapter's first) */
        uint8_t *r = play_buf + PIECE_HDR + ch * PIECE_CHREC;
        ev_osnd = snd[ch];                      /* (US-88) OLD -> NEW on its row */
        snd[ch] = ev_mv.snd;
        r[1] = ev_mv.snd;
        if (!(ev_level_hand >> ch & 1u)) r[2] = ev_mv.vol;
        ed_seal(play_buf);
        player_hold(); player_edited();         /* (pl_v reads the record again) */
        post(SC_SOUND, ch, ev_mv.snd, 0);
        post(SC_LEVEL, ch, r[2], r[3]);
    }
    ev_mutes();
    ev_say_head();
    dirty |= D_STRIPS | D_POS;
#ifdef DINGHY_HOST
    printf("%6u ms  EVOLVE %u %u %u %s | %s | tick %u\n", fm1_ms, ev.moves, ev_mv.kind, ev_mv.ch, ev.label, ev_chapter_name(&ev), player_pos());
#endif
}
/* (US-88) bars until the next move is heard (as ev_poll decides: enough bars since the last, then a phrase line) */
static uint32_t ev_bars_left(void)
{
    const uint32_t bar = 4u * PIECE_PPQ;
    uint32_t b = player_pos() / bar, pb = (pl_v.len_ticks + bar - 1u) / bar, ph = pb >= 4u && pb % 4u == 0 ? 4u : pb % 2u == 0 ? 2u : pb, k;
    if (ev_prep) return 1;
    for (k = 0; k < 64u; k++)
        if (ev_since + k + 1u >= ev.every && ((b + k + 1u) % pb % ph == 0 || sloop)) break;   /* (round the piece) */
    return k + 1u;
}
/* (US-88; 2.0.2: HOLD SAVE, on any song, a plain SAVE saves over the song) a save point: this moment as a new piece, `<the song> EVO <n>` (the first n free; an EVO piece's
 * own number dropped first, so it counts on from its song), the notes, sounds and levels as heard; the song itself
 * untouched, EVOLVE going on. The library's own save (lib_put: nothing written when it is full) */
static EV_NI void ev_save(void)
{
    static char say[6 + PIECE_NAME + 1] = "COPY: ";   /* (the footer, the name in it) */
    char base[PIECE_NAME + 1], was[PIECE_NAME], *nm = say + 6;
    uint32_t k, n, bl, ch, len = pc_u32(play_buf + 40);
    int32_t id;
    static uint32_t kept_key, kept_id = 0xFFFFFFFFu;   /* (2.0.2) the moment last kept: SAVE again on the same one */
    uint32_t key;                                       /* writes nothing (each press used to keep one more copy) */
    for (ch = 0; ch < pl_v.nch; ch++) play_buf[PIECE_HDR + ch * PIECE_CHREC + 1u] = snd[ch];   /* (the sounds as heard) */
    key = lib_crc(0, play_buf, len);
    key = lib_crc(key, &fxv[0][0], sizeof fxv);
    key = lib_crc(key, &envv[0][0], sizeof envv);
    key = lib_crc(key, (const uint8_t *)&tempo_x10, sizeof tempo_x10);
    k = mute | (ev_run ? ev.mute : 0u);
    key = lib_crc(key, (const uint8_t *)&k, sizeof k);
    if (key == kept_key && lib_find(kept_id) >= 0) { set_status("COPY ALREADY KEPT"); return; }
    for (k = 0; k < PIECE_NAME; k++) base[k] = (char)(was[k] = play_buf[16 + k]);
    base[PIECE_NAME] = 0;
    for (bl = 0; base[bl]; bl++) {}
    for (k = bl; k && base[k - 1u] >= '0' && base[k - 1u] <= '9'; k--) {}
    if (k < bl && k >= 4u && base[k - 1u] == ' ' && base[k - 2u] == 'O' && base[k - 3u] == 'V' && base[k - 4u] == 'E') bl = k - 4u;
    else if (k < bl && k >= 5u && base[k - 1u] == ' ' && base[k - 2u] == 'Y' && base[k - 3u] == 'P' && base[k - 4u] == 'O' &&
             base[k - 5u] == 'C') bl = k - 5u;   /* (2.0.2: a copy of a copy counts on from its song too) */
    while (bl && base[bl - 1u] == ' ') bl--;
    for (n = 1; n < 1000u; n++) {
        const char *w = ev_run ? "EVO" : "COPY";   /* (2.0.2) HOLD SAVE outside EVOLVE: "<song> COPY n" */
        uint32_t room = PIECE_NAME - (n < 10u ? 3u : n < 100u ? 4u : 5u) - (ev_run ? 3u : 4u);   /* (" EVO n": cut to fit) */
        base[bl < room ? bl : room] = 0;
        ui_fmt(nm, PIECE_NAME + 1u, "%s %s %u", base, w, n);
        if (!ns_taken(nm)) break;
    }
    for (k = 0, bl = 1; k < PIECE_NAME; k++) { if (!nm[k]) bl = 0; play_buf[16 + k] = (uint8_t)(bl ? nm[k] : 0); }
    ed_seal(play_buf);
    id = lib_put_new(nm, play_buf, len);
#ifdef DINGHY_HOST
    printf("%6u ms  EVOLVE SAVE %d %s %u %08X\n", fm1_ms, (int)id, nm, len, pc_u32(play_buf + len - 4u));
#endif
    for (k = 0; k < PIECE_NAME; k++) play_buf[16 + k] = was[k];   /* (the song's name again: it plays on as itself) */
    ed_seal(play_buf);
    if (id < 0) set_status(id == LIB_FULL ? FULL_SAY : "SAVE FAILED");
    else if (save_prefs((uint32_t)id, mute | (ev_run ? ev.mute : 0u))) { lib_del((uint32_t)id); set_status("SAVE FAILED"); }
    else { kept_key = key; kept_id = (uint32_t)id; set_status(saved_say(say)); }
}
static EV_NI void ev_poll(void)                       /* (main loop) */
{
    const uint32_t bar = 4u * PIECE_PPQ;
    uint32_t pos, b, pb, ph, ch;
    if (!ev_on || !player_playing() || scr == 5u) { if (ev_run) ev_end(); return; }
    if (!ev_run) { ev_start(); return; }
    {   /* (US-88) the card, the lit part, the sound row: each step drawn once; the footer back to what to press */
        uint32_t age = fm1_ms - ev_card, ph = !ev_card || ev_prep || age >= EV_CARD_MS ? 0u : age < 500u ? 3u : age < 1200u ? 2u : 1u;
        if (ph != ev_ph) { ev_ph = ph; dirty |= D_POS | D_STRIPS; }
        if (status_n != ev_sn) { ev_sn = status_n; ev_st = fm1_ms; }
        if (scr == 1u && status != EV_FOOT && fm1_ms - ev_st >= 4000u) set_status(EV_FOOT);
    }
    if (xf_state != XS_IDLE) { ev_lost(); return; }   /* (a piece arriving: xf_buf is its) */
    if (rc.mode || pl_nx || rg_wait || mo_due) return;
    pos = player_pos();
    b = pos / bar;
    if (b != ev_bar || pos < ev_pos) { ev_bar = b; ev_since++; }   /* (a section looped round: a bar too) */
    ev_pos = pos;
    pb = (pl_v.len_ticks + bar - 1u) / bar;
    ph = pb >= 4u && pb % 4u == 0 ? 4u : pb % 2u == 0 ? 2u : pb;
    if (!ev_prep) {                             /* the bar before a phrase boundary, enough bars since the last move */
        uint32_t nb = b + 1u >= pb ? 0u : b + 1u;
        if (ev_since + 1u < ev.every || (nb % ph && !sloop)) return;   /* (a section looping: its every round) */
        for (ch = 0; ch < pl_v.nch; ch++) ev.snd[ch] = snd[ch];   /* (PRESETS turned meanwhile: as heard) */
        ev_len = ev_make(&ev, play_buf, ev_olen ? xf_buf + sizeof xf_buf - ev_olen : 0, ev_olen, xf_buf, sizeof xf_buf - ev_olen, &ev_mv);
        if (ev_len < 0) {
            ev_since = 0;
            if (!ev_none++) set_status("EVOLVE: NOTHING TO GROW");
            return;
        }
        ev_prep = 1;
        ev_pbar = b;
        /* REMIX: every other move rides US-83's BUILD for the bar before it, the DROP (crash, a bar louder) with it */
        ev_pads = ev.cur == EP_REMIX && ev.drums != EV_NONE && (ev.moves & 1u) ? PP_BUILD : 0u;
        ev_due = nb ? nb * bar : pl_v.len_ticks;
        return;
    }
    if (b == ev_pbar && pos + PIECE_PPQ / 4u < ev_due) return;   /* (its last 16th: the new notes from the bar line) */
    ev_prep = 0;
    ev_since = 0;
    ev_apply();
    ev_pads = 0;                                /* (the DROP: on this bar line, with the move) */
}

/* US-82 (decision 109) NEW SONG, a style picked: REC, your idea. A bar of clicks at the tempo shown (live.c's count-in,
 * the player stopped), then up to 2 bars played on the note keys (F3 .. G5, as they are) or MIDI IN, heard on the
 * style's lead sound, each note on a 1/16 grid as it starts (32 notes at most); REC again (or any button) ends it
 * sooner. No note: nothing changes. Else the key it was played in sets ALGORITHM's (gen_idea_key), `YOUR IDEA` large
 * a moment, then its line in amber; PLAY / GLO / ENV then compose on it (gen.c: the lead states it). REC held 1 s
 * (or EMPTY) clears it. Played in the main loop (rc_clock, the audio interrupt's tick): nothing in the audio path */
enum { IC_OFF, IC_COUNT, IC_ON };
#define IC_STEP (PIECE_PPQ / 4u)                /* a 16th, in rc_clock's ticks */
#define IC_HOLD_MS 1000u
#define IC_BIG_MS 2500u
static gen_idea_t ic_got;                       /* the idea being played */
static uint8_t ic_h[12];                        /* the notes played but not kept (a chord's lower ones): for its key */
static uint8_t ic_bass;                         /* the lowest note of the last step played (the last chord's bass) */
static struct { uint32_t mode, t0, hold, held, keys, tempo, beat, big; char line[12]; } ic;
static uint32_t ic_steps(uint32_t at)           /* rc_clock at to the idea's 16ths, rounded (before its start: 0) */
{
    int32_t tk = (int32_t)(at - ic.t0) + (int32_t)IC_STEP / 2;
    return tk < 0 ? 0u : (uint32_t)tk / IC_STEP;
}
static void ic_close(gen_inote_t *v, uint32_t end)
{
    uint32_t e = end > GEN_IDEA_STEPS ? GEN_IDEA_STEPS : end;
    v->len = (uint8_t)(e > v->step ? e - v->step : 1u);
}
static void ic_on(uint32_t p, uint32_t vel)
{
    uint32_t st;
    if (!ic.mode || p > 127u) return;
    if (!vel) vel = 1u;
    post(SC_LIVE_ON, 0, p, vel);                /* (heard: channel 1, the style's lead sound) */
    if ((int32_t)(rc_clock - ic.t0) < -(int32_t)IC_STEP / 2) return;   /* (the count-in) */
    st = ic_steps(rc_clock);
    if (st >= GEN_IDEA_STEPS) return;
    if (!ic_got.n || ic_got.v[ic_got.n - 1u].step != st || p < ic_bass) ic_bass = (uint8_t)p;
    if (ic_got.n && ic_got.v[ic_got.n - 1u].step == st) {   /* one note a 16th: the highest (a chord: its top, the tune) */
        gen_inote_t *v = &ic_got.v[ic_got.n - 1u];
        uint32_t lo = p > v->pitch ? v->pitch : p;
        if (ic_h[lo % 12u] < 240u) ic_h[lo % 12u] += 3u;
        if (p > v->pitch) { v->pitch = (uint8_t)p; v->len = 0; }
        return;
    }
    if (ic_got.n >= GEN_IDEA_MAX) return;
    ic_got.v[ic_got.n++] = (gen_inote_t){(uint8_t)p, (uint8_t)st, 0, (uint8_t)(vel > 127u ? 127u : vel)};
    dirty |= D_POS;
}
static void ic_off(uint32_t p)
{
    uint32_t i;
    if (!ic.mode) return;
    post(SC_LIVE_OFF, 0, p, 0);
    for (i = ic_got.n; i-- > 0;)
        if (ic_got.v[i].pitch == p && !ic_got.v[i].len) { ic_close(&ic_got.v[i], ic_steps(rc_clock)); break; }
}
static void ic_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    if ((st & 0xF0u) == 0x90u && d2) ic_on(d1 & 127u, d2);
    else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u) ic_off(d1 & 127u);
}
static void ic_line(void)                       /* "7 NOTES" (the key is ALGORITHM's line, and beside it) */
{
    ui_fmt(ic.line, sizeof ic.line, "%u NOTE%s", (uint32_t)idea.n, idea.n == 1u ? "" : "S");
}
static void ic_stop(void)                       /* over: the clicks stop, notes still held end, the tempo and channel 1 back */
{
    uint32_t i;
    rc_counting = 0;
    for (i = 0; i < ic_got.n; i++)
        if (!ic_got.v[i].len) { post(SC_LIVE_OFF, 0, ic_got.v[i].pitch, 0); ic_close(&ic_got.v[i], GEN_IDEA_STEPS); }
    ic.mode = IC_OFF;
    ic.hold = 0;
    set_tempo(ic.tempo);
    if (pl_v.nch) chan_synth(0);
    dirty = D_ALL;
}
static void ic_done(void)                       /* the idea played: kept, its key set; or nothing (no note) */
{
    uint32_t i;
    ic_stop();
    if (!ic_got.n) { set_status("NO NOTES: REC TO TRY AGAIN"); return; }
    if (ic_bass != ic_got.v[ic_got.n - 1u].pitch) ic_h[ic_bass % 12u] += 6u;   /* (the last chord's bass, as a last note's) */
    ns.km = gen_idea_key(&ic_got, ic_h, ns.km); /* (every note, a chord's lower ones too) */
    ic_got.key = (uint8_t)(ns.km / 2u);
    ic_got.mood = (uint8_t)(ns.km & 1u);
    idea = ic_got;
    ic_line();
    ic.big = (fm1_ms + IC_BIG_MS) | 1u;
    set_status("PLAY USES IT \xC2\xB7 HOLD REC CLEARS");
#ifdef DINGHY_HOST
    printf("%6u ms  IDEA %u key %u mood %u:", fm1_ms, (uint32_t)idea.n, (uint32_t)idea.key, (uint32_t)idea.mood);
    for (i = 0; i < idea.n; i++) printf(" %u@%u+%u", (uint32_t)idea.v[i].pitch, (uint32_t)idea.v[i].step, (uint32_t)idea.v[i].len);
    printf("\n");
#endif
}
static void ic_arm(void)                        /* REC: the count-in (the player stopped, its tempo the one shown) */
{
    player_stop();
    while (player_playing()) platform_poll();
    lk_midi_off();
    __builtin_memset(&ic_got, 0, sizeof ic_got);
    __builtin_memset(ic_h, 0, sizeof ic_h);
    ic.tempo = pl_tempo;
    set_tempo(ns.tempo_x10);
    post(SC_SOUND, 0, FEEL_PAL[ns.style - 1u][FS_LEAD][0].id, ROLE_LEAD + 1u);
    post(SC_LEVEL, 0, 110, 64);
    ic.t0 = rc_clock + RC_BAR;
    rc_go = ic.t0;
    rc_next = rc_clock;
    rc_counting = 1;
    ic.mode = IC_COUNT;
    ic.beat = 4u;
    set_status("PLAY YOUR IDEA  4");
    ic.big = 0;
    ic.hold = 1;
    ic.held = fm1_ms;
    ic.keys = fm1_in.notes;
    dirty = D_ALL;
}
/* (main loop, NEW SONG) the idea being played: the count-in, then the keys, the end */
static void ic_poll(uint32_t pressed, uint32_t keys)
{
    uint32_t k, up = ic.keys & ~fm1_in.notes, bit;
    if (ic.hold && !(fm1_in.buttons >> BTN_REC & 1u)) ic.hold = 0;
    if (ic.hold && fm1_ms - ic.held >= IC_HOLD_MS) {   /* REC held: the idea cleared, nothing kept */
        ic_got.n = 0;
        ic_stop();
        idea.n = 0;
        set_status("IDEA CLEARED");
        return;
    }
    for (k = 0; k < 27u; k++) {                 /* the note keys: F3 .. G5, as they are (a tap shorter than a pass: on, off) */
        bit = 1u << k;
        if (keys & bit) ic_on(53u + k, 100u);
        if ((up & bit) || ((keys & bit) && !(fm1_in.notes & bit))) ic_off(53u + k);
    }
    ic.keys = fm1_in.notes;
    if (ic.mode == IC_COUNT) {
        int32_t left = (int32_t)(rc_go - rc_clock);
        if (left <= 0) {
            ic.mode = IC_ON;
            ic.beat = 0;
            rc_counting = 0;
            set_status("PLAY UP TO 2 BARS \xC2\xB7 REC ENDS IT");
            dirty |= D_ALL;
        } else if (rc_beats((uint32_t)left) != ic.beat) {
            static const char *const CT[4] = {"PLAY YOUR IDEA  4 3 2 1", "PLAY YOUR IDEA  4 3 2", "PLAY YOUR IDEA  4 3", "PLAY YOUR IDEA  4"};
            ic.beat = rc_beats((uint32_t)left);
            set_status(CT[ic.beat - 1u]);
            dirty |= D_POS;
        }
    } else if (ic.mode == IC_ON && (int32_t)(rc_clock - ic.t0) >= (int32_t)(2u * RC_BAR)) {
        ic_done();
        return;
    } else if (ic.mode == IC_ON && (rc_clock - ic.t0) / RC_BAR != ic.beat) {
        ic.beat = (rc_clock - ic.t0) / RC_BAR;  /* (the bar: 0, 1) */
        dirty |= D_POS;
    }
    if (pressed) ic_done();                     /* REC again, or any button: what was played is kept */
}

static void newsong_input(uint32_t pressed, uint32_t keys)
{
    int32_t d;
    if (ic.mode) {                              /* (US-82) your idea being played: the knobs wait */
        static const uint8_t ENCS[7] = {ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4, ENC_SELECT, ENC_ALGORITHM, ENC_PRESETS};
        for (d = 0; d < 7; d++) (void)fm1_enc_take(ENCS[d]);
        ic_poll(pressed, keys);
        return;
    }
    if (ic.big && (int32_t)(fm1_ms - ic.big) >= 0) { ic.big = 0; dirty = D_ALL; ns_hint(); }   /* (YOUR IDEA said long enough) */
    if ((pressed & 1u << BTN_REC) && !ns.style) { set_status("PICK A STYLE, THEN REC"); pressed &= ~(1u << BTN_REC); }
    if (pressed & 1u << BTN_REC) { ic_arm(); return; }
    if ((d = fm1_enc_take(ENC_KNOB1)) != 0) {
        ns.n = (uint32_t)clampi((int32_t)ns.n + d, 1, (int32_t)PIECE_MAX_CH);
        if (ns.sel >= ns.n) ns.sel = ns.n - 1u;
        dirty |= D_LIST;
    }
    if ((d = fm1_enc_take(ENC_KNOB4)) != 0) { ns.sel = (uint32_t)clampi((int32_t)ns.sel + d, 0, (int32_t)ns.n - 1); dirty |= D_LIST; }
    if ((d = fm1_enc_take(ENC_PRESETS)) != 0) {
        uint32_t pk = ns_type(ns.pick[ns.sel], ns.base[ns.sel], d);   /* (US-98) its sound's type; STYLE'S */
        ns.pick[ns.sel] = (uint8_t)pk;
        ns.role[ns.sel] = pk < sound_count ? CAT_ROLE[sound_cat[pk]] : ns.base[ns.sel];
        dirty |= D_LIST;
    }
    if ((d = fm1_enc_take(ENC_KNOB2)) != 0) { ns.tempo_x10 = (uint32_t)clampi((int32_t)ns.tempo_x10 + d * 10, 400, 2400); dirty |= D_HEAD; }
    if ((d = fm1_enc_take(ENC_KNOB3)) != 0) {  /* LENGTH: at least a bar a section of the style, 64 at most */
        ns.bars = (uint32_t)clampi((int32_t)ns.bars + d, (int32_t)ns_min_bars(), (int32_t)GEN_MAX_BARS);
        dirty |= D_HEAD;
    }
    if ((d = fm1_enc_take(ENC_SELECT)) != 0) { /* STYLE: its own tempo and mood come with it; (US-70) the styles, then
                                                 * EMPTY last; (US-81) it wraps both ways: left of POP is EMPTY */
        uint32_t nst = gen_nstyles(), at = ns.style ? ns.style - 1u : nst;
        int32_t w = ((int32_t)at + d) % (int32_t)(nst + 1u);
        uint32_t st = (uint32_t)(w < 0 ? w + (int32_t)(nst + 1u) : w);
        st = st == nst ? 0u : st + 1u;
        if (st != ns.style && st) { ns.tempo_x10 = gen_style_tempo(st - 1u) * 10u; ns.km = (ns.km & ~1u) | gen_style_mood(st - 1u); }
        ns.style = st;
        if (ns.bars < ns_min_bars()) ns.bars = ns_min_bars();
        ns_style_name();
        ns_hint();
        if (!st && idea.n) { idea.n = 0; set_status("IDEA CLEARED"); }   /* (US-82: EMPTY has no lead to state it) */
        dirty |= D_HEAD | D_LIST;
    }
    if ((d = fm1_enc_take(ENC_ALGORITHM)) != 0) {   /* (US-98) the picked part's sound, in the type PRESETS set */
        if (ns.pick[ns.sel] < sound_count) ns.pick[ns.sel] = (uint8_t)cat_walk(ns.pick[ns.sel], d);
        else set_status("PRESETS FIRST: SOUND TYPE");
        dirty |= D_LIST;
    }
    d = (pressed & 1u << BTN_OCT_UP ? 1 : 0) - (pressed & 1u << BTN_OCT_DOWN ? 1 : 0);
    if (d) {                                    /* the key and mood: C MAJ, C MIN, C# MAJ .. B MIN (US-98: OCT - / +, ALGORITHM before) */
        static char label[20];
        int32_t k = ((int32_t)ns.km + d) % 24;
        ns.km = (uint32_t)(k < 0 ? k + 24 : k);
        ui_fmt(label, sizeof label, "KEY: %s %s", NS_KEY[ns.km / 2u], ns.km & 1u ? "MINOR" : "MAJOR");
        set_status(label);
        dirty |= D_LIST;
    }
    if ((pressed & 1u << BTN_SEQ) && ns.style) {   /* (US-76) LOOP / SONG; (US-87) then EVOLVE */
        ns.song = (ns.song + 1u) % 3u;
        set_status(ns.song == 2u ? "EVOLVE: IT GROWS FROM ITSELF, ON AND ON" : ns.song ? "SONG: PLAYS ONCE, THEN ENDS" : "LOOP: PLAYS ROUND TILL STOP");
        dirty |= D_HEAD;
    }
    if (pressed & 1u << BTN_HOME) { scr = 0; dirty = D_ALL; status = ""; ns_ask = 0; return; }
    if ((pressed & 1u << BTN_GLO) || ((pressed & 1u << BTN_PLAY) && ns.style)) { ns_generate(pressed & 1u << BTN_PLAY ? NS_PLAY : NS_GLO); return; }
    if (pressed & 1u << BTN_PLAY) {
        uint32_t k, len;
        int32_t id;
        int i;
        for (k = 1u; k < 1000u; k++) { ui_fmt(ns_name, sizeof ns_name, "NEW %u", k); if (!ns_taken(ns_name)) break; }
        len = edit_blank(play_buf, ns.n, ns.role, ns.tempo_x10, ns.bars * PIECE_PPQ * 4u, ns_name);
        ns_picks(play_buf);                     /* (US-98) EMPTY too: the sounds picked */
        id = lib_put_new(ns_name, play_buf, len);
        if (id < 0) { set_status(id == LIB_FULL ? FULL_SAY : "SAVE FAILED"); return; }   /* nothing made */
        if ((i = lib_find((uint32_t)id)) < 0 || open_piece((uint32_t)i)) return;
        cur = (uint32_t)i;
        scr = 1;
        dirty = D_ALL;
        set_status("EMPTY: FILL WITH STEPS / REC");
    }
}

/* (US-64, decision 92) library entry id is about to be deleted (fm1c delete, LIBRARY): a long piece streamed from it
 * lets go first. Playing: it stops at once, every note let go, nothing read of it again (player_cut), and the footer
 * says STOPPED: <name> DELETED once the stop is seen (cut_msg); loaded but stopped: PLAY does nothing until a piece
 * opens. A set's long next piece armed from it: withdrawn, so the set passes it over as US-58 does. A piece in RAM
 * (32 KB or less) is untouched: it plays on, as before */
static const char *cut_msg;
static void long_deleting(uint32_t id)
{
    static char msg[48];
    int i = lib_find(id);
    const lib_entry_t *e = i < 0 ? 0 : lib_entry((uint32_t)i);
    char nm[PIECE_NAME + 1];
    uint32_t k;
    if (!e || e->len <= sizeof play_buf) return;
    lv_take();                                  /* (a switch to it already made: it is the playing piece now) */
    if (long_nx_len && long_ids[long_at ^ 1u] == id) {
        player_next(0, 0, 0, 0);
        long_nx_len = 0;
        set_take = SET_NONE;
    }
    if (long_id != id) return;
    for (k = 0; k < PIECE_NAME && e->name[k]; k++) nm[k] = e->name[k] >= 32 && e->name[k] <= 126 ? e->name[k] : '?';
    nm[k] = 0;
    if (player_playing()) {
        ui_fmt(msg, sizeof msg, "STOPPED: %s DELETED", nm);
        while (k > 1u && text_w(&UI_S, msg) > 232) {   /* (cut by width, as LIBRARY's question) */
            nm[--k] = 0;
            ui_fmt(msg, sizeof msg, "STOPPED: %s.. DELETED", nm);
        }
        cut_msg = msg;
        set_status(msg);
    }
    player_cut();
    loaded_id = 0xFFFFFFFFu;
}

/* (US-52) LIBRARY: FX asks to delete the selected piece, FX again deletes it (lib_del: atomic, as fm1c delete); the
 * set and the loaded piece let go of it, the selection stays in range */
static uint32_t del_ask = SET_NONE;             /* the library id the question is about (SET_NONE: none) */
static void library_delete(uint32_t n)
{
    static char del_msg[40];
    const lib_entry_t *e = n ? lib_entry(cur) : 0;
    char nm[PIECE_NAME + 1];
    uint32_t id, k, max;
    if (!e) { del_ask = SET_NONE; set_status("LIBRARY IS EMPTY"); return; }
    id = e->id;
    max = del_ask == id ? PIECE_NAME : 13u;     /* (the question's name cut to keep "? FX = YES" on the 30 characters) */
    for (k = 0; k < max && e->name[k]; k++) nm[k] = e->name[k] >= 32 && e->name[k] <= 126 ? e->name[k] : '?';
    nm[k] = 0;
    if (del_ask != id) {
        del_ask = id;
        ui_fmt(del_msg, sizeof del_msg, "DELETE %s? FX = YES", nm);
        while (k > 1u && text_w(&UI_S, del_msg) > 232) {   /* (US-55: cut by width, so the status line keeps it whole) */
            nm[--k] = 0;
            ui_fmt(del_msg, sizeof del_msg, "DELETE %s..? FX = YES", nm);
        }
        set_status(del_msg);
        return;
    }
    del_ask = SET_NONE;
    long_deleting(id);                          /* (US-64) a long piece streamed from it lets go first */
    if (lib_del(id) != LIB_OK) { set_status("DELETE FAILED"); return; }
    if (loaded_id == id) loaded_id = 0xFFFFFFFFu;
    set_prune();
    n = lib_count();
    if (cur >= n) cur = n ? n - 1u : 0u;
    ui_fmt(del_msg, sizeof del_msg, "DELETED %s", nm);
    set_status(del_msg);
    dirty |= D_HEAD | D_LIST;
}

/* (US-46) LIBRARY: ARP adds the selected piece to the set, GLO clears the set, SEQ plays it */
static void library_buttons(uint32_t pressed, uint32_t n)
{
    if (pressed & 1u << BTN_FX) library_delete(n);
    if ((pressed & 1u << BTN_ARP) && n) set_add(cur);
    if (pressed & 1u << BTN_GLO) { set_status(setl.n ? "SET CLEARED" : "SET IS EMPTY"); setl.n = 0; set_save(); }
    if (pressed & 1u << BTN_SEQ) set_start(0);
    if (pressed & 1u << BTN_REC) {              /* (US-69) MIDI OUT on / off: kept at once (blob 3), heard from the next block */
        devprefs.midi_out ^= 1u;
        player_midi(devprefs.midi_out);
        if (blob_save(3, &devprefs, sizeof devprefs)) set_status("SAVE FAILED");
        else set_status(devprefs.midi_out ? "MIDI OUT ON" : "MIDI OUT OFF");
    }
}

static void library_show_status(void)
{
    lib_msg = status;
    lib_msg_at = fm1_ms;
    dirty |= D_FOOT;
}

static void library_input(uint32_t pressed, uint32_t keys)
{
    int32_t d = fm1_enc_take(ENC_SELECT), pg = fm1_enc_take(ENC_ALGORITHM), other = fm1_enc_take(ENC_KNOB1) | fm1_enc_take(ENC_KNOB2) |
                                                  fm1_enc_take(ENC_KNOB3) | fm1_enc_take(ENC_KNOB4) | fm1_enc_take(ENC_PRESETS);
                                                /* (every encoder read here: a turn cancels a delete, and none waits for PLAYER) */
    uint32_t n = lib_count(), said = status_n;
    if (lib_msg && del_ask == SET_NONE && fm1_ms - lib_msg_at >= 3000u) {
        lib_msg = 0;
        dirty |= D_FOOT;
    }
    if (del_ask != SET_NONE && ((pressed & ~(1u << BTN_FX)) || d || pg || other || keys)) {   /* (US-52) a delete asked:
                                                 * anything but FX cancels it, and does nothing else */
        del_ask = SET_NONE;
        lib_msg = 0;
        dirty |= D_FOOT;
        return;
    }
    library_buttons(pressed, n);
    if (status_n != said && scr == 0) library_show_status();
    if (d && n) {
        lib_msg = 0;
        int32_t c = (int32_t)cur + d;
        cur = (uint32_t)(c < 0 ? 0 : c >= (int32_t)n ? (int32_t)n - 1 : c);
        dirty |= D_LIST;
    }
    if (pg && n) {                              /* (US-68) ALGORITHM: a page (the rows shown) a detent, clamped at the
                                                 * first and the last; the rows move with it, the pick keeping its row */
        int32_t c = (int32_t)cur + pg * (int32_t)LIB_ROWS, t, tmax = n > LIB_ROWS ? (int32_t)(n - LIB_ROWS) : 0;
        lib_msg = 0;
        c = c < 0 ? 0 : c >= (int32_t)n ? (int32_t)n - 1 : c;
        t = (int32_t)top + (c - (int32_t)cur);
        top = (uint32_t)(t < 0 ? 0 : t > tmax ? tmax : t);
        cur = (uint32_t)c;
        dirty |= D_LIST;
    }
    if (pressed & 1u << BTN_SAVE) { newsong_open(); return; }   /* NEW SONG (US-38) */
    if ((pressed & 1u << BTN_PLAY) && n && !open_piece(cur)) {
        scr = 1;
        player_play();
        status = "PLAYING";
        dirty = D_ALL;
    } else if (status_n != said && scr == 0) library_show_status();   /* (US-47: why it did not open) */
}

/* (US-85) HOME held HELP_MS on any screen: what every control does there, now (tools/tests/test_help.py holds each
 * table to the controls its screen's input code reads). HOME acts when let go, so a hold only shows the help: the music
 * plays on, the screen comes back as it was. Rows by importance and by the current mode. */
#define HELP_MS 600u
enum { HP_ALL = 0, HP_GEN = 1, HP_REC, HP_TAKE };
typedef struct { const char *ctl, *what; uint8_t when; } hp_row_t;
static const hp_row_t HP_LIBRARY[] = {
    {"SELECT", "PICK A SONG", 0}, {"PLAY", "OPEN AND PLAY", 0}, {"SAVE", "NEW SONG", 0}, {"ALGORITHM", "PAGE UP / DOWN", 0},
    {"ARP", "ADD TO THE SET", 0}, {"SEQ", "PLAY THE SET", 0}, {"GLO", "CLEAR THE SET", 0}, {"FX", "DELETE THE SONG", 0},
    {"REC", "MIDI OUT ON / OFF", 0}};
static const hp_row_t HP_NEWSONG[] = {
    {"PLAY", "COMPOSE IT", 0}, {"SELECT", "STYLE", 0}, {"OCT - / +", "KEY AND MOOD", 0}, {"SEQ", "LOOP SONG EVOLVE", 0},
    {"GLO", "SURPRISE ME", 0}, {"KNOB3", "LENGTH", 0}, {"KNOB2", "TEMPO", 0}, {"KNOB1", "HOW MANY PARTS", 0},
    {"KNOB4", "PICK A PART", 0}, {"PRESETS", "ITS SOUND TYPE", 0},
    {"ALGORITHM", "THE SOUND", 0}, {"REC", "PLAY YOUR IDEA", 0}, {"HOME", "BACK", 0}};
static const hp_row_t HP_PLAYER[] = {
    {"PLAY", "PLAY / STOP", 0}, {"+ NEW PART", "SELECT, THEN A KEY", 0}, {"ARP", "PLAY THE KEYS", 0},
    {"SAVE", "SAVE THIS SONG", 0}, {"HOLD SAVE", "KEEP A COPY", 0}, {"ENV", "COMPOSE AGAIN", HP_GEN},
    {"GLO", "NEW TAKE OF PART", HP_TAKE}, {"HOLD SEQ", "EVOLVE ON / OFF", 0}, {"SEQ", "LOOP THE SECTION", 0},
    {"SELECT", "PICK A PART", 0}, {"TAP SEL", "MUTE / UNMUTE PART", 0}, {"PRESETS", "SOUND TYPE", 0}, {"ALGORITHM", "THE SOUND", 0},
    {"WHITE KEYS", "MUTE A PART", 0}, {"SEL + WHITE", "SOLO A PART", 0}, {"BLACK KEYS", "FILL BREAK BUILD", 0},
    {"KNOB2", "TEMPO", 0}, {"KNOB3", "VOICE", 0}, {"KNOB4", "GLIDE, EVOLVE MOOD", 0}, {"FX 5 TIMES", "MORPH THE SONG", 0},
    {"REC", "RECORD", 0}, {"GLO", "REC: ADD / REPLACE", HP_REC}, {"EDIT", "EDIT NOTES", 0},
    {"LFO", "STEPS", 0}, {"FX", "MIX", 0}, {"OCT - / +", "SECTION PAGE", 0}, {"SEL + OCT-", "DROP A PART", 0},
    {"KNOB1", "PICK A PART", 0}, {"HOME", "LIBRARY", 0}};
static const hp_row_t HP_KEYS[] = {
    {"KEYS", "PLAY NOTES", 0}, {"ARP", "KEYS OFF", 0}, {"ENV", "CHORD, FOLLOW", 0}, {"KNOB3", "SCALE", 0},
    {"KNOB4", "ROOT", 0}, {"OCT - / +", "OCTAVE", 0}, {"PLAY", "PLAY / STOP", 0}, {"REC", "RECORD", 0},
    {"PRESETS", "TYPE; IN REC: GRID", 0}, {"SELECT", "PICK A PART", 0}, {"ALGORITHM", "THE SOUND", 0}, {"SAVE", "SAVE THIS SONG", 0},
    {"TAP SEL", "MUTE / UNMUTE PART", 0}, {"GLO", "NEW TAKE OF PART", HP_TAKE}, {"GLO", "REC: ADD / REPLACE", HP_REC},
    {"KNOB2", "TEMPO", 0}, {"HOME", "LIBRARY", 0}};
static const hp_row_t HP_EDIT[] = {
    {"KEYS", "ADD / DROP A NOTE", 0}, {"SELECT", "MOVE THE CURSOR", 0}, {"KNOB1", "GRID", 0}, {"KNOB2", "NOTE LENGTH", 0},
    {"KNOB3", "VELOCITY", 0}, {"OCT - / +", "OCTAVE", 0}, {"FX", "UNDO", 0}, {"HOLD EDIT", "SHIFT, TRANSPOSE", 0},
    {"PRESETS", "SOUND", 0}, {"PLAY", "PLAY / STOP", 0}, {"SAVE", "SAVE THIS SONG", 0}, {"HOME", "BACK", 0}};
static const hp_row_t HP_MIX[] = {
    {"KEYS", "HEAR THE PART", 0}, {"KNOB1-4", "SET THIS PAGE", 0}, {"FX", "NEXT PAGE", 0}, {"SELECT", "NEXT CHANNEL", 0}, {"ADSR PAGE", "SHAPE EACH NOTE", 0},
    {"TAP SEL", "MUTE / UNMUTE PART", 0}, {"PRESETS", "GROOVE (SONG)", 0}, {"SAVE", "SAVE THIS SONG", 0},
    {"HOME", "BACK", 0}};
static const hp_row_t HP_STEPS[] = {
    {"KEYS", "ADD / DROP A NOTE", 0}, {"SELECT", "PICK A STEP", 0}, {"KNOB1", "PICK A PART", 0}, {"KNOB2", "NOTE LENGTH", 0},
    {"KNOB3", "VELOCITY", 0}, {"KNOB4", "LOOP LENGTH", 0}, {"ALGORITHM", "SWING", 0}, {"ENV", "SLIDE", 0},
    {"FX", "UNDO", 0}, {"SEQ", "LOOP THE SECTION", 0}, {"OCT - / +", "OCTAVE", 0}, {"PRESETS", "SOUND", 0},
    {"HOME", "BACK", 0}};
static uint32_t hp_t, hp_on, hp_pg, hp_draw;    /* HOME pressed at (| 1), the help shown, its page, to draw */
static uint32_t help_rows(ui_help_t *out, const char **title)
{
    static const struct { const hp_row_t *r; uint32_t n; const char *t; } T[] = {
        {HP_LIBRARY, sizeof HP_LIBRARY / sizeof *HP_LIBRARY, "LIBRARY"}, {HP_PLAYER, sizeof HP_PLAYER / sizeof *HP_PLAYER, "PLAYER"},
        {HP_EDIT, sizeof HP_EDIT / sizeof *HP_EDIT, "EDIT"}, {HP_MIX, sizeof HP_MIX / sizeof *HP_MIX, "MIX"},
        {HP_STEPS, sizeof HP_STEPS / sizeof *HP_STEPS, "STEPS"}, {HP_NEWSONG, sizeof HP_NEWSONG / sizeof *HP_NEWSONG, "NEW SONG"},
        {HP_KEYS, sizeof HP_KEYS / sizeof *HP_KEYS, "KEYS"}};
    uint32_t s = scr == 1u && lk.on ? 6u : scr < 6u ? scr : 0u, i, n = 0;
    for (i = 0; i < T[s].n; i++) {
        uint8_t w = T[s].r[i].when;
        if ((w == HP_GEN && !gen_made) || (w == HP_REC && !rc.mode) || (w == HP_TAKE && rc.mode)) continue;
        out[n].ctl = T[s].r[i].ctl; out[n].what = T[s].r[i].what; n++;
    }
    *title = T[s].t;
    return n;
}
static void help_poll(uint32_t *pressed, uint32_t rel, uint32_t *keys)
{
    if (*pressed & 1u << BTN_HOME) { hp_t = fm1_ms | 1u; *pressed &= ~(1u << BTN_HOME); }
    if (hp_t) {
        if ((rel & 1u << BTN_HOME) || !(fm1_in.buttons >> BTN_HOME & 1u)) {   /* let go: a tap is HOME, a hold closes */
            if (hp_on) dirty = D_ALL;
            else *pressed |= 1u << BTN_HOME;
            hp_t = hp_on = 0;
        } else if (!hp_on && fm1_ms - (hp_t & ~1u) >= HELP_MS) { hp_on = hp_draw = 1; hp_pg = 0; }
    }
    if (hp_on) {                                /* the help takes every control but SELECT (its pages) */
        static const uint8_t ENCS[6] = {ENC_ALGORITHM, ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4, ENC_PRESETS};
        ui_help_t r[32];
        const char *t;
        int32_t d = fm1_enc_take(ENC_SELECT), k;
        uint32_t pages = (help_rows(r, &t) + HELP_ROWS - 1u) / HELP_ROWS;
        for (k = 0; k < 6; k++) (void)fm1_enc_take(ENCS[k]);
        if (d && pages > 1u) { hp_pg = (uint32_t)(((int32_t)hp_pg + d) % (int32_t)pages + (int32_t)pages) % pages; hp_draw = 1; }
        *pressed = 0;
        *keys = 0;
    }
}
static void help_show(void)
{
    ui_help_t r[32];
    const char *t;
    uint32_t n = help_rows(r, &t);
    ui_help(t, r, n, hp_pg);
}

/* A standalone tap acts on release. A chord, knob turn or hold uses SEL as a modifier. */
static void part_mute_tap(uint32_t pressed, uint32_t released, uint32_t keys)
{
    static uint32_t down;
    const uint32_t button = 1u << BTN_SEL;
    if (hp_t || (scr != 1u && scr != 3u) || add_on || rm_ask || ag_ask ||
        sel >= pl_v.nch || keys || ((pressed | fm1_in.buttons) & ~button) || fm1_enc_any()) {
        down = 0;
        return;
    }
    if (pressed & button) down = fm1_ms | 1u;
    if (down && (released & button)) {
        if (fm1_ms - (down & ~1u) < 300u) part_mute_toggle(sel, 0);
        down = 0;
    }
}

static void app_main(void)
{
    uint32_t last_pos = 0xFFFFFFFFu, last_beat = 0xFFFFFFFFu, was_playing = 0, held = 0, last_sect = 0;
    const char *pfb = 0;
    synth_init();
    lib_mount();
    if (blob_load(0, &prefs, sizeof prefs) || prefs.magic != PREF_MAGIC) prefs_reset();
    fxprefs_load();                             /* (US-89: an FXP1 blob made over) */
    envprefs_load();                            /* (US-101) */
    mix_states_load();
    if (blob_load(3, &devprefs, sizeof devprefs)) devprefs_reset();
    devprefs_check();
    player_midi(devprefs.midi_out);             /* (US-69) MIDI OUT as last set */
    set_load();
    ui_splash(APP_VER);
    for (;;) {
        uint32_t rel, pressed, keys, playing;
        const char *rc_left;
        platform_poll();
        player_stream();                        /* (US-48) a streamed piece's windows, ahead of the interrupt */
        midi_in(1);
        playing = (uint32_t)player_playing();
        if (player_late() != late_seen) {       /* (US-48) notes that waited for the stream */
            static char lb[24];
            late_seen = player_late();
            if (late_seen) { ui_fmt(lb, sizeof lb, "STREAM LATE %u", late_seen); set_status(lb); }
        }
#ifdef UX_MAX
        {                                       /* a frame from the MIDI jack: the same transfer as USB */
            const uint8_t *sp;
            uint32_t sn;
            if (uart_sysex_get(&sp, &sn)) { splash_on = 0; xfer_frame(sp, sn, fm1_ms, (int)playing); uart_sysex_done(); }
        }
#endif
        lv_poll(playing);
        if (playing) set_poll();
        mo_poll();
        pressed = fm1_input_edges(&rel);
        keys = fm1_input_note_edges() | (fm1_in.notes & ~held);   /* (also a press shorter than a pass) */
        held = fm1_in.notes;
        help_poll(&pressed, rel, &keys);        /* (US-85) HOME held: the help page; HOME itself when let go */
        part_mute_tap(pressed, rel, keys);
        if (splash_on) {                        /* 1.2 s, or until a button, a key, a knob or a transfer (before a screen takes them) */
            if (fm1_ms >= SPLASH_MS || pressed || keys || fm1_enc_any()) splash_on = 0;
        }
        rc_left = 0;
        if (scr == 1u && rc.mode && (pressed & (1u << BTN_HOME | 1u << BTN_EDIT | 1u << BTN_LFO | 1u << BTN_FX))) {
            rc_end(play_buf, ED_OK);            /* leaving the PLAYER ends a pass: what it kept shows on the next screen */
            rc_left = rc.msg;                   /* (HOME: that press only ends it, as REC would; the next asks about edits) */
            pressed &= ~(1u << BTN_HOME);
        }
        if (scr == 1u && rm_ask && (pressed & ~(1u << BTN_PLAY))) {   /* a removal asked: any button but PLAY keeps it */
            static char kb[40];
            ui_fmt(kb, sizeof kb, "KEPT CH %u", rm_ask);
            set_status(kb);
            rm_ask = 0;
            pressed = 0;
        }
        if (scr == 1u && ag_ask && (pressed & ~(1u << BTN_ENV))) {   /* (US-67) AGAIN asked: any other button keeps the
                                                 * piece, and does nothing else */
            set_status("KEPT THIS SONG");
            ag_ask = 0;
            pressed = 0;
        }
        rc_sync();
        if (scr == 0) {
            library_input(pressed, keys);
        } else if (scr == 5u) {
            newsong_input(pressed, keys);
        } else {
            if (scr == 2) {
                if (pressed & 1u << BTN_HOME) { scr = 1; dirty = D_ALL; tl_on = 0; edit_tools_end(); }
                else edit_input(pressed, keys);
            } else if (scr == 3) {
                if (pressed & (1u << BTN_HOME | 1u << BTN_LFO)) { scr = 1; dirty = D_ALL; lk_keys_off(); }   /* (US-89: FX
                                                 * turns the page; US-105: no note left sounding) */
                else {
                    fx_input(pressed, keys);
                    if (pressed & 1u << BTN_SAVE) save_all();
                }
            } else if (scr == 4) {
                if (pressed & (1u << BTN_HOME | 1u << BTN_LFO)) { scr = 1; dirty = D_ALL; }
                else steps_input(pressed, keys);
            } else if (pressed & 1u << BTN_HOME) {
                lk_keys_off();                  /* (only the PLAYER plays the keys) */
                if ((edited || fx_dirty || lv_unsaved) && !discard) { discard = 1; set_status("UNSAVED \xC2\xB7 HOME AGAIN: DROP IT"); }
                else {
                    player_stop();
                    while (player_playing()) platform_poll();
                    lk_midi_off();
                    gen_made = ag_ask = add_on = 0;      /* (US-67: back in the PLAYER only through a piece opened or composed) */
                    rg_cancel();
                    scr = 0;
                    lib_msg = 0;
                    dirty = D_ALL;
                }
            } else {
                player_input(pressed, keys);
            }
        }
        if (rc_left) set_status(rc_left);       /* (over what the screen it went to says) */
        rc_poll(play_buf);
        rc_sync();
        if (was_playing && !playing && set_on) {   /* (US-46) a stop ends the set: played out, or stopped */
            uint32_t done = set_at + 1u >= setl.n && set_take == SET_NONE;
            set_on = 0; set_take = SET_NONE; pl_loop = 1; long_nx_len = 0;
            if (done && !lv_unsaved) { set_status("SET DONE"); was_playing = 0; }
        }
        ev_poll();                              /* (US-87) EVOLVE: a move at the bar line; STOP gives the song back */
        if (was_playing && !playing) pf_reset();   /* (US-83) a stop: the pads off, the key back to 0 */
        player_pads((scr == 1u && !lk.on && playing ? pf_held() : 0u) | (ev_run && playing ? ev_pads : 0u));   /* (US-87: REMIX's BUILD) */
        if (status_n != pf_sn) { pf_sn = status_n; pf_st = fm1_ms; }   /* (US-83) the black keys shown on a playing piece */
        /* (US-111, the user: the footer only for news: no BLACK / ENV AGAIN hints there; HOLD HOME lists the keys) */
        if (was_playing && !playing) {
            if (lv_unsaved) save_all();
            else if (scr) set_status("STOPPED");
        }
        if (cut_msg && !playing) { set_status(cut_msg); cut_msg = 0; }   /* (US-64) why it stopped, over STOPPED */
        was_playing = playing;
        xfer_poll(fm1_ms, (int)playing);        /* (after the stop's own save: a piece staged meanwhile ends up newest) */
        if (xf_changed) {
            xf_changed = 0;
            if (cur >= lib_count()) cur = lib_count() ? lib_count() - 1u : 0u;
            if (del_ask != SET_NONE && !scr) { del_ask = SET_NONE; lib_msg = 0; dirty |= D_FOOT; }   /* (US-52: the
                                                 * list moved under the question: asked again) */
            dirty |= scr ? 0u : D_LIST;
        }
        if (scr == 1u && (player_section() | player_queued() << 8) != last_sect) {   /* a section began, or was queued */
            last_sect = player_section() | player_queued() << 8;
            dirty |= D_SECT;
        }
        if (scr == 4u) {                        /* STEPS: the selected channel's playing step */
            uint32_t ps = playing ? player_local(sel) / ST_TICKS + 1u : 0u;
            if (ps != st_play) { st_play = ps; dirty |= D_POS; }
        }
        if (rg_big && (int32_t)(fm1_ms - rg_big) >= 0) { rg_big = 0; dirty |= D_POS; }   /* (US-71) said long enough */
        if (br_big && (int32_t)(fm1_ms - br_big) >= 0) { br_big = 0; dirty |= D_FOOT; }   /* (US-72) the knob bar again */
        if (scr && playing) {
            uint32_t pos = player_pos(), beat = pos / PIECE_PPQ;
            if (beat != last_beat) { last_beat = beat; last_pos = pos; dirty |= D_POS; }
        } else if (scr && last_pos != player_pos()) {
            last_pos = player_pos(); last_beat = last_pos / PIECE_PPQ; dirty |= D_POS;
        }
        {                                       /* SEL held or let go in PLAYER: the knob bar shows the macros, or not */
            static uint32_t sel_was;
            uint32_t sh = fm1_in.buttons >> BTN_SEL & 1u;
            if (scr == 1u && sh != sel_was) dirty |= D_FOOT;
            sel_was = sh;
        }
        if (scr == 1u) {                        /* (US-108) the parts heard now: lit 120 ms from a note's start, or while held */
            static uint16_t act_until[PIECE_MAX_CH];
            uint32_t hit = synth_activity(), act = 0, k;
            for (k = 0; k < PIECE_MAX_CH; k++) {
                if (hit >> k & 1u) act_until[k] = (uint16_t)(fm1_ms + 120u);
                if ((int16_t)(act_until[k] - (uint16_t)fm1_ms) > 0) act |= 1u << k;
            }
            if (act != act_shown) { act_shown = act; dirty |= D_ACT; }
            {                                   /* (US-109) the lanes move: every 60 ms while it plays (~5 px a step at 120 BPM) */
                static uint32_t lane_ms;
                if (playing && fm1_ms - lane_ms >= 60u) { lane_ms = fm1_ms; dirty |= D_LANE; }
            }
        }
        fl_poll();                              /* (US-84) KEYS FOLLOW: the chord sounding */
        pfb = scr == 1u ? pf_big(playing) : 0;  /* (US-83) the pads / the key, large while they last */
        if (!pfb && scr == 1u && lk.on && lk.follow && fl_txt[0]) pfb = fl_txt;   /* (US-84) `FOLLOW · Am7`, large */
        if (hp_on) {                            /* (US-85) the help over the screen: drawn once a page; the screen's own
                                                 * redraws wait, and it is drawn whole when HOME is let go */
            if (hp_draw && !splash_on) { idle_ok = 1; help_show(); idle_ok = 0; hp_draw = 0; }
        } else if (dirty && !splash_on) {
            idle_ok = 1;
            if (scr == 0) UI_TIMED("LIBRARY", ui_library(dirty, cur, &top, lib_msg));   /* (US-68: host mode times it) */
            else if (scr == 5u) {
                ns.status = status;
                ns.ic = ic.mode; ns.ic_bar = ic.beat; ns.big = ic.big != 0;   /* (US-82: your idea) */
                ns.cap = &ic_got; ns.idea = idea.n ? &idea : 0; ns.idea_line = ic.line;
                ui_newsong(dirty, &ns);
            }
            else if (scr == 2) {
                piece_note_t cn[16];
                uint32_t n = cell_notes(cn);
                ui_edit_t e = {status, play_buf, sel, role[sel], ed_tick, GRID[ed_gi], ed_gi, ed_low(),
                               n ? cn[0].dur : ed_len, n ? cn[0].vel : ed_vel, n, n ? cn[0].pitch : 0, edited};
                ui_edit(dirty, &e);
            } else if (scr == 4) {
                piece_note_t cn[ST_CHORD];
                uint32_t at[PIECE_MAX_CH], ch, n = steps_cell(play_buf, sel, st_base + st_step * ST_TICKS, cn);
                for (ch = 0; ch < PIECE_MAX_CH; ch++) at[ch] = playing ? player_local(ch) : 0xFFFFFFFFu;
                ui_steps_t u = {status, play_buf, role, at, cn, sel, st_base, st_step, n,
                                n ? (cn[0].dur + ST_TICKS - 1u) / ST_TICKS : st_len, n ? cn[0].vel : st_vel, edited};
                ui_steps(dirty, &u);
            } else if (scr == 3) {
                static char sv[5][8];           /* (US-91) the SONG page: DENSITY CHORDS ENERGY SWING, GROOVE */
                uint8_t ev4[4];                 /* (US-101) the ENVELOPE page, as heard */
                for (uint32_t ek = 0; ek < 4u; ek++) ev4[ek] = (uint8_t)env_at(sel, ek);
                uint32_t nc = gen_made ? gen_morph_nchords(&gen_o) : 1u;
                ui_fx_t f = {status, sel, role[sel], snd[sel], fxpage, fxv[sel], long_id != LONG_NONE ? long_mix[sel][0] : ch_rec(sel)[PIECE_CH_VOL],
                             long_id != LONG_NONE ? long_mix[sel][1] : ch_rec(sel)[PIECE_CH_PAN], pl_v.nch, role,
                             {sv[0], sv[1], sv[2], sv[3], sv[4]},
                             {gen_made ? (int32_t)mo_d * 250 : 0, nc > 1u ? (int32_t)(mo_c * 1000u / (nc - 1u)) : 0, mac_e * 20, (int32_t)mac_s * 10},
                             gen_made, ev4, !env_own(snd[sel])};
                if (gen_made) {
                    ui_fmt(sv[0], 8, "%u/5", mo_d + 1u); ui_fmt(sv[1], 8, "%u/%u", mo_c + 1u, nc);
                    ui_fmt(sv[4], 8, "%u/%u", mo_g + 1u, GEN_MORPH_GROOVES);
                } else { ui_fmt(sv[0], 8, "-"); ui_fmt(sv[1], 8, "-"); ui_fmt(sv[4], 8, "-"); }
                ui_fmt(sv[2], 8, "%s%u", mac_e > 0 ? "+" : mac_e < 0 ? "-" : "", (uint32_t)(mac_e < 0 ? -mac_e : mac_e));
                ui_fmt(sv[3], 8, "%u", mac_s);
                ui_fx(dirty, &f);
            } else {
                char k1[8] = "", k2[8] = "", k3[8], k4[8];
                const char *k1l = 0, *k2l = 0, *k3l = "VOICE", *k4l = "GLIDE";
                if (lk.on) {                    /* KEYS: KNOB3 the scale, KNOB4 the root */
                    k3l = "SCALE"; k4l = "ROOT";
                    ui_fmt(k3, sizeof k3, "%s", lk_scale() == LK_CHROMATIC ? "CHROMA" : LK_SCALE_NAME[lk_scale()]);   /* (US-109:
                                                 * whole in its cell; the footer says CHROMATIC) */
                    ui_fmt(k4, sizeof k4, "%s", LK_ROOT_NAME[lk.t.p[P_ROOT]]);
                } else if (fm1_in.buttons >> BTN_SEL & 1u) {   /* SEL held: the macros (US-45) */
                    k3l = "ENERGY"; k4l = "SWING";
                    ui_fmt(k3, sizeof k3, "%s%u", mac_e > 0 ? "+" : mac_e < 0 ? "-" : "", (uint32_t)(mac_e < 0 ? -mac_e : mac_e));
                    ui_fmt(k4, sizeof k4, "%u", (uint32_t)mac_s);
                    if (gen_made) {             /* (US-78) a piece composed here: KNOB1 / KNOB2 morph it */
                        k1l = "DENSITY"; k2l = "CHORDS";
                        ui_fmt(k1, sizeof k1, "%u/5", mo_d + 1u);
                        ui_fmt(k2, sizeof k2, "%u/%u", mo_c + 1u, gen_morph_nchords(&gen_o));
                    }
                } else {
                    ui_fmt(k3, sizeof k3, "%s", VM_NAME[piece_mode(play_buf, sel)]);
                    ui_fmt(k4, sizeof k4, "%u", (uint32_t)ch_rec(sel)[PIECE_CH_GLIDE]);
                    if (ev_on) { k4l = "STYLE"; ui_fmt(k4, sizeof k4, "%s", ev_pers_name(ev_pk)); }   /* (US-87) */
                }
                if (add_on && !k1l) { k1l = "NEW PART"; ui_fmt(k1, sizeof k1, "+"); }   /* (US-85) */
                ui_evo_t eu;                    /* (US-88) EVOLVE's thinking */
                if (ev_run) {
                    ev_view_t vw;
                    uint32_t age = fm1_ms - ev_card, on = ev_card && !ev_prep && age < EV_CARD_MS, nk, nc;
                    ev_view(&ev, &vw);
                    nk = ev_prep ? vw.last_kind : vw.next_kind; nc = ev_prep ? vw.last_ch : vw.next_ch;   /* (prepared: that one) */
                    eu.pers = vw.pers; eu.chapter = vw.chapter;
                    eu.card = on ? vw.last : 0;
                    eu.next = ev_prep ? vw.last_part : vw.next_part;
                    eu.bars = ev_bars_left();
                    eu.card_c = vw.last_kind == EK_CHAPTER || vw.last_ch >= pl_v.nch ? C_ACC : role_c(role[vw.last_ch]);
                    eu.next_c = nk == EK_CHAPTER || nk == EK_LIFT || nc >= pl_v.nch ? C_ACC : role_c(role[nc]);
                    eu.ch = on ? ev_mv.ch : PIECE_MAX_CH;
                    eu.pulse = !on ? 0u : age < 500u ? 2u : age < 1200u ? 1u : 0u;
                    eu.osnd = on ? ev_osnd : 255u; eu.nsnd = ev_mv.snd;
                }
                const char *say = status;       /* (US-111: no hints added: the footer only for news) */
                if (!rc.mode) {                 /* (US-110) the top line gone: what just happened flashes here */
                    static const char *ev_said;
                    static uint32_t ev_said_at, sec_was = PL_NONE, sec_at;
                    static char sec_b[24];
                    uint32_t sc = player_section();
                    static uint32_t mode_was = 99u, mode_at;   /* PLAY / LOOP / SONG / EVOLVE: flashes when it changes */
                    uint32_t md = !player_playing() ? 4u : ev_run ? 3u : gen_made ? pl_loop ? 1u : gen_form ? 2u : 0u : 0u;
                    static const char *const MODE[5] = {"PLAY", "LOOP", "SONG", "EVOLVE", "STOP"};
                    if (md != mode_was) {
#ifdef DINGHY_HOST
                        printf("%6u ms  MODE %s\n", fm1_ms, MODE[md]);
#endif
                        if (mode_was != 99u && md != 4u && mode_was != 4u) mode_at = fm1_ms | 1u;   /* (not as it opens, starts or stops) */
                        mode_was = md;
                    }
                    if (mode_at && (int32_t)(fm1_ms - mode_at) >= (int32_t)EV_CARD_MS) mode_at = 0;
                    if (sc != sec_was) {        /* a new section: "SECTION 2 VERSE" for EV_CARD_MS */
                        char sn[PIECE_SNAME + 1];
                        uint32_t sec_prev = sec_was;
                        sec_was = sc;
#ifdef DINGHY_HOST
                        if (sc != PL_NONE && sc < pl_v.nsect) { piece_sect_name(&pl_v, sc, sn); printf("%6u ms  SECTION %u %s\n", fm1_ms, sc + 1u, sn); }
#endif
                        if (sc != PL_NONE && sc < pl_v.nsect && pl_v.nsect > 1u && player_playing() && sec_prev != PL_NONE) {   /* (not the first, as it opens) */
                            piece_sect_name(&pl_v, sc, sn);
                            ui_fmt(sec_b, sizeof sec_b, "SECTION %u %s", sc + 1u, sn);
                            sec_at = fm1_ms | 1u;
                        }
                    }
                    if (sec_at && (int32_t)(fm1_ms - sec_at) >= (int32_t)EV_CARD_MS) sec_at = 0;
                    if (title_at && (int32_t)(fm1_ms - title_at) >= (int32_t)EV_CARD_MS) title_at = 0;
                    {                           /* the newest wins: a line set after a flash keeps the footer
                                                 * (SAVED, NEW BASS FROM BAR 1) till something newer happens */
                        int plain = pf_plain(status);
#define PF_NEWER(t) (plain || (int32_t)((t) - pf_st) > 0)
                        static uint32_t pfb_h, pfb_at;   /* (when what you play last changed its words) */
                        uint32_t ph = 0;
                        const char *q2;
                        for (q2 = pfb ? pfb : ""; *q2; q2++) ph = ph * 31u + (uint8_t)*q2;
                        if (ph != pfb_h) { pfb_h = ph; pfb_at = fm1_ms; }
                        if (pfb && (plain || (int32_t)(pfb_at - pf_st) > 0 || ((int32_t)(pfb_at - pf_st) > -300 && fm1_ms - pf_st >= 500u)))
                            say = pfb;          /* (what you play, as you play it: BUILD 2/4, KEY +1 C# MAJ, FOLLOW;
                                                 * a line set with it has half a second first; one set after it stays) */
                        else if (rg_big && plain) say = rg_msg;
                        else if (ev_run && eu.card && PF_NEWER(ev_card)) say = eu.card;   /* (the user's ask: the move) */
                        else if (sec_at && !gen_made && PF_NEWER(sec_at)) say = sec_b;   /* (a pushed piece's named
                                                 * sections, NEXT VERSE1 then VERSE1; a song composed here says its own) */
                        else if (!plain) {}     /* (a line to act on keeps the footer from the flashes below) */
                        else if (mode_at) say = MODE[mode_was];   /* (SEQ: LOOP, SONG, EVOLVE) */
                        else if (title_at && title[0] && status != ns_msg) {   /* (just opened:
                                                 * its name; a song composed here says more on its own line) */
                            static char tb[PIECE_NAME + 16];
                            ui_fmt(tb, sizeof tb, long_id != LONG_NONE ? "%s \xC2\xB7 PLAY ONLY" : "%s", title);
                            say = tb;
                        }

#undef PF_NEWER
                    }
                    {                           /* (a new move or section: the same buffer, a new time) */
                        uint32_t at = mode_at && say == MODE[mode_was] ? mode_at : say == sec_b ? sec_at : ev_run && say == eu.card ? ev_card : title_at && say != status && say != pfb && say != rg_msg ? title_at : 0u;
                        static uint32_t said_h;     /* (BUILD 1/4 -> 2/4: the same buffer, new words) */
                        uint32_t h = 2166136261u;
                        const char *q;
                        for (q = say; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
                        if (say != ev_said || at != ev_said_at || h != said_h) { ev_said = say; ev_said_at = at; said_h = h; dirty |= D_FOOT; }
                    }
                }
                ui_player_t p = {title, say, pl_v.nch, sel, mute, solo, tempo_x10, player_pos(), role, snd,
                                 &pl_v, player_section(), player_queued(), sloop, rc.mode, player_playing(), k3l, k3, k4l, k4,
                                 long_id != LONG_NONE ? "PLAY ONLY" : 0, gen_made && !lk.on ? "ENV AGAIN" : 0,
                                 ev_run ? 3u : gen_made ? pl_loop ? 1u : gen_form ? 2u : 0u : 0u, pfb ? pfb : rg_big ? rg_msg : 0, br_big ? br_cat : 0,
                                 k1l, k1, k2l, k2, ev_run ? &eu : 0, add_on, act_shown};
                for (uint32_t lk2 = 0; lk2 < PIECE_MAX_CH; lk2++) p.local[lk2] = player_local(lk2);   /* (US-109) the lanes */
                ui_player(dirty, &p);
            }
            idle_ok = 0;
            dirty = 0;
        }
    }
}
