"""US-79 (decision 106): the FM-1's own styles after text2midi's 12 on the STYLE knob (host mode). Their data lives in
tools/fm1_kb (never text2midi's copied knowledge base), merged into firmware/gen/t2m_kb.h by tools/t2m_kb.py; the
composing itself (every mood, key, length; palettes; arc; morph; text2midi's 12 unchanged) is tests/styles_test.c."""
import sys
from conftest import ns_at, APP, UI
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import BTN, ENC, loud, seeds
from test_browse import cats
from test_feel import compose, palette, KEYS, ROLES

sys.path.insert(0, str(APP / "tools"))
import t2m_kb  # noqa: E402
from fm1c.piece import decode  # noqa: E402

NEW = ["AMBIENT", "DNB", "RNB", "AFRO", "SYNTHWV", "CHIP"]


def test_79_9_fm1_styles_live_apart_from_text2midis_data():
    """text2midi's knowledge base (what studio-cli and test_gen's briefs know) has its 12 styles and 10 progressions
    alone; tools/fm1_kb adds 6 styles after them, each id new, every groove / progression / mode it names there"""
    kb, kall = t2m_kb.load(), t2m_kb.load_all()
    assert sorted(s for s, _ in t2m_kb.STYLES) == sorted(kb["styles"]) and len(kb["styles"]) == 12
    assert not any(k.startswith(("fm1.", "groove.fm1", "prog.fm1")) for kind in kb.values() for k in kind)
    assert len(kb["progressions"]) == 10 and list(kall["progressions"])[:10] == list(kb["progressions"])
    assert [n for _, n in t2m_kb.FM1_STYLES] == NEW
    for sid, name in t2m_kb.FM1_STYLES:
        st = kall["styles"][sid]
        assert st.get("fm1") and len(name) <= 7 and 2 <= len(st["form"]) <= 8
        assert kall["grooves"][st["feel"]].get("fm1") and all(p in kall["progressions"] for p in st["progressions"])
        assert {t2m_kb.mood_of(kall, st)} <= {"MAJ", "MIN"}
        assert t2m_kb.progression_for(kall, st, "MAJ").startswith("prog.fm1") and t2m_kb.progression_for(kall, st, "MIN").startswith("prog.fm1")
    data = APP / "studio/engine/crates/t2m-core/data"
    assert not any("fm1" in f.read_text() for f in data.rglob("*.ron"))


def test_79_2_style_knob_new_styles_after_the_12_then_empty_last_style_kept(tmp_path):
    """SELECT from POP: +12 AMBIENT .. +17 CHIP, +18 EMPTY; CHIP composed, NEW SONG opens on it after a power cycle;
    TECHNO (index 3, as in v31) composed after it: NEW SONG on TECHNO"""
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} 12")] + \
            [(200 + 100 * k, f"enc {ENC['STYLE']} 1") for k in range(6)] + \
            [(900, f"enc {ENC['STYLE']} -1"), (1000, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "sty2", steps, 1500, flash=flash)
    assert (UI.NS_STYLE, "AMBIENT") in ns_at(log, t0 + 100, t0 + 199)
    for k, name in enumerate(NEW[1:] + ["EMPTY"]):
        assert (UI.NS_STYLE, name) in ns_at(log, t0 + 200 + 100 * k, t0 + 299 + 100 * k), name
    assert (UI.NS_STYLE, "CHIP") in ns_at(log, t0 + 900, t0 + 999)
    assert [t for y, t in at(log, t0 + 1000, t0 + 1099) if y == UI.FOOT][0].startswith("CHIP ")
    log, t0 = run(tmp_path, "sty2b", [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} -14"),
                                      (200, f"btn {BTN['PLAY']}")], 400, flash=flash)   # (power off, on)
    assert (UI.NS_STYLE, "CHIP") in ns_at(log, t0, t0 + 99)
    assert (UI.NS_STYLE, "TECHNO") in ns_at(log, t0 + 100, t0 + 199)
    log, t0 = run(tmp_path, "sty2c", [(0, f"btn {BTN['SAVE']}")], 100, flash=flash)
    assert (UI.NS_STYLE, "TECHNO") in ns_at(log, t0, t0 + 99)


