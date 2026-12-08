"""US-83: perform a song live (host mode). PLAYER, KEYS off: the black keys below the section keys play any piece live,
never written to it: F#3 FILL, G#3 BREAK, A#3 BUILD (held: from the next 1/16; let go: off at the next bar line, BUILD
ends in the DROP), C#4 / D#4 the key -1 / +1 (at the next bar line, -6..+6, kits never moved). Said large where the
position is (`FILL`, `BREAK`, `BUILD 2/4`, `DROP!`, `KEY +1  C# MAJ`); a stop clears it all. EDIT opens at the
channel's notes. MIDI out (US-69) shows what plays: part N on channel N, the drums on 10. song_lift itself:
tests/song_test.c (83.7)."""
import re
from conftest import UI, LEFT, wav_frames, APP
from test_ui import at, shot, piece, rms
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import seeds
from test_song import case_of, KEYS as NOTE
from fm1c.piece import Piece, Channel, Note, encode, decode

BTN = {"OCT-": 0, "OCT+": 1, "SEL": 3, "EDIT": 6, "HOME": 8, "SAVE": 9, "ARP": 10, "SEQ": 11, "PLAY": 12, "REC": 13}
ENC = {"STYLE": 0, "SELECT": 0, "KNOB1": 2, "KNOB2": 3, "KNOB3": 4}
FILL, BREAK, BUILD, KDN, KUP = 1 << 1, 1 << 3, 1 << 5, 1 << 8, 1 << 10      # F#3 G#3 A#3 C#4 D#4: fm1_in.notes bits
# MIDI OUT on in LIBRARY (REC), NEW SONG (SAVE), PLAY composes POP (the first style: a fresh flash) at 300 ms
POP = [(0, f"btn {BTN['REC']}"), (100, f"btn {BTN['SAVE']}"), (200, "btn 11"), (300, f"btn {BTN['PLAY']}")]
HINT = "BLACK: FILL BREAK BUILD KEY-+"


def hold(ms, keys, until):
    return [(ms, f"keys {keys}"), (until, "keys 0")]


def midi(log):
    """[(ms, status, d1, d2)]: MIDI out as host mode logs it"""
    return [(int(m[1]), int(m[2], 16), int(m[3]), int(m[4]))
            for m in re.finditer(r"^ *(\d+) ms  MIDI out ([0-9A-F]{2}) (\d+) (\d+) @\d+$", log, re.M)]


def ons(log, ch, a=0, b=10 ** 9):
    """note-ons on MIDI channel ch (0-based: drums 9) in [a, b): [(ms, pitch, vel)]"""
    return [(t, p, v) for t, s, p, v in midi(log) if s == 0x90 | ch and v and a <= t < b]


def clock(log):
    """(the ms the piece started: MIDI start FA, one bar in ms) from the composed song's tempo in the footer"""
    t0 = [t for t, s, _, _ in midi(log) if s == 0xFA][0]
    bpm = int(re.search(r"(\d+) BPM \d+ BARS", log)[1])
    return t0, 240000 / bpm


def big(log, a, b=10 ** 9):
    return Said(t for y, t in at(log, a, b) if y == UI.FOOT)   # (US-110: said on the footer, the top line gone)


class Said(list):
    """footer lines: `"DENSITY 5/5" in said` when a line says it, alone or leading (`DENSITY 5/5 PLAYING`)"""
    def __contains__(self, s):
        return any(t == s or t.startswith(s + " ") for t in self)


def foot(log, a, b=10 ** 9):
    return [t for y, t in at(log, a, b) if y == UI.FOOT]


def level(name, a_ms, b_ms):
    return rms(wav_frames(APP / f"build/host/{name}.wav"), a_ms / 1000, b_ms / 1000)


