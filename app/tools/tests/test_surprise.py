"""US-66: GENERATE / SURPRISE on the FM-1's NEW SONG screen (host mode). SELECT (US-70; KNOB4 before) picks a STYLE (EMPTY, then the 12 of
gen.c), ALGORITHM the key and mood; PLAY composes the piece (text2midi's composer, US-65) and plays it in the PLAYER,
not saved, named "<STYLE> <seed>"; GLO (SURPRISE) picks the style, key, mood and tempo too. SAVE keeps it; HOME asks
first, as for any edit."""
import re, subprocess, sys
from conftest import ns_at, APP, UI, screen, wav_frames, LEFT
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled, BTN as NB, ENC as NE
from test_edit_ui import song

sys.path.insert(0, str(APP / "tools"))
import t2m_kb  # noqa: E402
from fm1c.piece import decode, encode  # noqa: E402

BTN = {**NB, "GLO": 7}
ENC = {**NE, "ALGORITHM": 1, "STYLE": 0, "KNOB4": 5}
FOOT = UI.FOOT
KB = t2m_kb.load()


def seeds(log):
    """(US-70) {n: seed}: the host log's GEN lines, one a piece composed (n, the number in its name)"""
    return {int(n): int(s) for n, s in re.findall(r"^ *\d+ ms  GEN (\d+) (\d+)$", log, re.M)}


def title(log, a, b):
    """the PLAYER's piece name as it opens (US-110: no header; host mode logs it, the footer says it)"""
    import re
    ev = [(int(m[1]), m[2]) for m in re.finditer(r"^ *(\d+) ms  TITLE (.*)$", log, re.M)]
    return [t for ms, t in ev if ms < a][-1:] + [t for ms, t in ev if a <= ms <= b]   # (the one open at a, then each opened)


def loud(name, a_ms, b_ms):
    w = wav_frames(APP / f"build/host/{name}.wav")
    seg = w[int(a_ms / 1000 * 44100) * 2:int(b_ms / 1000 * 44100) * 2]
    return max(abs(v) for v in seg) if seg else 0


def test_66_1_generate_plays_save_keeps_it_pull_gives_the_same_piece(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 3"), (150, "btn 0"), (158, "btn 0"), (166, "btn 0"), (174, "btn 0"), (182, "btn 0"), (190, "btn 0"),
             (200, f"btn {BTN['PLAY']}"), (2500, f"btn {BTN['SAVE']}"), (2600, f"btn {BTN['PLAY']}"),
             (2800, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "gen1", steps, 3000, flash=flash)
    set_up = ns_at(log, t0 + 100, t0 + 199)
    assert (UI.NS_STYLE, "TECHNO") in set_up                                       # SELECT's style
    assert (UI.NS_COUNT, "A MINOR") in set_up and (UI.RIGHT, "130 BPM") in set_up   # TECHNO: its 130, minor
    assert (UI.NS_LEN, "8 BARS \xb7 0:15") in set_up
    player = at(log, t0 + 200, t0 + 299)
    assert (FOOT, "TECHNO A MIN 130 BPM 8 BARS") in player                        # what was composed
    name = title(log, t0 + 200, t0 + 299)[0]
    assert name.startswith("TECHNO ")
    assert loud("gen1", t0 + 600, t0 + 2400) > 1000                               # it plays
    assert (FOOT, "SAVED") in at(log, t0 + 2500, t0 + 2599)                        # (US-104: kept at once, playing)
    lib = at(log, t0 + 2800)
    got = pulled(tmp_path, host_bin, flash)
    assert len(got) == 1
    (full, raw), = got.items()
    assert full.startswith(name.rstrip(".")) and (UI.lib(0), "> " + full) in lib   # saved, newest first
    seed = seeds(log)[int(full.split()[1])]
    p = decode(raw)
    assert encode(p) == raw and len(p.channels) == 4 and all(c.notes for c in p.channels)
    c, _ = make_c(gen_host, tmp_path, (3, 1, 9, 130, 8, ["drums", "bass", "chords", "lead"], seed, "fm1"), full)
    assert c == raw                                                               # the piece gen_song makes of the knobs


def test_66_2_surprise_twice_two_songs(tmp_path):
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"btn {BTN['GLO']}"), (1500, f"btn {BTN['HOME']}"),
             (1600, f"btn {BTN['HOME']}"), (1700, f"btn {BTN['SAVE']}"), (1800, f"btn {BTN['GLO']}")]
    log, t0 = run(tmp_path, "gen2", steps, 3200)
    one, two = title(log, t0 + 100, t0 + 199), title(log, t0 + 1800, t0 + 1899)
    f1 = [t for y, t in at(log, t0 + 100, t0 + 199) if y == FOOT]
    f2 = [t for y, t in at(log, t0 + 1800, t0 + 1899) if y == FOOT]
    assert one and two and one != two and f1 and f2, (one, two, f1, f2)
    assert any(t.endswith(" BARS") and " BPM " in t for t in f1 + f2)
    assert loud("gen2", t0 + 400, t0 + 1400) > 1000 and loud("gen2", t0 + 2100, t0 + 3100) > 1000   # both play
    assert any(t == "UNSAVED \xb7 HOME AGAIN: DROP IT" for _, t in at(log, t0 + 1500, t0 + 1599))


