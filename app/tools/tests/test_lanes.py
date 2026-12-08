"""US-109 (the user, 2026-12-06: "check where most of the users eyes will point to most of the time.. its on the PARTS ..
fit in one screen to view all PARTS at once and also provide some kind of notes besides them like when it is playing
through the song .. it also helps while recording on a particular PART .. user can see the parts record in the loop
easily"). Every part on one screen, each with a lane of its notes going by; the part being recorded in red."""
import re
import pytest
from PIL import Image
from conftest import APP, UI, run_host, screen_raw
from test_channels import run
from test_lights import turns, BAR
from test_bright import eight
from test_ui import at, script
from fm1c.piece import Channel, Note, Piece, encode

LN_X, LN_W, LN_HEAD = 100, 124, 32              # ui.c: the lane's left, its width, the playhead from its left
REC_RGB = (255, 72, 72)


@pytest.mark.parametrize("nch", range(1, 9))
def test_player_rows_use_available_height(tmp_path, nch):
    roles = ["lead", "bass", "pad", "drums", "chords", "arp", "counter", "percussion"][:nch]
    names = [r.upper() if r != "percussion" else "PERC" for r in roles]
    song = encode(Piece("layout", 1200, 768, [Channel(r, [Note(0, 60, 192, 100)]) for r in roles]))
    steps = [(250, f"enc 0 {nch - 1}")] if nch > 1 else []
    (log, _), t0 = run(tmp_path, f"lane-layout-{nch}", song, steps + [(500, "shot")], 600)
    drawn = screen_raw(log)
    last = {text: y for ms, y, x, _, text in drawn if t0 - 100 <= ms <= t0 + 500 and x == 30 and text in names}
    assert set(last) == set(names)
    end = UI.PROGRESS_Y - (UI.ADD_PART_H if nch < 8 else 0)
    for i, name in enumerate(names):
        top = UI.PLAYER_TOP + (end - UI.PLAYER_TOP) * i // nch
        bottom = UI.PLAYER_TOP + (end - UI.PLAYER_TOP) * (i + 1) // nch
        assert abs(last[name] + 9 - (top + bottom) // 2) <= 7, (name, last[name], top, bottom)
    add = [y for ms, y, _, _, text in drawn if ms >= t0 - 100 and text == "+ NEW PART"]
    if nch < 8:
        assert add and min(add) == end
    else:
        assert not add
    im = Image.open(APP / f"build/host/lane-layout-{nch}-{t0 + 500}.ppm").convert("RGB")
    assert im.getpixel((230, end - 5)) != im.getpixel((0, end - 5)), "the last selected row reaches the bottom"


def lane(img, row, nch=4, sections=False, right=True, rec=False):
    """the lane's pixels unlike its row's background: [(x, y, rgb)], right of the playhead (or left of it)"""
    top, h = UI.row(row, sections, nch, rec=rec)
    bg = img.getpixel((232, top + h // 2))
    xs = range(LN_X + LN_HEAD + 2, LN_X + LN_W) if right else range(LN_X, LN_X + LN_HEAD - 1)
    return [(x, y, img.getpixel((x, y))) for y in range(top + 1, top + h - 1) for x in xs
            if max(abs(a - b) for a, b in zip(img.getpixel((x, y)), bg)) > 24]


def shots(tmp_path, name, steps, at_ms, play=True):
    (log, _), t0 = run(tmp_path, name, turns(), steps + [(ms, "shot") for ms in at_ms], max(at_ms) + 100, play=play)
    return log, t0, {ms: Image.open(APP / f"build/host/{name}-{t0 + ms}.ppm").convert("RGB") for ms in at_ms}


def test_109_1_eight_parts_fit_above_progress(tmp_path):   # US-110.2
    """(US-110: no header, no section pills) 8 parts and 2 sections: every part's row above the progress bar"""
    (log, _), t0 = run(tmp_path, "lane1", eight(), [], 600, play=True)
    top, h = UI.row(7, True, 8)
    assert h == 22 and top + h == UI.PROGRESS_Y and UI.row(0, True, 8)[0] == UI.PLAYER_TOP, (top, h)
    names = {t for y, t in at(log, t0 - 100) if UI.row(0, True, 8)[0] <= y < top + h}
    assert {"LEAD", "COUNTER", "CHORDS", "PAD", "BASS", "DRUMS", "FX", "ARP"} <= names, names
    assert UI.row(0, False, 4, rec=True) == (26, 32), "recording: under its REC header"


def test_109_2_each_lane_shows_its_coming_notes_a_silent_part_none(tmp_path):
    log, t0, im = shots(tmp_path, "lane2", [], [1000])
    assert lane(im[1000], 1), "part 2 plays bar 2: its notes are coming in its lane"
    assert not lane(im[1000], 3), "part 4 plays bar 4: nothing in its lane yet"


def test_109_3_the_lane_moves_while_playing_and_stays_still_when_stopped(tmp_path):
    log, t0, im = shots(tmp_path, "lane3", [], [800, 1300])
    assert lane(im[800], 1) != lane(im[1300], 1), "the notes slide toward the playhead"
    log, t0, im = shots(tmp_path, "lane3s", [(500, "btn 12")], [900, 1600])
    assert lane(im[900], 1) == lane(im[1600], 1), "stopped: the lane holds still"


def playhead(img):
    return max(x for x in range(51, 190) if min(img.getpixel((x, UI.PROGRESS_Y + 7))) > 240)


def test_song_progress_moves_and_resets_on_stop(tmp_path):
    log, t0, images = shots(tmp_path, "progress", [(3200, "btn 12")], [100, 2200, 3400, 4000])
    assert playhead(images[100]) < playhead(images[2200])
    times = {text for ms, y, x, _, text in screen_raw(log) if t0 <= ms < t0 + 3200 and y == UI.PROGRESS_Y + 1}
    assert {"0:01", "0:02", "-0:07", "-0:06"} <= times
    assert playhead(images[3400]) == playhead(images[4000]) == playhead(images[100])


def test_song_progress_tracks_active_section_loop(tmp_path):
    from test_sections import sect_song

    times = [2800, 3080, 3600]
    steps = [(3000, "btn 11")] + [(ms, "shot") for ms in times]
    (log, _), t0 = run(tmp_path, "progress-section", sect_song(), steps, 3700, play=True)
    assert "SECTION LOOP ON" in log
    before, loop, later = [playhead(Image.open(APP / f"build/host/progress-section-{t0 + ms}.ppm").convert("RGB"))
                           for ms in times]
    assert loop < before and loop < later


def test_109_4_the_part_being_recorded_shows_red(tmp_path):
    keys = [(3000 + i * 250, f"keys {0x10 if i % 2 == 0 else 0}") for i in range(8)]
    steps = [(100, "enc 2 2"), (250, "btn 13")] + keys          # (part 3, PAD: teal, nothing like red)
    log, t0, im = shots(tmp_path, "lane4", steps, [200, 4600])
    red = lambda img, r, rec=False: [p for p in lane(img, r, right=False, rec=rec) + lane(img, r, rec=rec)
                          if p[2][0] > 150 and p[2][0] > 2 * p[2][1] and p[2][0] > 2 * p[2][2]]
    assert not red(im[200], 2), "before REC: part 3 in its own colour"
    assert red(im[4600], 2, True), "recording part 3: its lane in red (US-110: under the REC header)"
    assert not red(im[4600], 1, True), "the other parts keep their colours"


def test_109_5_no_header_the_name_on_the_footer_as_it_opens(tmp_path):   # US-110.3
    """(US-110 replaces the slim header) nothing above the parts; the piece's name on the footer as it opens, for 4 s"""
    (log, _), t0 = run(tmp_path, "lane5", turns(), [], 5500, play=True)
    raw = [(ms, y, x, t) for ms, y, x, c, t in screen_raw(log) if ms >= t0 - 100]
    assert not [t for _, y, _, t in raw if y < UI.PLAYER_TOP and t], raw[:6]
    named = [ms for ms, y, x, t in raw if y == UI.FOOT and t == "turns"]
    assert named and named[0] <= t0 + 50, named
    later = [t for ms, y, x, t in raw if y == UI.FOOT and ms > named[0] + 3800]
    assert later and later[-1] != "turns", later


def test_109_6_new_song_one_slim_line_and_eight_parts_whole_in_one_column(tmp_path):   # US-110.4
    """(US-110 replaces the three lines: the user, "BOOMBAP and C MINOR 8 BARS hh:mm SEQ EVOLVE etc.. all of those
    should be reduced so that all 8 parts can fit"): one line `POP · C MAJOR · 0:17` and its pill; the 8 parts in
    one column, 18 px rows, every one whole"""
    log, _ = run_host(script(tmp_path, "lane6", ["100 btn 9", "400 enc 2 4"], 900))
    s = [(y, x, t) for ms, y, x, c, t in screen_raw(log) if ms >= 400]
    lines = [t for y, x, t in s if y == UI.NS_LINE and t]
    assert lines and all(re.fullmatch(r"[A-Z0-9 ]+ \xb7 [A-G]#? M[AI][JN]OR \xb7 \d+:\d\d", t) for t in lines), lines
    parts = [(y, x, t) for y, x, t in s if re.match(r"\d [A-Z]", t)]
    assert {t for *_, t in parts} >= {f"{i + 1} {r}" for i, r in enumerate(["DRUMS", "BASS", "CHORDS", "LEAD"])}, parts
    assert len({x for y, x, t in parts}) == 1, ("one column", sorted({x for y, x, t in parts}))
    assert sorted({y for y, x, t in parts}) == [UI.ns(i) for i in range(8)], sorted({y for y, x, t in parts})
    assert not [t for *_, t in parts if t.endswith("..")], parts
