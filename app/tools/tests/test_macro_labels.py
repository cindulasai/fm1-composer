"""US-78: SEL held in PLAYER on a piece composed here, the knob bar names the morph (US-77) and the macros (US-45):
DENSITY / CHORDS / ENERGY / SWING with their values, and the footer says PRESETS: GROOVE n/8 (until a turn says
something else; let go, the word it replaced comes back). A pushed piece SEL-held: PART / TEMPO / ENERGY / SWING as
before, no morph word anywhere. The labels are crisp: read off a 1x shot, every lit pixel inside its 60 px cell."""
import re
from conftest import APP, UI, knobs, run_host, screen_raw
from test_ui import at
from test_new_song import run, script
from test_edit_ui import song
from test_regen import BTN, ENC as RE_, TECHNO, foot

ENC = {**RE_, "PRESETS": 6}
EVID = APP.parent / "evidence/US-78"


def kb(log, a, b):
    k = knobs(log, a, b)
    return k[:2], k[2:]


def test_78_1_composed_piece_sel_held_the_knob_bar_reads_density_chords_energy_swing(tmp_path):
    steps = TECHNO + [(1000, f"btndown {BTN['SEL']}"), (1300, f"enc {ENC['KNOB1']} 2"), (1600, f"enc {ENC['KNOB2']} 1"),
                      (1900, f"enc {ENC['KNOB3']} 7"), (2200, f"btnup {BTN['SEL']}")]
    log, t0 = run(tmp_path, "mlab1", steps, 2600)
    before = foot(log, t0 + 300, t0 + 999)
    (k12, k34) = kb(log, t0 + 1000, t0 + 1299)
    assert k12[0] == ("DENSITY", "3/5") and k12[1][0] == "CHORDS" and re.fullmatch(r"1/\d+", k12[1][1]), k12
    assert k34 == [("ENERGY", "0"), ("SWING", "0")], k34
    assert foot(log, t0 + 1000, t0 + 1299) == ["PRESETS: GROOVE 1/8"]
    assert knobs(log, t0 + 1300, t0 + 1599)[0] == ("DENSITY", "5/5")                     # follows the turn
    assert re.fullmatch(r"2/\d+", knobs(log, t0 + 1600, t0 + 1899)[1][1])
    assert knobs(log, t0 + 1900, t0 + 2199)[2] == ("ENERGY", "+7")
    k = knobs(log, t0 + 2200, t0 + 2600)
    assert k[0] == ("PART 1", "DRUMS") or k[0][0].startswith("PART"), k                  # let go: PART / TEMPO again
    assert k[1][0] == "TEMPO" and k[2][0] == "VOICE", k
    assert before and "PRESETS: GROOVE 1/8" not in foot(log, t0 + 2200)


def test_78_2_groove_in_the_footer_follows_presets_and_a_plain_press_and_release_gives_the_word_back(tmp_path):
    steps = TECHNO + [(1000, f"btndown {BTN['SEL']}"), (1300, f"btnup {BTN['SEL']}"),
                      (1600, f"btndown {BTN['SEL']}"), (1700, f"enc {ENC['PRESETS']} 1"), (1800, f"btnup {BTN['SEL']}"),
                      (2400, f"btndown {BTN['SEL']}"), (2700, f"btnup {BTN['SEL']}")]
    log, t0 = run(tmp_path, "mlab2", steps, 3000)
    was = foot(log, t0 + 300, t0 + 999)[-1]
    assert foot(log, t0 + 1000, t0 + 1299) == ["PRESETS: GROOVE 1/8"]
    back = [t for t in foot(log, t0 + 1300, t0 + 1599) if not t.startswith("SECTION ")]   # (US-110: a new section may flash)
    assert back == [was], (was, foot(log, t0 + 1300, t0 + 1599))   # nothing said: back
    assert set(foot(log, t0 + 1700, t0 + 1799)) == {"GROOVE 2/8"}
    assert "PRESETS: GROOVE 1/8" not in foot(log, t0 + 1800, t0 + 2399)                  # a word said: it stays
    assert foot(log, t0 + 2400, t0 + 2699)[:1] == ["PRESETS: GROOVE 2/8"]                # the groove playing now


def test_78_3_a_pushed_piece_sel_held_shows_no_morph_macros(tmp_path):
    steps = [(0, f"btn {BTN['PLAY']}"), (300, f"btndown {BTN['SEL']}"), (500, f"enc {ENC['KNOB3']} 3"),
             (700, f"btnup {BTN['SEL']}"), (900, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "mlab3", steps, 1100, pieces=[song(name="pushed")])
    (k12, k34) = kb(log, t0 + 300, t0 + 499)
    assert [l for l, _ in k12] == ["PART 1", "TEMPO"] and k34 == [("ENERGY", "0"), ("SWING", "0")], (k12, k34)
    assert knobs(log, t0 + 500, t0 + 699)[2] == ("ENERGY", "+3")
    said = [t for y, t in at(log, t0)]
    assert not [t for t in said if t.startswith(("DENSITY", "CHORDS", "PRESETS: GROOVE", "GROOVE"))], said


def test_78_4_the_labels_are_whole_large_and_inside_their_cells_at_1x(tmp_path):
    """a 1x shot, SEL held on a composed song: each label in the small font, each value in the knob font (not shrunk:
    the same x the logger gives the knob font), every lit pixel of a cell's text inside its 60 px; saved as evidence"""
    from PIL import Image
    steps = TECHNO + [(1000, f"btndown {BTN['SEL']}"), (1100, "shot"), (1200, f"btnup {BTN['SEL']}")]
    lines = [f"{150 + ms} {what}" for ms, what in steps]
    p = script(tmp_path, "mlab4", lines, 1600)
    log, _ = run_host(p)
    shot = APP / "build/host/mlab4-1250.ppm"
    assert shot.exists(), sorted(x.name for x in shot.parent.glob("mlab4-*"))
    im = Image.open(shot).convert("RGB")
    k = knobs(log, 1150, 1250)
    assert [l for l, _ in k] == ["DENSITY", "CHORDS", "ENERGY", "SWING"], k
    bg = im.getpixel((1, UI.KB_LAB + 6))
    for y0, h in ((UI.KB_LAB, 11), (UI.KB_VAL, 14)):             # (US-103: a label may run to its cell's edge, never over it)
        lit = {x for x in range(240) for y in range(y0, y0 + h) if max(abs(a - b) for a, b in zip(im.getpixel((x, y)), bg)) > 60}
        for cell in range(4):
            assert {x for x in lit if cell * 60 < x < cell * 60 + 60}, (cell, y0)          # each cell's text drawn
        assert not lit & {0, 60, 120, 180, 239}, (y0, sorted(lit & {0, 60, 120, 180, 239}))   # none on a rule or the edge
    vals = [(x, txt) for ms, y, x, c, txt in screen_raw(log) if y == UI.KB_VAL and 1150 <= ms <= 1250]
    assert all(".." not in t for _, t in vals), vals                                     # nothing cut
    EVID.mkdir(parents=True, exist_ok=True)
    im.save(EVID / "knob-bar-sel-held.png")
