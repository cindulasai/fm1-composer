"""US-71: a new take of one part on the FM-1 (host mode). PLAYER, a piece composed here: the selected part (KNOB1)
gets a new take on GLO (gen_part: that part alone, its draws salted by the take), every other part note for note as
it was; while it plays, the new take takes over where the piece loops (bar 1, no stop, no gap); stopped, at once.
`NEW BASS` (the part's role) large where the position is. On a piece not composed here, and during a REC pass, GLO
is REC's OVERDUB / REPLACE as before. gen_part itself: tests/gen_test.c (71.1, 71.7)."""
import os, re, subprocess, sys
from conftest import APP, UI, knobs, wav_frames, LEFT
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import BTN as SB, ENC, seeds, loud
from test_edit_ui import song

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import decode  # noqa: E402

BTN = {**SB, "ENV": 4, "REC": 13, "SEL": 3, "OCT_UP": 1, "FX": 2}
FOOT = UI.FOOT
BUF = 256                                                         # frames in one audio buffer (tests/host.c)
KEYS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
ROLES = ["drums", "bass", "chords", "lead"]                       # NEW SONG's first four
# TECHNO at 240 BPM, 6 bars (its sections): a 6 s loop; PLAY composes at 300 ms, so it loops at 6300 ms, 12300 ms ..
TECHNO = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 3"), (150, f"enc {ENC['KNOB2']} 120"),
          (200, f"enc {ENC['KNOB3']} -9"), (300, f"btn {BTN['PLAY']}")]
LOOP = 6000


def foot(log, a, b=10 ** 9):
    return [t for y, t in at(log, a, b) if y == FOOT]


def regens(log):
    """the host log's REGEN lines: [(ms, channel, take, gen_part's result)]"""
    return [tuple(map(int, m)) for m in re.findall(r"^ *(\d+) ms  REGEN ch (\d+) take (\d+): (-?\d+)$", log, re.M)]


def switches(log):
    """[(ms, the player's tick just after)]: where a new take took over"""
    return [tuple(map(int, m)) for m in re.findall(r"^ *(\d+) ms  REGEN SWITCH tick (\d+)$", log, re.M)]


def composed(gen_host, tmp_path, log, t0, name):  # noqa: F811
    """the piece ns_generate made (gen_song with gen_vary's choices, as test_alive.py), decoded, and its case"""
    made = [m for m in foot(log, t0 + 300, t0 + 400) if m.startswith("TECHNO ")][0]   # "TECHNO A MIN 240 BPM 6 BARS"
    _, tonic, mood = made.split()[:3]
    case = (3, int(mood == "MIN"), KEYS.index(tonic), 240, 6, ROLES, seeds(log)[int(name.split()[1])], "fm1")
    raw, said = make_c(gen_host, tmp_path, case, name)
    assert raw, said
    return decode(raw), case


def take_notes(gen_host, tmp_path, case, name, ch, take, length):  # noqa: F811
    """channel ch's notes in gen_part's take (gen_host GEN_HOST_PART), those inside the piece's length"""
    style, mood, key, tempo, bars, roles, seed = case[:7]
    out = tmp_path / "part.f1p"
    r = subprocess.run([gen_host, str(style), str(mood), str(key), str(tempo), str(bars), ",".join(str(["lead", "counter",
                        "chords", "pad", "bass", "drums", "percussion", "arp", "drone", "fx", "other"].index(x)) for x in roles),
                        str(seed), name, str(out), "fm1"], capture_output=True, text=True,
                       env=dict(os.environ, GEN_HOST_PART=f"{ch},{take}"))
    assert r.returncode == 0, r.stderr
    p = decode(out.read_bytes())
    assert len(p.channels) == 1
    return [n for n in p.channels[0].notes if n.tick < length]


def no_gap(name, ms):
    """around ms: sound on, no silence longer than one audio buffer"""
    w = wav_frames(APP / f"build/host/{name}.wav")
    seg = [abs(v) for v in w[int((ms / 1000 - 0.3) * 44100) * 2:int((ms / 1000 + 0.3) * 44100) * 2]]
    quiet = longest = 0
    for i in range(0, len(seg), 2):
        quiet = quiet + 1 if max(seg[i], seg[i + 1]) <= 2 else 0
        longest = max(longest, quiet)
    return longest <= BUF and max(seg) > 1000, longest


