"""US-109 (the user, 2026-12-06: "check where most of the users eyes will point to most of the time.. its on the PARTS ..
fit in one screen to view all PARTS at once and also provide some kind of notes besides them like when it is playing
through the song .. it also helps while recording on a particular PART .. user can see the parts record in the loop
easily"). Every part on one screen, each with a lane of its notes going by; the part being recorded in red."""
import re
from PIL import Image
from conftest import APP, UI, run_host, screen_raw
from test_channels import run
from test_lights import turns, BAR
from test_bright import eight
from test_ui import at, script

LN_X, LN_W, LN_HEAD = 100, 124, 32              # ui.c: the lane's left, its width, the playhead from its left
REC_RGB = (255, 72, 72)


def lane(img, row, nch=4, sections=False, right=True):
    """the lane's pixels unlike its row's background: [(x, y, rgb)], right of the playhead (or left of it)"""
    top, h = UI.row(row, sections, nch)
    bg = img.getpixel((232, top + h // 2))
    xs = range(LN_X + LN_HEAD + 2, LN_X + LN_W) if right else range(LN_X, LN_X + LN_HEAD - 1)
    return [(x, y, img.getpixel((x, y))) for y in range(top + 1, top + h - 1) for x in xs
            if max(abs(a - b) for a, b in zip(img.getpixel((x, y)), bg)) > 24]


def shots(tmp_path, name, steps, at_ms, play=True):
    (log, _), t0 = run(tmp_path, name, turns(), steps + [(ms, "shot") for ms in at_ms], max(at_ms) + 100, play=play)
    return log, t0, {ms: Image.open(APP / f"build/host/{name}-{t0 + ms}.ppm").convert("RGB") for ms in at_ms}


def test_109_1_eight_parts_with_sections_all_in_sight_rows_18_px(tmp_path):
    (log, _), t0 = run(tmp_path, "lane1", eight(), [], 600, play=True)
    top, h = UI.row(7, True, 8)
    assert h >= 18 and top + h <= UI.KB_LAB - 1, (top, h)
    names = {t for y, t in at(log, t0 - 100) if UI.row(0, True, 8)[0] <= y < top + h}
    assert {"LEAD", "COUNTER", "CHORDS", "PAD", "BASS", "DRUMS", "FX", "ARP"} <= names, names
    assert UI.row(0, False, 8)[1] == 20 and UI.row(0, True, 6)[1] == 20


def test_109_2_each_lane_shows_its_coming_notes_a_silent_part_none(tmp_path):
    log, t0, im = shots(tmp_path, "lane2", [], [1000])
    assert lane(im[1000], 1), "part 2 plays bar 2: its notes are coming in its lane"
    assert not lane(im[1000], 3), "part 4 plays bar 4: nothing in its lane yet"


def test_109_3_the_lane_moves_while_playing_and_stays_still_when_stopped(tmp_path):
    log, t0, im = shots(tmp_path, "lane3", [], [800, 1300])
    assert lane(im[800], 1) != lane(im[1300], 1), "the notes slide toward the playhead"
    log, t0, im = shots(tmp_path, "lane3s", [(500, "btn 12")], [900, 1600])
    assert lane(im[900], 1) == lane(im[1600], 1), "stopped: the lane holds still"


def test_109_4_the_part_being_recorded_shows_red(tmp_path):
    keys = [(3000 + i * 250, f"keys {0x10 if i % 2 == 0 else 0}") for i in range(8)]
    steps = [(100, "enc 2 2"), (250, "btn 13")] + keys          # (part 3, PAD: teal, nothing like red)
    log, t0, im = shots(tmp_path, "lane4", steps, [200, 4600])
    red = lambda img, r: [p for p in lane(img, r, right=False) + lane(img, r)
                          if p[2][0] > 150 and p[2][0] > 2 * p[2][1] and p[2][0] > 2 * p[2][2]]
    assert not red(im[200], 2), "before REC: part 3 in its own colour"
    assert red(im[4600], 2), "recording part 3: its lane in red"
    assert not red(im[4600], 1), "the other parts keep their colours"


def test_109_5_slim_header_name_and_seconds_left(tmp_path):
    (log, _), t0 = run(tmp_path, "lane5", turns(), [], 3500, play=True)
    raw = [(ms, y, x, t) for ms, y, x, c, t in screen_raw(log) if ms >= t0 - 100 and y < 22]
    assert [t for ms, y, x, t in raw if y == UI.PCHIP and t == "PLAY"], raw[:6]
    assert [t for ms, y, x, t in raw if y == UI.TITLE and t == "turns"], raw[:6]
    left = [int(m[1]) * 60 + int(m[2]) for ms, y, x, t in raw if x > 150 and (m := re.fullmatch(r"-(\d+):(\d\d)", t))]
    left = [v for i, v in enumerate(left) if not i or v != left[i - 1]]
    assert len(left) >= 3 and left == sorted(left, reverse=True), left


def test_109_6_new_song_three_slim_lines_and_eight_parts_whole(tmp_path):
    log, _ = run_host(script(tmp_path, "lane6", ["100 btn 9", "400 enc 2 4"], 900))
    s = [(y, t) for ms, y, x, c, t in screen_raw(log) if ms >= 100]
    lines = [t for y, t in s if y in (UI.NS_STYLE, UI.NS_COUNT, UI.NS_LEN) and t]
    assert lines and not [t for t in lines if t.endswith("..")], lines
    assert [t for t in lines if re.fullmatch(r"\d+ BARS \xb7 \d+:\d\d", t)], lines
    parts = [t for y, t in s if y in {UI.ns(i) for i in range(8)} and re.match(r"\d ", t)]
    assert parts and not [t for t in parts if t.endswith("..")], parts
