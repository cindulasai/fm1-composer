"""US-71: a new take of one part on the FM-1 (host mode). PLAYER, a piece composed here: the selected part (KNOB1)
gets a new take on GLO (gen_part: that part alone, its draws salted by the take), every other part note for note as
it was. The new take applies at the current playhead, whether playing or stopped.
`NEW BASS` (the part's role) large where the position is. On a piece not composed here, and during a REC pass, GLO
is REC's OVERDUB / REPLACE as before. gen_part itself: tests/gen_test.c (71.1, 71.7)."""
import os, re, subprocess, sys
from conftest import APP, UI, knobs, wav_frames, LEFT
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import BTN as SB, ENC, seeds, loud, title

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, Section, decode, encode  # noqa: E402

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


def immediate_takes(log):
    return [int(ms) for ms in re.findall(r"^ *(\d+) ms  REGEN NOW$", log, re.M)]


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


def test_71_2_glo_changes_bass_before_the_loop_restarts_the_rest_note_for_note(tmp_path, host_bin, gen_host):  # noqa: F811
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
    (sms,) = immediate_takes(log)
    assert ms <= sms < t0 + 1600 and not switches(log)
    assert "NEW BASS PLAYING" in foot(log, sms, sms + 100)

    ok, longest = no_gap("regen2", sms)
    assert ok, longest                                                             # no stop, no gap at the switch
    assert loud("regen2", t0 + 1600, t0 + 8700) > 1000                              # it played all along
    assert "SAVED" in foot(log, t0 + 9000)
    got = decode(raw)
    same_but(got, orig, ch)                                                        # the rest: note for note
    new = take_notes(gen_host, tmp_path, case, full, ch, take, orig.len_ticks)
    assert got.channels[ch].notes == new and new != orig.channels[ch].notes        # the bass: gen_part's take


def test_71_3_each_press_changes_the_playing_part_and_the_last_take_is_saved(tmp_path, host_bin, gen_host):  # noqa: F811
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
    assert immediate_takes(log) == [ms for ms, _, _, _ in r]
    assert not switches(log)
    notes = {t: take_notes(gen_host, tmp_path, case, full, ch, t, orig.len_ticks) for t in takes}
    seq = [orig.channels[ch].notes] + [notes[t] for t in takes]
    assert all(a != b for a, b in zip(seq, seq[1:])), "a take the same as the one before"
    got = decode(raw)
    same_but(got, orig, ch)
    assert got.channels[ch].notes == notes[takes[-1]]


def test_71_4_during_recording_glo_is_overdub_replace(tmp_path):
    steps = TECHNO + [(1000, f"btn {BTN['REC']}"), (1100, f"btn {BTN['GLO']}"), (1300, f"btn {BTN['REC']}"),
                      (1500, f"btn {BTN['GLO']}")]
    log, t0 = run(tmp_path, "regen4b", steps, 1700)                                # composed: in the count-in, GLO
    assert "REC 1/16 REPLACE" in foot(log, t0 + 1100, t0 + 1200) and not [r for r in regens(log) if r[0] < t0 + 1500]
    assert len(regens(log)) == 1 and "NEW DRUMS PLAYING" in foot(log, t0 + 1500)   # the pass over: a new take


def test_71_5_an_added_pad_gets_a_take_stopped_a_take_comes_at_once(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"btn {BTN['PLAY']}"),                                 # stopped
                      (1200, f"btndown {BTN['SEL']}"), (1220, f"btn {BTN['OCT_UP']}"), (1240, f"btnup {BTN['SEL']}"),
                      (1400, f"btn {BTN['GLO']}"),                                  # seed the empty pad
                      (1600, f"enc {ENC['KNOB1']} -4"), (1800, f"btn {BTN['GLO']}"),   # channel 1, DRUMS: at once
                      (4000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "regen5", steps, 4200, flash=flash)
    assert foot(log, t0 + 1400, t0 + 1500) == ["NEW PAD"]
    r = regens(log)
    assert r[0][1] == 4 and r[0][3] > 0 and len(r) == 2
    assert r[1][1] == 0 and r[1][3] > 0
    assert re.search(r"^ *\d+ ms  REGEN NOW$", log, re.M) and not switches(log)
    assert foot(log, t0 + 1800, t0 + 1900) == ["NEW DRUMS"]
    assert "NEW DRUMS" not in foot(log, t0 + 3300, t0 + 3900), foot(log, t0 + 3300, t0 + 3900)   # said 1.5 s, then gone
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    got, (orig, case) = decode(raw), composed(gen_host, tmp_path, log, t0, full)
    assert len(got.channels) == len(orig.channels) + 1 and got.channels[-1].notes
    got.channels = got.channels[:-1]
    same_but(got, orig, 0)
    assert got.channels[0].notes == take_notes(gen_host, tmp_path, case, full, 0, r[1][2], orig.len_ticks) != orig.channels[0].notes


