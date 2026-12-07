"""US-107 (the user, 2026-12-06: "make it more bright and crystal clear fonts and utilize all the real estate .. to show
larger text.. the screen is so tiny .. no grey colors pls"). Black, white, sky blue; fonts 13..36 px; nothing cut."""
import re, sys
from conftest import APP, UI, screen_raw as screen_full
from test_readable import colour, ratio, test_103_3_every_status_line_fits_the_footer_whole as fits
from test_look import tour
from test_ui import at
from test_channels import run

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, Section, encode  # noqa: E402

ROLES = ["lead", "counter", "chords", "pad", "bass", "drums", "perc", "arp"]


def test_107_1_no_grey_text_every_colour_13_to_1_on_pure_black():
    bg = colour("C_BG")
    assert bg == (0, 0, 0), bg
    for n in ("C_TXT", "C_SUB", "C_LAB", "C_ACC"):
        c = colour(n)
        assert ratio(c, bg) >= 13, (n, c, ratio(c, bg))
        assert not (max(c) - min(c) <= 12 and max(c) < 250), (n, c, "grey")


def test_107_2_the_fonts_13_15_19_26_36_px():
    src = (APP / "tools/gen_ui_font.py").read_text()
    fonts = {n: (int(px), int(w)) for n, px, w in re.findall(r'\("(UI_\w+)", (\d+), (\d+), 0\)', src)}
    assert {n: px for n, (px, _) in fonts.items()} == {"UI_XS": 13, "UI_S": 15, "UI_M": 19, "UI_L": 26, "UI_XL": 36}, fonts
    assert fonts["UI_XS"][1] >= 650, fonts


def test_107_3_the_tour_draws_no_fixed_text_cut(tmp_path):
    log, shots = tour(tmp_path)
    fixed = {UI.KB_LAB, UI.KB_VAL, UI.FOOT, UI.FX_LAB, UI.FX_KNOB}
    cut = sorted({(y, x, t) for ms, y, x, c, t in screen_full(log)
                  if t.endswith("..") and (y in fixed or (y == UI.CHIP and x == 13))})
    assert not cut, cut
    played = [t for ms, y, x, c, t in screen_full(log) if ms <= shots["2-player-playing"] and y in (UI.TITLE, UI.RIGHT) and 13 < x < 100]
    assert "funk classic suite" in played, played[-5:]


def eight():
    chans = [Channel(r, [Note(b * 96, 48 + k * 3, 80, 90) for b in range(16)]) for k, r in enumerate(ROLES)]
    return encode(Piece("eight", 1200, 8 * 384, chans, [Section(0, "A"), Section(4 * 384, "B")], (0, 1)))


def test_107_4_eight_parts_the_list_scrolls_to_the_picked_one(tmp_path):
    steps = [(200, "enc 0 7"), (600, "enc 0 1"), (1000, "enc 0 -8")]
    (log, _), t0 = run(tmp_path, "scroll8", eight(), steps, 1400)
    rows = lambda a, b: [t for y, t in at(log, t0 + a, t0 + b) if UI.strip(0, True) <= y <= UI.strip(4, True)]
    s = rows(200, 590)
    assert "ARP" in s and "LEAD" not in s, s                    # part 8 picked: in sight, part 1 scrolled off
    assert "+ NEW PART" in rows(600, 990), rows(600, 990)        # one more: the add row
    s = rows(1000, 1390)
    assert "LEAD" in s and "+ NEW PART" not in s, s              # back to part 1


def test_107_5_every_status_line_fits_the_footer_at_the_larger_size():
    fits()
