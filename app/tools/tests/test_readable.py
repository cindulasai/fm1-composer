"""US-103 (the user, 2026-12-06: "come up with clear font and bright text on the fm1 device.. the composer is so hard on
the eyes.. my eyes are straining"). Easy on the eyes, held to numbers: every colour text is drawn in reads at least
7:1 on the screen's background (WCAG 2 AAA for normal text; the labels were 2.9:1) and 4.5:1 on the lifted card, the
main text is off-white, not pure white (glare on black); no font thinner than weight 550 and the two small ones heavier
than before (thin strokes blur on a 1.54" LCD); every status line fits the footer whole in the font it falls back to."""
import re
import pytest
from conftest import APP

UI = (APP / "firmware/src/ui.c").read_text()
COMPOSER = (APP / "firmware/src/composer.c").read_text()
FONT_H = (APP / "firmware/gen/ui_font.h").read_text()


def colour(name):
    m = re.search(r"#define %s RGB\((\d+), (\d+), (\d+)\)" % name, UI)
    return tuple(int(x) for x in m.groups())


def lum(c):
    v = [x / 255 for x in c]
    v = [x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4 for x in v]
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]


def ratio(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def test_103_1_every_text_colour_7_to_1_on_the_background_main_text_off_white():
    bg, lift = colour("C_BG"), colour("C_LIFT")
    used = set(re.findall(r"u_text\([^;]*?\b(C_[A-Z0-9]+)\b", UI))
    assert {"C_TXT", "C_SUB", "C_LAB", "C_ACC"} <= used, used
    for name in sorted(used - {"C_INK"}):                         # (C_INK: dark text on the amber pill, below)
        c = colour(name)
        assert ratio(c, bg) >= 7.0 and ratio(c, lift) >= 4.5, (name, round(ratio(c, bg), 1), round(ratio(c, lift), 1))
    assert ratio(colour("C_INK"), colour("C_ACC")) >= 7.0
    assert "C_DIM2" not in used, "C_DIM2 (2.9:1) is for marks, never text"
    assert max(colour("C_TXT")) < 240, "off-white: pure white glares on black"


def test_103_2_no_thin_strokes_the_small_fonts_heavier():
    src = (APP / "tools/gen_ui_font.py").read_text()
    fonts = re.findall(r'\("(UI_\w+)", (\d+), (\d+), (\d+)\)', src)
    assert {f[0] for f in fonts} == {"UI_XS", "UI_S", "UI_M", "UI_L", "UI_XL"}, fonts
    f = {n: (int(px), int(w)) for n, px, w, _ in fonts}
    assert all(w >= 550 and px >= 11 for px, w in f.values()), f
    assert f["UI_XS"][1] >= 650 and f["UI_S"][1] >= 550, f       # (were 600 and 500)
    for name, px, w, track in fonts:                              # and the generated header is that font
        assert f"/* {px} px, weight {w}, spacing +{track} */" in FONT_H, name


def adv(name):
    m = re.search(r"static const uint8_t %s_ADV\[\d+\] = \{([^}]*)\}" % name, FONT_H)
    return [int(x) for x in m[1].replace("\n", " ").split(",")]


def test_103_3_every_status_line_fits_the_footer_whole():
    a = adv("UI_XS")                                              # u_foot: UI_S, else UI_XS when longer than 232 px
    width = lambda s: sum(2 * a[0] if ch == "\x01" else a[ord(ch) - 32] for ch in s.replace("\\xC2\\xB7", "\x01"))
    lits = set(re.findall(r'set_status\("((?:[^"\\]|\\x[0-9A-F]{2})+)"\)', COMPOSER))
    lits |= {re.search(r'#define PF_HINT "([^"]+)"', COMPOSER)[1]}
    assert len(lits) > 40, len(lits)
    long = sorted((width(s), s) for s in lits if width(s) > 232)
    assert not long, long


# ------------------------------------------------------------------ US-106 ---
# The heavier fonts take nothing off the screen. tests/scripts/look_text: the scripts on which US-103 lost text (the
# PLAYER's pills and title, EVOLVE's lines, a knob value, a help row, long names); look/text_before_us103.json: what
# the firmware before US-103 (git 3e745eb) drew on each, by time and 8 px row band (a line may drop to a smaller font,
# a row lower). Every text there must still be drawn whole, or cut no shorter. Changed on purpose since: the FX
# footer (US-105), SAVES WHEN STOPPED (US-104: SAVE keeps at once).
import json  # noqa: E402
from conftest import run_host  # noqa: E402

LOOK_TEXT = APP / "tests/scripts/look_text"
CHANGED = {"FX NEXT PAGE \xb7 SELECT CHANNEL", "SAVES WHEN STOPPED"}


def drawn(name):
    log, _ = run_host(LOOK_TEXT / f"{name}.txt")
    g = {}
    for m in re.finditer(r"^ *(\d+) ms  SCREEN (\d+) (\d+) ([0-9A-F]{4}) ?(.*)$", log, re.M):
        g.setdefault(f"{m[1]} {int(m[2]) // 8}", []).append(m[5])
    return g


def lost(before, now):
    """the texts drawn before but now gone or cut shorter: [(at, before, now or None)]"""
    out = []
    for at, olds in before.items():
        news = now.get(at, [])
        for t in olds:
            if t in news or t in CHANGED:
                continue
            stem = t[:-2] if t.endswith("..") else t
            longer = [u for u in news if u.startswith(stem) or (u.endswith("..") and len(u) >= len(t) and stem.startswith(u[:-2]))]
            if not longer:
                out.append((at, t, [u for u in news if u[:2] == t[:2]] or None))
    return out


@pytest.mark.parametrize("name", sorted(p.stem for p in LOOK_TEXT.glob("*.txt")))
def test_106_2_no_text_cut_shorter_or_gone_since_before_us103(name):
    before = json.loads((APP / "tools/tests/look/text_before_us103.json").read_text())[name]
    gone = lost(before, drawn(name))
    assert not gone, gone[:12]


def test_106_1_the_players_four_pills_and_whole_title():
    tour = drawn("tour")
    assert any("4 verse2" in v for v in tour.values()), "the 4th section pill"
    assert any("funk classic suite" in v for v in tour.values()), "the playing song's whole title (UI_S when UI_M cuts it)"


def test_106_3_chromatic_cut_no_shorter_than_before():
    vals = {t for v in drawn("l24four").values() for t in v if t.startswith("CHROM")}
    assert vals and all(t == "CHROMATIC" or (t.endswith("..") and len(t) >= len("CHROMA..")) for t in vals), vals
