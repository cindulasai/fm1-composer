"""US-99 (the user's 2026-12-05 ask: "why to show such a large font NEXT IN X BARS THE CHORDS ... occupying almost 25-30
of screen and also show the reverse seconds ... and ... a slider"). EVOLVE's card is one line in the medium font (28 px,
not 50), a time row under it: the time played, a slider, the seconds left (-0:03); the PLAYER's position row: the
position and the seconds left in the medium font, a slider under them (host mode; the slider itself: the emulator's
screen, evidence/US-99)."""
import re
from conftest import UI, screen_raw
from test_new_song import run
from test_evolve import EVOLVE, LOOP

MMSS, LEFT = re.compile(r"\d+:\d\d"), re.compile(r"-(\d+):(\d\d)")
TIME_Y = UI.POS + 32                             # (EVOLVE's time row: y 58, its text 2 px down)


def secs(t, sign=""):
    m = re.fullmatch(sign + r"(\d+):(\d\d)", t)
    return int(m[1]) * 60 + int(m[2]) if m else None


def test_99_1_evolve_card_one_line_and_a_time_row_played_plus_left_is_the_song(tmp_path):
    log, t0 = run(tmp_path, "tr1", EVOLVE, 14000)
    top = [(ms, y, x, t) for ms, y, x, c, t in screen_raw(log) if ms > t0 + 300 and UI.POS <= y < UI.POS + 28]
    assert any(t.startswith("NEXT IN ") for _, _, _, t in top), "NEXT IN shown"
    nxt = [(ms, y, x) for ms, y, x, t in top if t.startswith("NEXT IN ")]
    for ms, y, x in nxt:                         # the part named on the same line, right of it
        assert [t for m2, y2, x2, t in top if m2 == ms and x2 > x + 40 and t], ("NEXT IN and the part on one line", ms)
    moves = [t for ms, y, x, t in top if x == 22 and not t.startswith("NEXT IN ")]
    assert moves, "a move shown on the card"
    assert len({ms for ms, y, x, t in top if x == 22 and not t.startswith("NEXT IN ")}) == len(
        [1 for ms, y, x, t in top if x == 22 and not t.startswith("NEXT IN ")]), "each move: one line, not two"
    assert not [y for ms, y, x, c, t in screen_raw(log) if ms > t0 + 300 and UI.POS + 28 <= y < TIME_Y - 2 and t], \
        "nothing between the card and the time row"
    row = {}
    for ms, y, x, c, t in screen_raw(log):
        if ms > t0 + 300 and y == TIME_Y:
            row.setdefault(ms, []).append((x, t))
    pairs = [sorted(v) for v in row.values() if len(v) == 2]
    assert len(pairs) >= 10, ("the time row drawn each beat", len(pairs))
    tot = {secs(l) + secs(r, "-") for (_, l), (_, r) in pairs}
    for (xl, l), (xr, r) in pairs:              # played + left: the song's length, whatever the moment (+1 rounding up)
        assert xl == 6 and MMSS.fullmatch(l) and LEFT.fullmatch(r) and xr > 180, (l, r)
    assert max(tot) - min(tot) <= 1 and min(tot) >= 4, tot
    assert {secs(l) for (_, l), _ in pairs} >= {0, 1, 2, 3}, "it counts"


def test_99_2_player_counts_down_the_seconds_left_round_again_in_a_loop_env_again_still_there(tmp_path):
    log, t0 = run(tmp_path, "tr2", LOOP, 16000)
    pos = [(ms, x, t) for ms, y, x, c, t in screen_raw(log) if ms > t0 + 300 and y in (UI.POS, UI.POS + 3)]
    left = [(ms, secs(t, "-")) for ms, x, t in pos if LEFT.fullmatch(t) and x > 150]
    assert len(left) >= 10, left
    vals = [v for _, v in left]
    assert all(0 <= v <= 13 for v in vals) and max(vals) >= 11, ("a 12 s loop (the song's bars at its tempo)", vals)
    drops = sum(1 for a, b in zip(vals, vals[1:]) if b < a)
    wraps = sum(1 for a, b in zip(vals, vals[1:]) if b > a)
    assert drops >= 4 and wraps >= 1, ("down each second, round again at the loop", vals)
    assert [t for ms, x, t in pos if t == "ENV AGAIN"], "the hint stays on the row, whole"
    assert [t for ms, x, t in pos if re.fullmatch(r"(\w+ )?\d+:\d", t) and x == 6], "the position, left"
    assert not [t for ms, x, t in pos if t.endswith("..")], "nothing cut"


def test_100_1_evolve_turned_on_over_the_player_leaves_no_trace_of_its_slider(tmp_path):
    """the PLAYER's slider knob (y 49..57) under EVOLVE's card: the card's canvas reaches the time row (y 58), so the two
    rows between them are background, not a dash left over (seen on the emulator, 2026-12-05)"""
    from PIL import Image
    from conftest import APP
    steps = EVOLVE + [(6000, "shot")]           # (NEW SONG on EVOLVE: its first frame drawn as the PLAYER's, slider and all)
    log, t0 = run(tmp_path, "tr4", steps, 6500)
    assert [t for ms, y, x, c, t in screen_raw(log) if t0 + 300 < ms < t0 + 6000 and t.startswith("NEXT IN ")], "EVOLVE on"
    im = Image.open(APP / f"build/host/tr4-{t0 + 6000}.ppm").convert("RGB")
    stray = [(x, y) for y in (UI.POS + 28, UI.POS + 29) for x in range(240)
             if any(abs(a - b) > 10 for a, b in zip(im.getpixel((x, y)), (10, 11, 14)))]
    assert not stray, stray[:10]
