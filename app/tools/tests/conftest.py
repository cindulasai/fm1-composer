import subprocess, wave, struct
from pathlib import Path
import pytest

APP = Path(__file__).resolve().parents[2]


def run_host(script, *cflags, env=None):
    """Run COMPOSER in host mode (a script name, or the path of a .txt); return (log text, wav path)."""
    import os
    r = subprocess.run(["sh", str(APP / "tests/host_e2e.sh"), str(script), *cflags], capture_output=True, text=True,
                       env={**os.environ, **(env or {})})
    assert r.returncode == 0, r.stderr
    name = Path(str(script)).stem
    return (APP / f"build/host/{name}.log").read_text(), APP / f"build/host/{name}.wav"


def screen(log):
    """The SCREEN lines of a host log: [(ms, y, text)]."""
    import re
    return [(ms, y, txt) for ms, y, _, _, txt in screen_full(log)]


def screen_raw(log):
    """[(ms, y, x, colour RGB565, text)] exactly as drawn"""
    import re
    return [(int(m[1]), int(m[2]), int(m[3]), int(m[4], 16), m[5])
            for m in re.finditer(r"^ *(\d+) ms  SCREEN (\d+) (\d+) ([0-9A-F]{4}) ?(.*)$", log, re.M)]


def screen_full(log):
    """[(ms, y, x, colour RGB565, text)], a list row's text marked as the pick ("> name", ">1", ">REVERB") when it is
    drawn amber, else "  name", " 1", " REVERB": the screen read as rows of text (US-55 shows the pick by colour)"""
    out = []
    for ms, y, x, c, txt in screen_raw(log):
        on = c == UI.ACC
        if x == 18 and any(y == UI.lib(i) for i in range(UI.LIB_ROWS)) or x in (20, 136) and any(y == UI.ns(i) for i in range(8)):
            txt = ("> " if on else "  ") + txt
        elif x == 16 and 58 <= y < 188:
            txt = (">" if on else " ") + txt
        out.append((ms, y, x, c, txt))
    return out


def rgb565(r, g, b):
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


