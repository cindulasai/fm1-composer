"""US-91: MORPH and the feel in sight. FX's 4th page, SONG: KNOB1 DENSITY, KNOB2 CHORDS, KNOB3 ENERGY, KNOB4 SWING,
PRESETS GROOVE (large at the top) — what SEL held did, now a page FX reaches like the others (host mode)."""
import re
from conftest import UI, run_host, screen_raw
from test_ui import script, at, push, piece

FX, PLAY, SAVE = 2, 12, 9
GROOVE_Y = 50                                   # ui.c ui_fx SONG: 30 + 20


def drawn(log, a, b, y=None):
    return [(t, c) for ms, yy, x, c, t in screen_raw(log) if a <= ms <= b and (y is None or yy == y)]


def test_91_1_a_song_composed_here_fx_four_times_song_page_knobs_morph_it(tmp_path):
    lines = [f"200 btn {SAVE}", f"600 btn {PLAY}",                         # composed, playing (EVOLVE)
             f"2000 btn {FX}", f"2100 btn {FX}", f"2200 btn {FX}", f"2250 btn {FX}", f"2300 btn {FX}",   # (US-101: 5th)
             "2600 enc 2 1", "3200 enc 4 5", "3600 enc 5 10", "4000 enc 6 1"]
    log, _ = run_host(script(tmp_path, "sp1", lines, 9000))
    page = [t for t, c in drawn(log, 2300, 2590)]
    assert "SONG" in page and "5/5" in page and "GROOVE · PRESETS" in page, page
    val = [t for t, c in drawn(log, 2300, 2590, UI.FX_VAL)][-4:]
    assert val[0] == "3/5" and re.fullmatch(r"1/\d+", val[1]) and val[2:] == ["0", "0"], val
    assert ("1/8", UI.ACC) in drawn(log, 2300, 2590, GROOVE_Y), "GROOVE large, amber"
    assert (UI.FOOT, "FX NEXT PAGE · PRESETS GROOVE") in at(log, 2300, 2590)
    assert "4/5" in [t for t, c in drawn(log, 2600, 2700, UI.FX_VAL)] and (UI.FOOT, "DENSITY 4/5") in at(log, 2600, 2840)
    assert [1 for y, t in at(log, 2840, 3190) if t.startswith("DENSITY 4/5 ")], "composed: FROM BAR 1 / PLAYING"
    assert "+5" in [t for t, c in drawn(log, 3200, 3300, UI.FX_VAL)] and (UI.FOOT, "SWING 10") in at(log, 3600, 3700)
    assert ("2/8", UI.ACC) in drawn(log, 4000, 4100, GROOVE_Y), "PRESETS: GROOVE 2/8"


def test_91_2_a_pushed_piece_the_morphs_say_so_the_feel_still_works(tmp_path):
    lines, t = push(100, piece("trio", nch=3))
    lines += [f"{t + 50} btn {PLAY}"] + [f"{t + 130 + 30 * k} btn {FX}" for k in range(5)] + \
             [f"{t + 500} enc 2 1", f"{t + 800} enc 4 -3", f"{t + 1000} btn {FX}", f"{t + 1100} enc 3 -10"]
    log, _ = run_host(script(tmp_path, "sp2", lines, t + 1400))
    assert ("-", UI.SUB) in drawn(log, t + 250, t + 490, GROOVE_Y), "no GROOVE to turn: a dim dash"
    assert [x for x, c in drawn(log, t + 250, t + 490, UI.FX_VAL)][-4:] == ["-", "-", "0", "0"]
    assert (UI.FOOT, "MORPH: ONLY FOR SONGS MADE HERE") in at(log, t + 500, t + 790)
    assert "-3" in [x for x, c in drawn(log, t + 800, t + 900, UI.FX_VAL)] and (UI.FOOT, "ENERGY -3") in at(log, t + 800, t + 900)
    pan = [x for x, c in drawn(log, t + 1100, t + 1300, UI.FX_VAL)]
    assert pan and pan[1].startswith("L"), ("FX again: MIX, KNOB2 pans the channel, as drawn", pan)