def test_79_10_each_new_style_composed_on_the_fm1_is_gen_hosts_from_its_palette_and_plays(tmp_path, host_bin, gen_host):  # noqa: F811
    cs = cats(tmp_path)
    for k, name in enumerate(NEW):
        style = 12 + k
        d = tmp_path / name
        d.mkdir()
        log, t0, flash = compose(d, f"sty3_{name}", style)
        made = [t for y, t in at(log, t0 + 200, t0 + 400) if y == UI.FOOT and " BPM " in t][0]   # "DNB A MIN 174 BPM 8 BARS"
        nm, tonic, mood, tempo, _, bars = made.split()[:6]
        assert nm == name
        (full, raw), = pulled(d, host_bin, flash).items()
        seed = seeds(log)[int(full.split()[1])]
        case = (style, int(mood == "MIN"), KEYS.index(tonic), int(tempo), int(bars), ROLES, seed, "fm1")
        c, said = make_c(gen_host, d, case, full)
        assert c == raw, said                                                     # the FM-1 keeps feel.c's piece
        p = decode(raw)
        pal = palette(style)
        for ch in p.channels:
            slot = "kit" if ch.role in ("drums", "percussion") else ch.role
            assert ch.sound in pal[slot], (name, ch.role, ch.sound, pal[slot])   # from its own palette
            assert ch.notes, (name, ch.role)
        got = {ch.role: ch.sound for ch in p.channels}
        assert cs[got["lead"]][0] != cs[got["chords"]][0], (name, cs[got["lead"]], cs[got["chords"]])
        if name != "AMBIENT":                                                     # (AMBIENT's 8 bars open quiet)
            assert loud(f"sty3_{name}", t0 + 600, t0 + 2400) > 1000, name


# ---- US-81 (decision 108): SELECT's STYLE list is a ring: one left of POP is EMPTY, one right of EMPTY is POP ----
RING = ["POP", "ROCK", "HOUSE", "TECHNO", "TRAP", "BOOMBAP", "LOFI", "FUNK", "JAZZ", "REGGAE", "BOSSA", "CINEMA"] + NEW + ["EMPTY"]


def style_in(log, a, b):
    """the last STYLE the NEW SONG screen drew from a to b (ms after t0)"""
    got = [t for y, t in ns_at(log, a, b) if y == UI.NS_STYLE]
    return got[-1] if got else None


def test_81_1_style_wraps_both_ways_left_of_pop_is_empty_right_of_empty_is_pop(tmp_path):
    steps = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} -1"), (200, f"enc {ENC['STYLE']} -1"),
             (300, f"enc {ENC['STYLE']} -1"), (400, f"enc {ENC['STYLE']} 2"), (500, f"enc {ENC['STYLE']} 1"),
             (600, f"enc {ENC['STYLE']} 1")]
    log, t0 = run(tmp_path, "wrap1", steps, 700)
    want = ["POP", "EMPTY", "CHIP", "SYNTHWV", "EMPTY", "POP", "ROCK"]
    got = [style_in(log, t0 + 100 * k, t0 + 99 + 100 * k) for k in range(len(want))]
    assert got == want
    assert (UI.NS_COUNT, "A BLANK GRID") in ns_at(log, t0 + 100, t0 + 199)          # EMPTY, reached by the wrap, is EMPTY


def test_81_2_hostile_forty_odd_turns_both_ways_and_huge_ones_land_on_the_ring(tmp_path):
    """19 single detents left from POP (all the way round), 19 right, then +40, -40, +99, -99, -5: each lands where
    the ring says (never stuck at an end, never off it)"""
    turns = [-1] * 19 + [1] * 19 + [40, -40, 99, -99, -5]
    steps = [(0, f"btn {BTN['SAVE']}")] + [(80 * (k + 1), f"enc {ENC['STYLE']} {d}") for k, d in enumerate(turns)]
    log, t0 = run(tmp_path, "wrap2", steps, 80 * (len(turns) + 1) + 100)
    at_ = 0
    for k, d in enumerate(turns):
        at_ = (at_ + d) % len(RING)
        assert style_in(log, t0 + 80 * (k + 1), t0 + 80 * (k + 2) - 1) == RING[at_], (k, d)
    assert at_ == RING.index("RNB")


def test_81_3_a_style_reached_by_wrapping_is_kept_as_the_last_empty_never_is(tmp_path):
    """CHIP reached left from POP and composed: after a power cycle NEW SONG opens on CHIP; turned on round past
    EMPTY to POP and cancelled: CHIP still (only a composed style is kept)"""
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "wrap3", [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} -2"), (200, f"btn {BTN['PLAY']}")],
                  600, flash=flash)
    assert style_in(log, t0 + 100, t0 + 199) == "CHIP"
    assert [t for y, t in at(log, t0 + 200, t0 + 299) if y == UI.FOOT][0].startswith("CHIP ")
    log, t0 = run(tmp_path, "wrap3b", [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} 1"), (200, f"enc {ENC['STYLE']} 1"),
                                       (300, f"btn {BTN['HOME']}")], 400, flash=flash)   # (power off, on)
    assert [style_in(log, t0 + 100 * k, t0 + 99 + 100 * k) for k in range(3)] == ["CHIP", "EMPTY", "POP"]
    log, t0 = run(tmp_path, "wrap3c", [(0, f"btn {BTN['SAVE']}")], 100, flash=flash)
    assert style_in(log, t0, t0 + 99) == "CHIP"
