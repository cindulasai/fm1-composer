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
    # (replaced by 107.1: the user asked for white, "no grey colors"; off-white is gone)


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
# PLAYER's pills and title, EVOLVE's lines, a knob value, a help row, long names); look/text_v52.json: what
# the v52 firmware drew on each (first: before US-103, git 3e745eb), by time and 8 px row band (a line may drop to a smaller font,
# a row lower). Every text there must still be drawn whole, or cut no shorter. Changed on purpose since: the FX
# footer (US-105), SAVES WHEN STOPPED (US-104: SAVE keeps at once).
import json  # noqa: E402
from conftest import run_host  # noqa: E402

LOOK_TEXT = APP / "tests/scripts/look_text"
CHANGED = {"FX NEXT PAGE \xb7 SELECT CHANNEL", "SAVES WHEN STOPPED",
           "LIBRARY EMPTY", "push pieces with fm1c", "or SAVE: NEW SONG"}


def drawn(name):
    log, _ = run_host(LOOK_TEXT / f"{name}.txt")
    g = {}
    for m in re.finditer(r"^ *(\d+) ms  SCREEN (\d+) (\d+) ([0-9A-F]{4}) ?(.*)$", log, re.M):
        g.setdefault(f"{m[1]} {int(m[2]) // 8}", []).append(m[5])
    return g


# (US-107 / US-109, decisions 133 and 135: the user asked these off the screen or reworded; each still said elsewhere)
REMOVED = [re.compile(p) for p in (
    r"\d+ PIECES?",                   # Library count now says SONG or SONGS
    r"\d+:\d",                        # bar:beat on the position row (the row is gone; the seconds left stay, in the header)
    r"ENV AGAIN",                      # the position row's hint: now `PLAYING \xb7 ENV AGAIN` on the status line
    r"NEXT IN \d+ BARS?", r"THE [A-Z]+",   # EVOLVE's two-part card: now one line, `CHORDS IN 2 BARS`
    r"\d+:\d\d",                       # the time row's time played (the seconds left stay)
    r"\d+ BARS?  \d+:\d\d",             # NEW SONG's length: now `8 BARS \xb7 0:17`
)]


def removed(t):
    return any(p.fullmatch(t) for p in REMOVED)


def lost(before, now):
    """the texts drawn before but now gone or cut shorter, wherever on the screen they are now (US-109 moved most):
    [(at, before, now or None)], at = "ms ybucket" as recorded, compared with everything drawn at that ms"""
    out, by_ms = [], {}
    for at, ts in now.items():
        by_ms.setdefault(at.split()[0], []).extend(ts)
    for at, olds in before.items():
        if any(t.endswith(" KB FREE") for t in olds):   # replaced by an empty Library footer
            continue
        news = by_ms.get(at.split()[0], [])
        for t in olds:
            if t in news or t in CHANGED or removed(t):
                continue
            if t == "REC" and at.split()[1] == "28":   # (v2.0.0: LIBRARY's MIDI OUT hint left its bottom row; HOLD HOME lists it)
                continue
            stem = t[:-2] if t.endswith("..") else t
            longer = [u for u in news if u.startswith(stem) or (u.endswith("..") and len(u) >= len(t) and stem.startswith(u[:-2]))]
            if not longer:
                out.append((at, t, [u for u in news if u[:2] == t[:2]] or None))
    return out


@pytest.mark.parametrize("name", sorted(p.stem for p in LOOK_TEXT.glob("*.txt")))
def test_106_2_no_text_cut_shorter_or_gone_since_the_v52_baseline(name):
    """(re-baselined at v52, decisions 133 / 135 / 136: the PLAYER's layout moved on purpose; look/text_v52.json is what
    v52 draws on each script, nothing cut but three made-up names wider than any box)"""
    before = json.loads((APP / "tools/tests/look/text_v52.json").read_text())[name]
    gone = lost(before, drawn(name))
    assert not gone, gone[:12]


def test_106_1_the_players_whole_title():
    """(US-110: no pills, no header) the playing song's title drawn whole, on the footer as it opens"""
    tour = drawn("tour")
    assert any("funk classic suite" in v for v in tour.values()), "the playing song's whole title"


def test_106_3_chromatic_cut_no_shorter_than_before():
    vals = {t for v in drawn("l24four").values() for t in v if t.startswith("CHROM")}
    assert vals and all(t in ("CHROMATIC", "CHROMA") or (t.endswith("..") and len(t) >= len("CHROMA..")) for t in vals), vals
    assert not [t for t in vals if t.endswith("..")], ("US-109: whole in the knob cell", vals)
