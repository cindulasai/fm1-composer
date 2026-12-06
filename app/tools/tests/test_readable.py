"""US-103 (the user, 2026-12-06: "come up with clear font and bright text on the fm1 device.. the composer is so hard on
the eyes.. my eyes are straining"). Easy on the eyes, held to numbers: every colour text is drawn in reads at least
7:1 on the screen's background (WCAG 2 AAA for normal text; the labels were 2.9:1) and 4.5:1 on the lifted card, the
main text is off-white, not pure white (glare on black); no font thinner than weight 550 and the two small ones heavier
than before (thin strokes blur on a 1.54" LCD); every status line fits the footer whole in the font it falls back to."""
import re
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
