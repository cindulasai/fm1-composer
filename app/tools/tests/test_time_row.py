"""US-99 (the user's 2026-12-05 ask: "why to show such a large font NEXT IN X BARS THE CHORDS ... occupying almost 25-30
of screen and also show the reverse seconds"), as US-109 left it (the user, 2026-12-06: "the 2 bigger font lines in the
top can be removed completely .. the parts can all fit in one page"): EVOLVE's card is one thin line at the top
(`CHORDS IN 2 BARS`, a move, or LISTENING) with the parts right under it, no time row; the PLAYER counts down the seconds
left in its slim header (or at the end of the section pills when the song has sections)."""
import re
from conftest import UI, screen_raw
from test_new_song import run
from test_evolve import EVOLVE, LOOP

LEFT = re.compile(r"-(\d+):(\d\d)")
EVO_H = 22                                       # ui.c UI_EVO_H: EVOLVE's one line; the parts from y 24


def secs(t, sign=""):
    m = re.fullmatch(sign + r"(\d+):(\d\d)", t)
    return int(m[1]) * 60 + int(m[2]) if m else None


def test_99_1_evolve_one_thin_line_the_parts_right_under_it(tmp_path):
    """replaces 99.1's card + time row: one line (y < 22) says the next part and the bars to it, or the move just
    heard; nothing else is drawn above the parts"""
    log, t0 = run(tmp_path, "tr1", EVOLVE, 14000)
    top = [(ms, y, x, t) for ms, y, x, c, t in screen_raw(log) if ms > t0 + 300 and y < EVO_H and t]
    nxt = [t for _, _, _, t in top if re.fullmatch(r"[A-Z+ ]+ IN \d+ BARS?", t)]
    assert nxt, ("the next part and its bars, on the line", sorted({t for *_, t in top})[:12])
    assert not [t for *_, t in top if t.startswith("NEXT IN ")], "the old two-part card is gone"
    assert not [t for *_, t in top if re.fullmatch(r"\d+:\d\d", t)], "no time row (the time played)"   # (the seconds
    # left stay in the PLAYER's header)
    assert not [t for *_, t in top if t.endswith("..")], "the line drawn whole"


def test_99_2_player_counts_down_the_seconds_left_round_again_in_a_loop(tmp_path):
    log, t0 = run(tmp_path, "tr2", LOOP, 16000)
    left = [(ms, secs(t, "-")) for ms, y, x, c, t in screen_raw(log)
            if ms > t0 + 300 and y in (UI.TITLE, UI.PLEFT) and x > 150 and LEFT.fullmatch(t)]
    vals = [v for i, (_, v) in enumerate(left) if not i or v != left[i - 1][1]]
    assert len(vals) >= 10, left[:12]
    assert all(0 <= v <= 13 for v in vals) and max(vals) >= 11, ("a 12 s loop (the song's bars at its tempo)", vals)
    drops = sum(1 for a, b in zip(vals, vals[1:]) if b < a)
    wraps = sum(1 for a, b in zip(vals, vals[1:]) if b > a)
    assert drops >= 4 and wraps >= 1, ("down each second, round again at the loop", vals)
    assert not [t for ms, y, x, c, t in screen_raw(log) if ms > t0 + 300 and y < 42 and t.endswith("..") and x > 150], "the time whole"


def test_100_1_evolve_turned_on_over_the_player_leaves_no_trace(tmp_path):
    """the PLAYER's header and pills under EVOLVE's line: the two rows between the line and the first part are
    background (C_BG, black), not a leftover progress line or pill"""
    from PIL import Image
    from conftest import APP
    steps = EVOLVE + [(6000, "shot")]
    log, t0 = run(tmp_path, "tr4", steps, 6500)
    assert [t for ms, y, x, c, t in screen_raw(log) if t0 + 300 < ms < t0 + 6000 and y < EVO_H and " IN " in t], "EVOLVE on"
    im = Image.open(APP / f"build/host/tr4-{t0 + 6000}.ppm").convert("RGB")
    stray = [(x, y) for y in (EVO_H, EVO_H + 1) for x in range(240) if max(im.getpixel((x, y))) > 10]
    assert not stray, stray[:10]
