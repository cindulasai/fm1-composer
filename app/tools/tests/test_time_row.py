"""US-99 / US-109, as US-110 leaves them (the user, 2026-12-07: "unneccessary stuff in the top like EVOLVE GROW WARM
that can be removed completely .. remove NEXT IN 5 BARS line from top .. just flash it for few seconds in the bottom";
"the top section items can be dynamically shown in the bottom of the screen or on adhoc if required"): the song progress bar is below the parts; EVOLVE's moves, a new section and the song's name flash on the footer."""
import re
from conftest import UI, screen_raw
from test_new_song import run
from test_evolve import EVOLVE, LOOP


def test_99_1_evolve_nothing_above_the_parts_its_moves_on_the_footer(tmp_path):   # US-110.1
    log, t0 = run(tmp_path, "tr1", EVOLVE, 14000)
    progress = [t for ms, y, x, c, t in screen_raw(log) if ms > t0 + 300 and y == UI.PROGRESS_Y + 1 and t]
    assert progress and all(re.fullmatch(r'-?\d+:\d{2}', t) for t in progress), progress[:8]
    mv = [m for m in re.findall(r"^ *\d+ ms  EVOLVE \d+ \d+ \d+ (.*?) \|", log, re.M)]
    foot = [t for ms, y, x, c, t in screen_raw(log) if ms > t0 + 300 and y == UI.FOOT]
    assert mv and mv[0] in foot, (mv[:2], foot[:8])
    assert not [t for t in foot if re.fullmatch(r".+ IN \d+ BARS?", t)], "no NEXT IN n BARS"


def test_99_2_a_loop_names_itself_on_the_footer_then_gives_it_back(tmp_path):   # US-110.5
    """(replaces the seconds left: the header is gone) a composed LOOP: its line (style, key, tempo, bars) on the
    footer as it starts, the usual line later; nothing above the parts"""
    log, t0 = run(tmp_path, "tr2", LOOP, 9000)
    foot = [(ms, t) for ms, y, x, c, t in screen_raw(log) if ms > t0 and y == UI.FOOT and t]
    assert [t for ms, t in foot if re.search(r"\d+ BPM \d+ BARS", t)], foot[:4]
    assert all(re.fullmatch(r'-?\d+:\d{2}', t) for ms, y, x, c, t in screen_raw(log)
               if ms > t0 + 300 and y == UI.PROGRESS_Y + 1 and t)


def test_100_1_evolve_turned_on_over_the_player_leaves_no_trace(tmp_path):   # US-110.5
    """the PLAYER's old header under EVOLVE: no header remains above the parts"""
    from PIL import Image
    from conftest import APP
    steps = EVOLVE + [(6000, "shot")]
    log, t0 = run(tmp_path, "tr4", steps, 6500)
    assert "EVOLVE START" in log, "EVOLVE on"
    im = Image.open(APP / f"build/host/tr4-{t0 + 6000}.ppm").convert("RGB")
    stray = [(x, y) for y in range(UI.PLAYER_TOP) for x in range(240) if max(im.getpixel((x, y))) > 10]
    assert not stray, stray[:10]


def test_111_1_the_songs_slider_between_the_parts_and_the_knobs(tmp_path):   # US-111.1
    """(the user: "the parts to appear from top of the screen and end with the slider / progress of the song and then
    rest of the bottom content") an amber slider in y 178..187, further along later"""
    from PIL import Image
    from conftest import APP
    log, t0 = run(tmp_path, "sl1", EVOLVE + [(1500, "shot"), (5000, "shot")], 5500)

    def amber_x(ms):
        im = Image.open(APP / f"build/host/sl1-{t0 + ms}.ppm").convert("RGB")
        xs = [x for x in range(240) for y in range(178, 188) if (lambda p: p[0] > 200 and 120 < p[1] < 220 and p[2] < 90)(im.getpixel((x, y)))]
        return max(xs) if xs else None
    a, b = amber_x(1500), amber_x(5000)
    assert a is not None and b is not None and b > a, (a, b)


def test_111_2_evolve_no_save_keeps_line(tmp_path):   # US-111.2
    log, t0 = run(tmp_path, "sl2", EVOLVE, 9000)
    assert not [t for ms, y, x, c, t in screen_raw(log) if y == UI.FOOT and "SAVE KEEPS" in t]


def test_111_3_playing_no_hint_lines(tmp_path):   # US-111.3
    log, t0 = run(tmp_path, "sl3", LOOP, 9000)
    assert not [t for ms, y, x, c, t in screen_raw(log) if ms > t0 and y == UI.FOOT and ("BLACK:" in t or "ENV AGAIN" in t)]