class UI:
    """firmware/src/ui.c's layout (US-55): the y (and x) each kind of text is drawn at, the colours that mean something"""
    CHIP, TITLE, RIGHT = 8, 4, 7               # the header: the screen's name in its chip, what is open, the figure
    KB_LAB, KB_VAL = 189, 203                  # the knob bar: labels over values, cells 60 px wide from x 2
    FOOT = 223                                 # the status line
    LIB_STATUS = 189                           # Library messages, above the controls
    LIB_CTRL_LAB, LIB_CTRL_VAL = 207, 221
    LIB_CTRL_COLOR = rgb565(136, 232, 205)
    POS, SECT = 4, 26                          # PLAYER (US-109): a new take / the pads said in the title's place; the pills
    ACC, TXT, SUB, DIM, REC, PLAY = (rgb565(255, 176, 32), rgb565(255, 255, 255), rgb565(240, 244, 255),
                                     rgb565(160, 215, 255), rgb565(255, 72, 72), rgb565(90, 170, 255))
    # (US-107: no grey text: TXT white, SUB a cool white, DIM = labels / inactive text, sky blue 13.7:1)
    # (US-103: TXT off-white, SUB brighter, DIM = inactive text is C_LAB (7.7:1), was C_DIM2 (86, 92, 104), now marks only)
    INK = rgb565(28, 20, 4)                    # text on an amber chip / pill (the playing section)
    LIB_ROWS = 4                               # four rows below the selected song's card
    LIB_LIST_Y = 92
    CARD_VAL, CARD_LAB, CARD_POS, CARD_TAG = 36, 55, 70, 72   # LIBRARY's card: figures, their names, N/M + size, hint
    EMPTY = 74                                 # MAKE A SONG
    NS_LINE = 25                               # NEW SONG (US-110): one line, `POP · C MAJOR · 0:17`, its LOOP / SONG /
    NS_PILL = 26                               # EVOLVE pill (y 26) at the right
    NS_HINT = 172                              # the parts' hint (fewer than 8 parts)
    NS_STYLE, NS_COUNT, NS_LEN = 33, 53, 73     # (virtual, ns_at: the line's style, key (or A BLANK GRID), N BARS · m:ss)
    ST_INFO, ST_LOOP = 141, 167                # STEPS: the cursor's step, the loop and swing (PLAY n at the right)

    @staticmethod
    def lib(i):                                # LIBRARY row i (from the top shown): the name at x 18, its size at x 180
        return UI.LIB_LIST_Y + 2 + 24 * i

    # (US-110) the PLAYER: no header (the user: "the top section items can be dynamically shown in the bottom"): every
    # PLAYER progress bar below the parts; REC keeps its header.
    PCHIP, PSECT, PLEFT = 5, 26, 24
    PROGRESS_Y = 172
    ADD_PART_H = 18
    PLAYER_TOP = 2

    @staticmethod
    def row(ch, sections=False, nch=4, evolve=False, rec=False):
        y0 = 26 if rec else UI.PLAYER_TOP
        end = UI.PROGRESS_Y - (UI.ADD_PART_H if nch < 8 else 0)
        top = y0 + (end - y0) * ch // nch
        return top, y0 + (end - y0) * (ch + 1) // nch - top

    @staticmethod
    def strip(ch, sections=False, nch=4, evolve=False):   # PLAYER part ch: role at x 30 (UI_S), its lane from x 100
        top, h = UI.row(ch, sections, nch, evolve)
        return top + int((h - 18) / 2)

    @staticmethod
    def badge(ch, sections=False, nch=4, evolve=False):   # PLAYER part ch's M / S, at x 228, at the lane's end
        top, h = UI.row(ch, sections, nch, evolve)
        return top + int((h - 18) / 2) + 2

    FX_CH, FX_SOUND, FX_LAB, FX_VAL, FX_KNOB = 33, 60, 98, 122, 176   # (US-89) FX: the channels, the sound, a cell's
                                               # name, value (large, amber), KNOBn; cells from x 2, 60 (FILTER 120) wide

    @staticmethod
    def ns(i):                                 # NEW SONG channel i: "N ROLE" at x 20, one column (US-110)
        return 45 + 18 * i