def test_66_3_nothing_lost_silently(tmp_path, host_bin):
    """an unsaved composed piece is asked about, never saved or dropped unasked; the library is never touched by a
    piece composed, refused, or not saved for lack of room"""
    mine = song(name="mine")
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (30, "btn 11"), (50, f"enc {ENC['KNOB1']} -9"), (60, f"enc {ENC['PRESETS']} -2"),
             (100, f"enc {ENC['STYLE']} 3"), (200, f"btn {BTN['PLAY']}"),           # TECHNO, FX alone: nothing to play
             (300, f"enc {ENC['PRESETS']} 2"), (400, f"btn {BTN['PLAY']}"),        # DRUMS: composed
             (900, f"btn {BTN['HOME']}"), (1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "gen3", steps, 1300, pieces=[mine], flash=flash)
    refused = at(log, t0 + 200, t0 + 299)
    assert (FOOT, "NOTHING TO PLAY: ADD A PART") in refused and not [t for y, t in refused if y == 4 and not LEFT.fullmatch(t)]   # stays, says why
    assert (FOOT, "UNSAVED \xb7 HOME AGAIN: DROP IT") in at(log, t0 + 900, t0 + 999)               # HOME asks
    assert (FOOT, "UNSAVED \xb7 HOME AGAIN: DROP IT") not in at(log, t0 + 1100) and (UI.RIGHT, "1 SONG") in at(log, t0 + 1100)
    assert pulled(tmp_path, host_bin, flash) == {"mine": mine}                    # nothing saved unasked


def test_66_3_library_full_the_piece_stays_unsaved(tmp_path, host_bin):
    big = [song([__import__("fm1c.piece", fromlist=["Note"]).Note(i * 24, 60 + i % 12, 10, 90) for i in range(5322)],
                f"big{k}", bars=999) for k in range(9)] + [song(name="small")]   # (as US-38: full)
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 0"), (200, f"btn {BTN['PLAY']}"),
             (300, f"btn {BTN['PLAY']}"), (400, f"btn {BTN['SAVE']}"), (500, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "gen4", steps, 700, pieces=big, flash=flash)
    assert (FOOT, "LIBRARY FULL: HOME, FX DELETES") in at(log, t0 + 400, t0 + 499)
    assert (FOOT, "UNSAVED \xb7 HOME AGAIN: DROP IT") in at(log, t0 + 500)        # still an edit: HOME asks
    got = pulled(tmp_path, host_bin, flash)
    assert sorted(got) == sorted([f"big{k}" for k in range(9)] + ["small"]) and all(got[decode(p).name] == p for p in big)