def test_83_1_build_held_two_bars_rolls_faster_then_drop_crash_and_a_louder_downbeat(tmp_path):
    steps = POP + hold(4700, BUILD, 8800) + [(12000, "shot")]
    log, t0 = run(tmp_path, "pf1", steps, 13000)
    s, bar = clock(log)
    b1 = s + bar * ((t0 + 4700 - s) // bar + 1)                    # the bar line after the press
    st = ons(log, 9, t0 + 4700, b1 + 3 * bar)
    snares = [t for t, p, v in st if p == 38]
    assert "BUILD 1/4" in big(log, t0 + 4700, t0 + 4900) and "BUILD 2/4" in big(log, b1 - 30, b1 + 200)
    assert "BUILD 3/4" in big(log, b1 + bar - 30, b1 + bar + 200)
    first = [t for t in snares if t < b1]
    assert first and all(abs(t - s - round((t - s) / (bar / 4)) * bar / 4) < 15 for t in first)       # 1/4s
    in2 = [t for t in snares if b1 - 25 <= t < b1 + bar - 25]
    assert len(in2) == 8 and len([t for t in snares if b1 + bar - 25 <= t < b1 + 2 * bar - 25]) == 16   # 1/8, 1/16
    vel = [v for t, p, v in st if p == 38 and t < b1 + 2 * bar - 25]
    assert vel == sorted(vel) and vel[0] < vel[-1]                                                  # rising
    drop = b1 + 2 * bar                                            # let go in bar 3: the DROP at its end
    assert not [p for t, p, v in st if p in (35, 36) and t0 + 4800 < t < drop - 20]                   # no kick
    assert [p for t, p, v in ons(log, 9, drop - 20, drop + 20) if p == 49], "a crash on the drop"
    assert "DROP!" in big(log, drop - 30, drop + 200) and not [t for t in big(log, drop + bar / 4 + 80, drop + bar / 2) if t == "DROP!"]
    assert level("pf1", b1 + bar, b1 + 2 * bar) > 1.1 * level("pf1", t0 + 4800, b1)                    # it rises
    assert level("pf1", drop, drop + bar / 4) > 1.1 * level("pf1", t0 + 4800, b1)                      # a louder downbeat
    acc = [v for t, p, v in ons(log, 1, drop, drop + bar - 20)]
    plain = [v for t, p, v in ons(log, 1, drop + bar + 20, drop + 2 * bar)]
    assert acc and plain and max(acc) > max(plain)                                                  # +energy for a bar
    assert HINT not in foot(log, t0 + 300, t0 + 6000)              # (US-111: no hint; HOLD HOME lists the keys)
    assert "ENV AGAIN" not in foot(log, t0 + 4300, t0 + 4500)


def test_83_2_fill_rolls_into_a_crash_break_leaves_drums_and_bass_mutes_come_back(tmp_path):
    log, t0 = run(tmp_path, "pf2", POP + hold(2500, FILL, 3900) + [(5000, f"keys {1 << 6}"), (5050, "keys 0")]
                  + hold(7000, BREAK, 9000), 12000)             # (B3: channel 4, the lead, muted before the BREAK)
    s, bar = clock(log)
    f1 = s + bar * ((t0 + 3900 - s) // bar + 1)                    # the bar line after FILL is let go
    roll = ons(log, 9, t0 + 2550, f1 - 10)
    assert {p for t, p, v in roll} >= {38, 50, 48} and not {p for t, p, v in roll} & {42, 44, 46}       # snare, toms; no hats
    assert [p for t, p, v in ons(log, 9, f1 - 15, f1 + 15) if p == 49], "a crash on the downbeat"
    assert "FILL" in big(log, t0 + 2500, t0 + 2800)
    b0 = t0 + 7000 + bar / 16                                      # (the 1/16 after the press, at the latest)
    b1 = s + bar * ((t0 + 9000 - s) // bar + 1)
    assert "BREAK" in big(log, t0 + 7000, t0 + 7200)
    assert not ons(log, 2, b0 + 20, b1 - 20) and not ons(log, 3, b0 + 20, b1 - 20)       # chords, lead silent
    assert ons(log, 1, b0 + 20, b1 - 20)                                                 # the bass plays
    assert {p for t, p, v in ons(log, 9, b0 + 20, b1 - 20)} <= {35, 36, 42, 44, 46}       # kick + hats
    assert ons(log, 2, b1 + 20, b1 + 2 * bar)                                            # chords back
    assert not ons(log, 3, b1 + 20, b1 + 2 * bar)                                        # the lead stays muted, as set
    r0, h = UI.row(3)                                                                    # (the 4th row: the lead)
    strips = [t for y, t in at(log, t0 + 5000, t0 + 12000) if r0 <= y < r0 + h and t == "MUTED"]   # (its lane says MUTED)
    assert strips, "the lead's MUTED kept"


def test_83_3_key_up_from_the_next_bar_drums_never_clamps_at_six_stop_resets(tmp_path):
    ups = [x for i in range(7) for x in ((3000 + 40 * i, f"keys {KUP}"), (3020 + 40 * i, "keys 0"))]
    tail = [(9000, f"btn {BTN['PLAY']}"), (9200, f"btn {BTN['PLAY']}")]
    steps = POP + [(1000, f"keys {KUP}"), (1050, "keys 0")] + ups + tail + [(9500, f"keys {KDN}"), (9550, "keys 0")]
    log, t0 = run(tmp_path, "pf3", steps, 13000)
    ref, r0 = run(tmp_path, "pf3ref", POP + tail, 13000)
    s, bar = clock(log)
    k1 = s + bar * ((t0 + 1000 - s) // bar + 1)                    # the bar line after +1
    k6 = s + bar * ((t0 + 3300 - s) // bar + 1)                    # after +6 (7 presses)
    assert "KEY +1  C# MAJ" in big(log, t0 + 1000, t0 + 2300) and "KEY CHANGES AT THE NEXT BAR" in foot(log, t0 + 1000, t0 + 1100)   # (US-110: one footer: the line its second, then the key)
    assert "KEY +1  C# MAJ" not in big(log, t0 + 2100, t0 + 2400)                       # 1 s
    assert "KEY +6 IS THE HIGHEST" in foot(log, t0 + 3200, t0 + 3400)   # (US-110: one footer: the newest line, at +6)

    def moved(a, b, by):
        got = {ch: [(t - t0, p) for t, p, v in ons(log, ch, t0 + a, t0 + b)] for ch in (1, 2, 3, 9)}
        want = {ch: [(t - r0, p + (0 if ch == 9 else by)) for t, p, v in ons(ref, ch, r0 + a, r0 + b)] for ch in (1, 2, 3, 9)}
        return got == want and sum(len(v) for v in got.values()) > 4
    assert moved(0, k1 - t0 - 25, 0)                                # before the bar line: as composed
    assert moved(k1 - t0 + 25, k1 - t0 + bar - 25, 1)               # then +1, the drums as they were
    assert moved(k6 - t0 + 25, k6 - t0 + bar - 25, 6)               # +6, never +7
    assert moved(9300, 9200 + bar - 40, 0)                          # STOP, PLAY: the key back to 0
    assert "KEY -1  B MAJ" in big(log, t0 + 9500, t0 + 10200)                            # from 0 again (US-110: after the line's half second)


def test_83_4_hostile_all_five_mashed_then_stop_everything_as_before(tmp_path):
    mash = []
    for i in range(40):
        mash += [(2000 + 70 * i, f"keys {[FILL, BREAK, BUILD, KDN, KUP, 0b10100101010, FILL | BUILD][i % 7]}")]
    mash += [(4900, "keys 0")]
    steps = POP + [(600, f"keys {1 << 7}"), (650, "keys 0")] + mash + [(5200, f"btn {BTN['PLAY']}"), (5600, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "pf4", steps, 5600 + 5000)              # (D4: channel 6 does not exist: nothing)
    ref, r0 = run(tmp_path, "pf4ref", POP + [(600, f"keys {1 << 7}"), (650, "keys 0"), (5200, f"btn {BTN['PLAY']}"),
                                             (5600, f"btn {BTN['PLAY']}")], 5600 + 5000)
    s = [t for t, st, _, _ in midi(log) if st == 0xFA and t > t0 + 5300][0] - t0
    sr = [t for t, st, _, _ in midi(ref) if st == 0xFA and t > r0 + 5300][0] - r0
    got = [(t - t0 - s, st, a, b) for t, st, a, b in midi(log) if t >= t0 + s]
    want = [(t - r0 - sr, st, a, b) for t, st, a, b in midi(ref) if t >= r0 + sr]
    assert got and got == want                                       # after STOP + PLAY: note for note, the key 0
    assert not [t for t in big(log, t0 + 5300) if t in ("FILL", "BREAK", "DROP!") or t.startswith(("BUILD", "KEY"))]
    assert "STOPPED" in foot(log, t0 + 5200, t0 + 5300)


def test_83_4_mutes_kept_through_a_break_and_a_stop(tmp_path):
    steps = POP + [(600, f"keys {1 << 4}"), (650, "keys 0")] + hold(2000, BREAK | BUILD | FILL, 4500) + \
        [(5000, f"btn {BTN['PLAY']}"), (5400, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "pf4m", steps, 14000)                   # (A3, bit 4: channel 3, the chords, muted)
    restart = [t for t, st, _, _ in midi(log) if st == 0xFA and t > t0 + 5300][0]
    assert not ons(log, 2, restart, restart + 8000)                                      # still muted
    assert ons(log, 1, restart, restart + 8000) and ons(log, 3, restart, restart + 8000) and ons(log, 9, restart, restart + 8000)


def test_83_5_nothing_written_save_after_performing_gives_the_same_bytes(tmp_path, host_bin):
    perf = hold(1500, BUILD, 2500) + [(3000, f"keys {KUP}"), (3050, "keys 0")] + hold(3500, FILL | BREAK, 4500)
    a, b = tmp_path / "a.bin", tmp_path / "b.bin"
    run(tmp_path, "pf5a", POP + perf + [(6000, f"btn {BTN['PLAY']}"), (6300, f"btn {BTN['SAVE']}")], 7000, flash=a)
    run(tmp_path, "pf5b", POP + [(6000, f"btn {BTN['PLAY']}"), (6300, f"btn {BTN['SAVE']}")], 7000, flash=b)
    (tmp_path / "pa").mkdir(), (tmp_path / "pb").mkdir()
    pa, pb = pulled(tmp_path / "pa", host_bin, a), pulled(tmp_path / "pb", host_bin, b)
    assert len(pa) == 1 and pa == pb                                 # (the same seed: the same song, byte for byte)


def test_83_6_keys_on_the_black_keys_play_notes_section_keys_unchanged(tmp_path):
    keys_on = POP + [(900, f"enc {ENC['KNOB1']} 2"), (1000, f"btn {BTN['ARP']}")]   # (KEYS play channel 3, the chords)
    steps = keys_on + [(1500, f"keys {BUILD}"), (2200, "keys 0"), (4000, f"btn {BTN['ARP']}"), (4500, f"keys {1 << 13}"), (4550, "keys 0")]
    log, t0 = run(tmp_path, "pf6", steps, 6000)
    ref, r0 = run(tmp_path, "pf6ref", keys_on + [(4000, f"btn {BTN['ARP']}")], 6000)
    assert [f for f in foot(log, t0 + 1000, t0 + 1100) if f.startswith("KEYS ")]
    assert not [t for t in big(log, t0 + 1500, t0 + 4000) if t.startswith("BUILD") or t == "DROP!"]   # KEYS on: no pad
    assert [(t - t0, p) for t, p, v in ons(log, 9, t0 + 1400, t0 + 4000)] == [(t - r0, p) for t, p, v in ons(ref, 9, r0 + 1400, r0 + 4000)]
    w, wr = wav_frames(APP / "build/host/pf6.wav"), wav_frames(APP / "build/host/pf6ref.wav")
    assert w == wr                      # KEYS' own meaning, as before: off the scale (C MAJ) a black key is silent
    assert [f for f in foot(log, t0 + 4500, t0 + 4600) if f.startswith("NEXT ")]          # F#4: section 1 next


def test_83_9_no_drums_fill_says_no_drums_build_and_break_still_work(tmp_path):
    p = encode(Piece("nodrum", 1200, 4 * 384, [Channel("bass", [Note(t * 96, 40, 90, 100) for t in range(16)]),
                                                Channel("chords", [Note(t * 96, 60, 90, 100) for t in range(16)])]))
    steps = [(0, f"btn {BTN['REC']}"), (100, f"btn {BTN['PLAY']}")] + hold(800, FILL, 1500) + hold(2200, BUILD, 2600) + \
        hold(5000, BREAK, 5300)
    log, t0 = run(tmp_path, "pf9", steps, 8000, pieces=[p])
    assert "NO DRUMS" in foot(log, t0 + 800, t0 + 900) and "FILL" not in big(log, t0 + 800, t0 + 1600)
    assert not [x for x in midi(log) if x[1] & 15 == 9]                                 # nothing on a drums channel
    assert "BUILD 1/4" in big(log, t0 + 2200, t0 + 2500) and "DROP!" in big(log, t0 + 2600, t0 + 4600)
    assert "BREAK" in big(log, t0 + 5000, t0 + 5300)
    s = [t for t, st, _, _ in midi(log) if st == 0xFA][0]
    b1 = s + 2000 * ((t0 + 5300 - s) // 2000 + 1)                   # (120 BPM: a bar is 2 s)
    assert not ons(log, 1, t0 + 5150, b1 - 20) and ons(log, 0, t0 + 5150, b1 - 20)       # chords out, bass on


def test_83_8_a_pop_song_lifts_its_last_chorus_as_gen_host_makes_it(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (150, f"enc {ENC['KNOB2']} 120"), (200, f"enc {ENC['KNOB3']} 4"),
             (250, f"btn {BTN['SEQ']}"), (270, f"btn {BTN['SEQ']}"), (300, f"btn {BTN['PLAY']}"), (600, f"btn {BTN['PLAY']}"), (900, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "pf8", steps, 1500, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    made = [m for m in foot(log, t0 + 300, t0 + 400) if m.startswith("POP ")][0]
    _, tonic, mood, bpm = made.split()[:4]
    bars = int(made.split()[-2])
    case = (0, int(mood == "MIN"), NOTE.index(tonic), int(bpm), bars, ["drums", "bass", "chords", "lead"],
            seeds(log)[int(full.split()[1])], "song")
    want, said = make_c(gen_host, tmp_path, case, full)
    assert want and raw == want, said                                # song_arc + song_lift, byte for byte
    p = decode(raw)
    last = [s for s in p.sections if s.name.startswith(("CHORUS", "HOOK", "DROP"))][-1].tick
    bass = [n.pitch for n in p.channels[1].notes if n.tick >= last]
    assert bass                                                      # (83.7: its notes the arc's + 1, by unit test)


def test_83_10_edit_opens_where_the_notes_are_pop_drums_show_the_kick(tmp_path):
    steps = POP + [(2000, f"btn {BTN['PLAY']}"), (2300, f"btn {BTN['EDIT']}"), (2500, "shot")]
    log, t0 = run(tmp_path, "pf10", steps, 2600)
    img = shot("pf10", t0 + 2500)
    red = sum(1 for y in range(26, 26 + 27 * 6) for x in range(24, 24 + 16 * 13)
              if (lambda c: c[0] > 230 and 80 < c[1] < 110 and 100 < c[2] < 130)(img.getpixel((x, y))))
    assert red > 60, red                                             # the drums' notes, at once (no OCT)
    row36 = 26 + (29 + 26 - 36) * 6 + 3                             # OCT -2: F1 .. G3, the kick (C2) on screen
    assert any((lambda c: c[0] > 230 and 80 < c[1] < 110)(img.getpixel((24 + c * 13 + 6, row36))) for c in range(16))


def test_83_10_a_lead_in_its_octave_keeps_it_and_a_low_bass_opens_low(tmp_path):
    from test_edit_ui import run as erun, cell, amber
    (log, _), t0 = erun(tmp_path, [encode(Piece("lead", 1200, 4 * 384, [Channel("lead", [Note(0, 60, 24, 100), Note(96, 64, 48, 90)])]))],
                        [(50, "shot")], 100, name="pf10a")
    img = shot("pf10a", t0 + 50)
    assert amber(cell(img, 0, 60)) and amber(cell(img, 4, 64))       # OCT 0, as before
    (log, _), t0 = erun(tmp_path, [encode(Piece("bass", 1200, 4 * 384, [Channel("bass", [Note(0, 28, 24, 100), Note(96, 33, 24, 90),
                                                                                          Note(192, 40, 24, 90)])]))],
                        [(50, "shot")], 100, name="pf10b")
    img = shot("pf10b", t0 + 50)
    px = img.getpixel((24 + 0 * 13 + 6, 26 + (17 + 26 - 28) * 6 + 3))   # OCT -3: B0 at the bottom .. the E1 shown
    assert px[2] > 200 and px[0] < 140, px                           # the bass's blue, at once


def f0(s, a, b, rate=44100):
    """the fundamental (Hz) of interleaved stereo samples s in [a, b) s, by autocorrelation over 70..400 Hz"""
    x = [(s[2 * i] + s[2 * i + 1]) / 2 for i in range(int(a * rate), int(b * rate))]
    m = sum(x) / len(x)
    x = [v - m for v in x]
    best, lag = -1e30, 0
    for L in range(rate // 400, rate // 70):
        c = sum(x[i] * x[i + L] for i in range(0, len(x) - L, 2))
        if c > best:
            best, lag = c, L
    return rate / lag


BASS = encode(Piece("bassline", 1200, 4 * 384, [Channel("bass", [Note(t * 384, 45, 380, 110) for t in range(4)])]))


def test_83_3_key_up_the_bass_sounds_a_semitone_higher(tmp_path):
    steps = [(100, f"btn {BTN['PLAY']}"), (2300, f"keys {KUP}"), (2350, "keys 0")]
    log, t0 = run(tmp_path, "pf3b", steps, 6500, pieces=[BASS])
    w = wav_frames(APP / "build/host/pf3b.wav")
    start = (t0 + 100) / 1000                                        # (120 BPM: a bar 2 s, a note each bar)
    lo, hi = f0(w, start + 2.3, start + 2.6), f0(w, start + 4.3, start + 4.6)
    assert 105 < lo < 115 and 1.04 < hi / lo < 1.08, (lo, hi)        # A2 110 Hz; 2^(1/12) = 1.059