def test_glo_varies_existing_notes_in_all_eight_parts_while_playing(tmp_path, host_bin):
    roles = ["drums", "bass", "chords", "lead", "pad", "arp", "counter", "percussion"]
    channels = [Channel(role, [Note(24, 36 if role in {"drums", "percussion"} else 60 + i, 18, 88),
                              Note(144, 42 if role in {"drums", "percussion"} else 64 + i, 38, 90)])
                for i, role in enumerate(roles)]
    piece = Piece("eight tracks", 1200, 8 * 384, channels, [Section(0, "A")], (0, 1))
    flash = tmp_path / "eight.bin"
    steps = [(0, "btn 12")]
    for ch in range(8):
        if ch:
            steps.append((400 + ch * 340, "enc 0 1"))
        steps.append((550 + ch * 340, "btn 7"))
    steps.append((3400, "btn 9"))
    log, t0 = run(tmp_path, "glo-eight", steps, 3700, flash=flash, pieces=[encode(piece)])
    (_, raw), = pulled(tmp_path, host_bin, flash).items()
    got = decode(raw)
    assert len(immediate_takes(log)) == 8
    assert all(f"NEW {'PERC' if role == 'percussion' else role.upper()} PLAYING" in foot(log, t0 + 550 + ch * 340, t0 + 740 + ch * 340)
               for ch, role in enumerate(roles))
    for old, new in zip(channels, got.channels):
        assert [n.pitch for n in old.notes] == [n.pitch for n in new.notes]
        assert old.notes != new.notes


def test_glo_rephrases_a_recorded_part_of_a_generated_song(tmp_path, host_bin):
    controls = [(200, "btn 9"), (350, "btn 11"), (600, "btn 12"), (850, "enc 0 1"),
                (950, "btn 10"), (1100, "btn 13"), (5050, "keys 128"), (5290, "keys 0"),
                (5400, "btn 13")]
    saved = []
    for name, take in [("before", []), ("after", [(5600, "btn 7")])]:
        folder = tmp_path / name
        folder.mkdir()
        flash = tmp_path / f"recorded-{name}.bin"
        log, t0 = run(tmp_path, f"glo-recorded-{name}", controls + take + [(6100, "btn 9")], 6500, flash=flash)
        assert "REC OFF: 1 NOTES" in foot(log, t0 + 5400, t0 + 5590)
        (_, data), = pulled(folder, host_bin, flash).items()
        saved.append(decode(data))
    before, after = saved
    same_but(after, before, 1)
    assert [n.pitch for n in after.channels[1].notes] == [n.pitch for n in before.channels[1].notes]
    assert after.channels[1].notes != before.channels[1].notes


def test_glo_keeps_two_generated_kit_parts_distinct(tmp_path, host_bin):
    setup = [(200, "btn 9"), (300, "enc 2 4"), (400, "btn 11"), (600, "btn 12")]
    saved = []
    takes = [(1250, "btn 7"), (1600, "enc 0 1"), (1850, "btn 7")]
    for name, changes in [("base", []), ("takes", takes)]:
        folder = tmp_path / name
        folder.mkdir()
        flash = folder / "kits.bin"
        log, _ = run(tmp_path, f"glo-kits-{name}", setup + changes + [(2650, "btn 9")], 2900, flash=flash)
        assert len(immediate_takes(log)) == (2 if changes else 0)
        (_, data), = pulled(folder, host_bin, flash).items()
        saved.append(decode(data))
    before, after = saved
    assert len(after.channels) == 8
    assert before.channels[0].role == before.channels[1].role == "drums"
    assert before.channels[0].notes != before.channels[1].notes
    for i, (old, new) in enumerate(zip(before.channels, after.channels)):
        if i < 2:
            assert [n.pitch for n in old.notes] == [n.pitch for n in new.notes]
            assert old.notes != new.notes
        else:
            assert old.notes == new.notes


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
    assert (UI.lib(0), "> " + title(log, t0 + 300, t0 + 400)[-1]) in at(log, t0 + 2200)   # left at once
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    (_, c, take, _), = regens(log)
    assert c == 0 and decode(raw).channels[0].notes                                # the new take, kept
