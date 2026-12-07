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

ROLES = ["lead", "counter", "chords", "pad", "bass", "drums", "fx", "arp"]


def test_107_1_no_grey_text_every_colour_13_to_1_on_pure_black():
    bg = colour("C_BG")
    assert bg == (0, 0, 0), bg
    for n in ("C_TXT", "C_SUB", "C_LAB", "C_ACC"):
        c = colour(n)
        assert ratio(c, bg) >= (11 if n == "C_ACC" else 13), (n, c, ratio(c, bg))   # (amber 11.5:1, past AAA's 7)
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
                  if t.endswith("..") and (y in fixed or (y in (UI.CHIP, UI.PCHIP) and x == 13))})
    assert not cut, cut
    played = [t for ms, y, x, c, t in screen_full(log) if ms <= shots["2-player-playing"] and y in (UI.TITLE, UI.TITLE + 1, UI.RIGHT) and 13 < x < 100]
    assert "funk classic suite" in played, played[-5:]


def eight():
    chans = [Channel(r, [Note(b * 96, 48 + k * 3, 80, 90) for b in range(16)]) for k, r in enumerate(ROLES)]
    return encode(Piece("eight", 1200, 8 * 384, chans, [Section(0, "A"), Section(4 * 384, "B")], (0, 1)))


def test_107_4_eight_parts_all_in_sight_whatever_is_picked(tmp_path):
    """(US-109, the user: "make all PARTS 8 to fit in one, no need of scrolling") every part's row, whichever is picked"""
    steps = [(200, "enc 0 7"), (1000, "enc 0 -7")]
    (log, _), t0 = run(tmp_path, "all8", eight(), steps, 1400)
    names = [r.upper() for r in ROLES]
    for a, b in ((-100, 190), (200, 990), (1000, 1390)):   # (opened, part 8 picked, back to part 1)
        s = {t for y, t in at(log, t0 + a, t0 + b) if UI.row(0, True, 8)[0] <= y < 188}
        assert set(names) <= s, (a, sorted(s))


def test_107_5_every_status_line_fits_the_footer_at_the_larger_size():
    fits()