def same_but(got, orig, ch):
    """every channel but ch note for note (and each channel's role, sound, voice); the piece's length, tempo, sections"""
    assert (got.name, got.tempo_x10, got.len_ticks, got.sections) == (orig.name, orig.tempo_x10, orig.len_ticks, orig.sections)
    assert len(got.channels) == len(orig.channels)
    for k, (a, b) in enumerate(zip(got.channels, orig.channels)):
        assert (a.role, a.sound, a.src, a.mode) == (b.role, b.sound, b.src, b.mode), k
        if k != ch:
            assert a.notes == b.notes, f"channel {k} changed"


def test_71_2_glo_gives_the_bass_a_new_take_heard_from_the_loop_start_the_rest_note_for_note(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"enc {ENC['KNOB1']} 1"), (1500, f"btn {BTN['GLO']}"),
                      (8800, f"btn {BTN['PLAY']}"), (9000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "regen2", steps, 9200, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    orig, case = composed(gen_host, tmp_path, log, t0, full)
    ch = [c.role for c in orig.channels].index("bass")
    assert ch == 1 and knobs(log, t0 + 1000, t0 + 1499)[0] == ("PART 2", "BASS")
    (ms, rch, take, n), = regens(log)
    assert rch == ch and n > 0 and take >= 1
    assert foot(log, t0 + 1500, t0 + 1600) == ["NEW BASS FROM BAR 1"]
    assert (UI.POS, "NEW BASS") in at(log, t0 + 1500, t0 + 1600)                    # large, where the eye is
    (sms, tick), = switches(log)
    assert abs(sms - (t0 + 300 + LOOP)) < 150 and tick < 48, (sms, tick)           # at the loop: bar 1, its first beat
    assert "NEW BASS PLAYING" in foot(log, sms, sms + 100) and (UI.POS, "NEW BASS") in at(log, sms, sms + 1400)
    assert not [t for y, t in at(log, sms + 1700, sms + 2000) if y == UI.POS and t == "NEW BASS"]   # then the position
    ok, longest = no_gap("regen2", sms)
    assert ok, longest                                                             # no stop, no gap at the switch
    assert loud("regen2", t0 + 1600, t0 + 8700) > 1000                              # it played all along
    assert "SAVED" in foot(log, t0 + 9000)
    got = decode(raw)
    same_but(got, orig, ch)                                                        # the rest: note for note
    new = take_notes(gen_host, tmp_path, case, full, ch, take, orig.len_ticks)
    assert got.channels[ch].notes == new and new != orig.channels[ch].notes        # the bass: gen_part's take


def test_71_3_eight_presses_in_a_row_across_the_loop_each_a_new_take_the_last_plays(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"enc {ENC['KNOB1']} 1")] + [(4500 + 300 * i, f"btn {BTN['GLO']}") for i in range(8)] + \
        [(13300, f"btn {BTN['PLAY']}"), (13500, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "regen3", steps, 13700, flash=flash)                  # (presses from 4.5 s to 6.6 s: the
    (full, raw), = pulled(tmp_path, host_bin, flash).items()                       # loop at 6.3 s falls among them)
    orig, case = composed(gen_host, tmp_path, log, t0, full)
    ch = [c.role for c in orig.channels].index("bass")
    r = regens(log)
    assert len(r) == 8 and all(c == ch and n > 0 for _, c, _, n in r), r
    takes = [t for _, _, t, _ in r]
    assert takes == sorted(set(takes)), takes                                     # each press its own take
    sw = switches(log)
    assert len(sw) == 2 and all(tick < 48 for _, tick in sw), sw                  # the loops at 6.3 s and 12.3 s
    assert abs(sw[0][0] - (t0 + 300 + LOOP)) < 150 and abs(sw[1][0] - (t0 + 300 + 2 * LOOP)) < 150, sw
    before = [t for ms, _, t, _ in r if ms < sw[0][0]]                             # the one waiting at the loop: the
    notes = {t: take_notes(gen_host, tmp_path, case, full, ch, t, orig.len_ticks) for t in takes}   # last before it
    seq = [orig.channels[ch].notes] + [notes[t] for t in takes]
    assert all(a != b for a, b in zip(seq, seq[1:])), "a take the same as the one before"
    for ms, _ in sw:
        ok, longest = no_gap("regen3", ms)
        assert ok, (ms, longest)
    got = decode(raw)
    same_but(got, orig, ch)
    assert got.channels[ch].notes == notes[takes[-1]] and before                  # the last press's take is the piece


def test_71_4_not_composed_here_or_recording_glo_is_overdub_replace_as_before(tmp_path):
    steps = [(0, f"btn {BTN['PLAY']}"), (300, f"btn {BTN['GLO']}"), (400, f"btn {BTN['GLO']}")]
    log, t0 = run(tmp_path, "regen4a", steps, 600, pieces=[song(name="pushed")])   # a pushed piece: no gen data
    assert foot(log, t0 + 300, t0 + 399) == ["REC 1/16 REPLACE"] and "REC 1/16 OVERDUB" in foot(log, t0 + 400)
    assert not regens(log)
    steps = TECHNO + [(1000, f"btn {BTN['REC']}"), (1100, f"btn {BTN['GLO']}"), (1300, f"btn {BTN['REC']}"),
                      (1500, f"btn {BTN['GLO']}")]
    log, t0 = run(tmp_path, "regen4b", steps, 1700)                                # composed: in the count-in, GLO
    assert "REC 1/16 REPLACE" in foot(log, t0 + 1100, t0 + 1200) and not [r for r in regens(log) if r[0] < t0 + 1500]
    assert len(regens(log)) == 1 and "NEW DRUMS FROM BAR 1" in foot(log, t0 + 1500)   # the pass over: a new take


def test_71_5_a_channel_added_here_has_no_take_stopped_a_take_comes_at_once(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"btn {BTN['PLAY']}"),                                 # stopped
                      (1200, f"btndown {BTN['SEL']}"), (1220, f"btn {BTN['OCT_UP']}"), (1240, f"btnup {BTN['SEL']}"),
                      (1400, f"btn {BTN['GLO']}"),                                  # the added channel: no part made it
                      (1600, f"enc {ENC['KNOB1']} -4"), (1800, f"btn {BTN['GLO']}"),   # channel 1, DRUMS: at once
                      (4000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "regen5", steps, 4200, flash=flash)
    assert foot(log, t0 + 1400, t0 + 1500) == ["ONLY FOR PARTS MADE HERE"]
    r = regens(log)
    assert r[0][1] == 4 and r[0][3] == -5 and len(r) == 2                           # GEN_ENOPART: nothing changed
    assert r[1][1] == 0 and r[1][3] > 0
    assert re.search(r"^ *\d+ ms  REGEN NOW$", log, re.M) and not switches(log)
    assert foot(log, t0 + 1800, t0 + 1900) == ["NEW DRUMS"] and (UI.POS, "NEW DRUMS") in at(log, t0 + 1800, t0 + 1900)
    pos = [t for y, t in at(log, t0 + 3300, t0 + 3900) if y == UI.POS]
    assert pos and "NEW DRUMS" not in pos and [p for p in pos if re.fullmatch(r"-\d+:\d\d", p)], pos   # said 1.5 s, then the seconds left
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    got, (orig, case) = decode(raw), composed(gen_host, tmp_path, log, t0, full)
    assert len(got.channels) == len(orig.channels) + 1 and not got.channels[-1].notes   # (the added one, empty)
    got.channels = got.channels[:-1]
    same_but(got, orig, 0)
    assert got.channels[0].notes == take_notes(gen_host, tmp_path, case, full, 0, r[1][2], orig.len_ticks) != orig.channels[0].notes


def test_71_6_a_new_take_is_unsaved_env_asks_as_before_save_keeps_it(tmp_path, host_bin):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['SAVE']}"),   # stopped, saved: nothing unsaved
                      (1300, f"btn {BTN['GLO']}"),                                  # a new drums take: unsaved again
                      (1500, f"btn {BTN['ENV']}"), (1600, f"btn {BTN['FX']}"), (1700, f"btn {BTN['HOME']}"),   # US-67: asks
                      (2000, f"btn {BTN['SAVE']}"), (2200, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "regen6", steps, 2400, flash=flash)
    assert "SAVED" in foot(log, t0 + 1100, t0 + 1199) and foot(log, t0 + 1300, t0 + 1399) == ["NEW DRUMS"]
    assert foot(log, t0 + 1500, t0 + 1599) == ["UNSAVED: ENV AGAIN = NEW"]
    assert len(seeds(log)) == 1                                                    # (nothing composed again)
    assert "SAVED" in foot(log, t0 + 2000, t0 + 2199)
    assert (UI.lib(0), "> " + [t for y, t in at(log, t0 + 300, t0 + 400) if y == 4 and not LEFT.fullmatch(t)][0]) in at(log, t0 + 2200)   # left at once
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    (_, c, take, _), = regens(log)
    assert c == 0 and decode(raw).channels[0].notes                                # the new take, kept