def knobs(log, t0=0, t1=1 << 30, rows=None):
    """the knob bar as last drawn in [t0, t1]: [(label, value)] x 4 ("" for an empty cell); rows: (label y, value y),
    LIBRARY's controls (UI.LIB_CTRL_LAB, UI.LIB_CTRL_VAL) since v2.0.0"""
    ly, vy = rows or (UI.KB_LAB, UI.KB_VAL)
    lab, val = [""] * 4, [""] * 4
    for ms, y, x, _, txt in screen_raw(log):
        if t0 <= ms <= t1 and y in (ly, vy) and (x - 2) % 60 == 0:
            if y == ly and x == 2:             # (every bar begins with cell 1: a new bar, empty cells logged as none)
                lab, val = [""] * 4, [""] * 4
            (lab if y == ly else val)[(x - 2) // 60] = txt
    return list(zip(lab, val))


def knob_bars(log, t0=0, t1=1 << 30):
    """every knob bar drawn in [t0, t1], in order: [[(label, value)] x 4]"""
    bars = []
    for ms, y, x, _, txt in screen_raw(log):
        if t0 <= ms <= t1 and y in (UI.KB_LAB, UI.KB_VAL) and (x - 2) % 60 == 0:
            if y == UI.KB_LAB and x == 2:
                bars.append([["", ""] for _ in range(4)])
            if bars:
                bars[-1][(x - 2) // 60][y == UI.KB_VAL] = txt
    return [[tuple(c) for c in b] for b in bars]


def step_lens(log, t0=0, t1=1 << 30):
    """STEPS' cursor step as each pass in [t0, t1] drew it: "LEN n  VEL n" (the knob bar), "  SLIDE" when its pill shows"""
    out, slide = [], {ms for ms, y, x, c, txt in screen_raw(log) if txt == "SLIDE" and UI.ST_INFO <= y < UI.ST_LOOP}
    by = {}
    for ms, y, x, _, txt in screen_raw(log):
        if t0 <= ms <= t1 and y == UI.KB_VAL and x in (62, 122):
            by.setdefault(ms, {})[x] = txt
    for ms in sorted(by):
        if set(by[ms]) == {62, 122}:
            out.append(f"LEN {by[ms][62]}  VEL {by[ms][122]}" + ("  SLIDE" if ms in slide else ""))
    return out


def lib_rows(log, t0=0, t1=1 << 30):
    """LIBRARY's rows as last drawn in [t0, t1]: [(picked, name)], top first (picked: drawn amber)"""
    rows = {}
    for ms, y, x, c, txt in screen_raw(log):
        if t0 <= ms <= t1 and x == 18 and any(y == UI.lib(i) for i in range(UI.LIB_ROWS)):
            if y == UI.lib(0):
                rows = {}
            rows[y] = (c == UI.ACC, txt)
    return [rows[k] for k in sorted(rows)]


def lib_card(log, t0=0, t1=1 << 30):
    """(US-68) LIBRARY's card for the picked piece as last drawn in [t0, t1]: {"PARTS": "6", "BARS": .., "BPM": ..,
    "LENGTH": "0:36", "pos": "2/3", "kb": "3 KB", "hint": "ALGORITHM PAGE", "unreadable": bool, "tags": ["LONG"] (the
    pill beside the picked row's name: LONG / MADE HERE)}; {} when none drawn"""
    card, draws = {}, {}
    rows = {UI.lib(i) for i in range(UI.LIB_ROWS)}
    for ms, y, x, c, txt in screen_raw(log):
        if t0 <= ms <= t1 and (y in (UI.CARD_VAL, UI.CARD_LAB, UI.CARD_POS, UI.CARD_TAG, UI.CARD_VAL + 8) or y in rows
                               or y - 3 in rows):
            draws.setdefault(ms, []).append((y, x, c, txt))
    for ms in sorted(draws):
        got = draws[ms]
        if not any(y == UI.CARD_POS for y, x, c, t in got):
            continue                                                    # (the card is drawn whole, with N/M)
        vals = sorted((x, t) for y, x, c, t in got if y == UI.CARD_VAL)
        labs = sorted((x, t) for y, x, c, t in got if y == UI.CARD_LAB)
        card = dict(zip([t for _, t in labs], [t for _, t in vals]))
        pos = sorted((x, t) for y, x, c, t in got if y == UI.CARD_POS)
        card["pos"], card["kb"] = pos[0][1], pos[1][1] if len(pos) > 1 else ""
        card["hint"] = " ".join(t for x, t in sorted((x, t) for y, x, c, t in got if y == UI.CARD_TAG))
        card["unreadable"] = any(t == "DETAILS UNREADABLE" for y, x, c, t in got)
        on = [y for y, x, c, t in got if x == 18 and y in rows and c == UI.ACC]
        card["tags"] = [t for y, x, c, t in got if on and y == on[0] + 3 and x > 100]
    return card


def wav_frames(path):
    with wave.open(str(path)) as w:
        assert w.getframerate() == 44100 and w.getnchannels() == 2 and w.getsampwidth() == 2
        data = w.readframes(w.getnframes())
    return struct.unpack(f"<{len(data)//2}h", data)


@pytest.fixture
def host():
    return run_host


@pytest.fixture(scope="session")
def pw_browser():
    """one headless Chromium for every browser test (Playwright's sync API allows one per process)"""
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        b = p.chromium.launch()
        yield b
        b.close()


import re as _re
LEFT = _re.compile(r"-\d+:\d\d")                # (US-99) the seconds left, on the position row: not the position


def fx_steps(t, n):
    """(US-109) script lines that show each of n parts' sounds: FX at t (the picked part, which should be part 1), then
    SELECT +1 every 100 ms; read them with fx_sounds. The PLAYER's rows name the role, the sound is on FX and the card"""
    return [f"{t} btn 2"] + [f"{t + 100 * k} enc 0 1" for k in range(1, n)]


def fx_sounds(log, t, n):
    """the sound FX showed for each part after fx_steps(t, n): [name or None]"""
    out = []
    for k in range(n):
        got = [txt for ms, y, txt in screen(log) if t + 100 * k <= ms < t + 100 * k + 100 and y == UI.FX_SOUND and txt]
        out.append(got[-1] if got else None)
    return out


def playing_section(log, a=0, b=10 ** 9):
    """(US-110) the PLAYER's section, each time it changes (host mode logs it; the footer flashes it): [(ms, "INTRO")]"""
    ev = [(int(m[1]), m[2]) for m in _re.finditer(r"^ *(\d+) ms  SECTION \d+ (.*)$", log, _re.M)]
    return [(a, t) for ms, t in ev if ms < a][-1:] + [(ms, t) for ms, t in ev if a <= ms <= b]   # (the one at a, then each)


def ns_at(log, a, b=10 ** 9):
    """(US-110) NEW SONG's texts in [a, b] as screen() gives them, plus its one line read back into the three it was
    before: (NS_STYLE, "POP"), (NS_COUNT, "C MAJOR" / "A BLANK GRID"), (NS_LEN, "8 BARS · 0:17": the bars from the
    knob bar's LENGTH, the time from the line), and the LOOP / SONG / EVOLVE pill as (NS_LEN, "EVOLVE")"""
    out = [(y, t) for ms, y, t in screen(log) if a <= ms <= b]
    bars = dict(knobs(log, 0, b)).get("LENGTH", "")
    for y, t in list(out):
        if y == UI.NS_LINE and t:
            p = t.split(" \xb7 ")
            out.append((UI.NS_STYLE, p[0]))
            if len(p) > 1: out.append((UI.NS_COUNT, p[1]))
            if len(p) > 2: out.append((UI.NS_LEN, f"{bars} BAR{'' if bars == '1' else 'S'} \xb7 {p[2]}"))
        elif y == UI.NS_PILL and t in ("LOOP", "SONG", "EVOLVE"):
            out.append((UI.NS_LEN, t))
    return out


def named(log, name, a=0, b=10 ** 9):
    """(US-110) the PLAYER names the piece: no header, so on the footer: its name as it opens (4 s), or a line naming
    it (`LIVE: beta`, `NEXT: beta`)"""
    return any(a <= ms <= b and y == UI.FOOT and (t == name or t.startswith(name + " \xb7 ") or t.endswith((" " + name, ": " + name)))
               for ms, y, t in screen(log)) or any(a <= int(m[1]) <= b and m[2] == name for m in _re.finditer(r"^ *(\d+) ms  TITLE (.*)$", log, _re.M))
    # (a line to act on, `EMPTY: FILL WITH STEPS / REC`, keeps the footer: host mode logs the name opened)


def chips(log, a, b=10 ** 9):
    """the screens' chips drawn in [a, b] (LIBRARY, NEW SONG, EDIT ...) and the PLAYER's mode (US-110: no chip; host mode
    logs it, the footer flashes a change): the one it was in at a, and each it changed to by b"""
    out = [t for ms, y, t in screen(log) if a <= ms <= b and y in (UI.CHIP, UI.PCHIP)]
    ev = [(int(m[1]), m[2]) for m in _re.finditer(r"^ *(\d+) ms  MODE (\w+)$", log, _re.M)]
    before = [m for ms, m in ev if ms < a]
    return out + before[-1:] + [m for ms, m in ev if a <= ms <= b]
