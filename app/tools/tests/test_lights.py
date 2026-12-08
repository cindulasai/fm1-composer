"""US-108 (the user, 2026-12-06: "show what all PARTS are active at any point of time .. notes playing on part 2 3 and 4
among 8 parts at that particular time .. a different intensified colour on those parts which are actively having
notes .. so dynamic"). Each part's mark in the PLAYER is a light: tall and bright while its notes sound, small and dim
when quiet. A piece where part n plays only in bar n shows one light at a time, moving down the list."""
import sys
from PIL import Image
from conftest import APP, UI, screen_raw
from test_channels import run

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, encode  # noqa: E402

ROLES = ["lead", "bass", "pad", "drums"]
ROLE_RGB = {"lead": None}
BAR = 2000                                      # 120 BPM: a bar 2 s


def turns():
    """part k plays bar k+1 (four beats of notes), silent the rest; 4 bars, then the piece loops"""
    chans = [Channel(r, [Note((4 * k + b) * 96, 60 + 5 * k, 80, 100) for b in range(4)]) for k, r in enumerate(ROLES)]
    return encode(Piece("turns", 1200, 4 * 384, chans, [], (0, 1)))


def lit(img, row):
    """the part's light at row: tall (lit) when its colour reaches 4 px from the row's top and bottom"""
    top, height = UI.row(row)
    px = lambda y: img.getpixel((10, y))
    bright = lambda c: max(c) > 120
    return bright(px(top + 4)) and bright(px(top + height - 5))


def shots(tmp_path, name, steps, at):
    (log, _), t0 = run(tmp_path, name, turns(), steps + [(ms, "shot") for ms in at], max(at) + 100, play=True)
    return log, t0, {ms: Image.open(APP / f"build/host/{name}-{t0 + ms}.ppm").convert("RGB") for ms in at}


def test_108_1_one_light_at_a_time_follows_the_notes(tmp_path):
    at = [k * BAR + 1000 for k in range(4)]         # the middle of each bar
    log, t0, im = shots(tmp_path, "lights1", [], at)
    for k, ms in enumerate(at):
        got = [r for r in range(4) if lit(im[ms], r)]
        assert got == [k], (k, got)


def test_108_2_stopped_no_light(tmp_path):
    log, t0, im = shots(tmp_path, "lights2", [(1000, "btn 12")], [1600])
    assert not [r for r in range(4) if lit(im[1600], r)]


def test_108_3_a_light_changing_draws_no_text(tmp_path):
    (log, _), t0 = run(tmp_path, "lights3", turns(), [], 2 * BAR + 900, play=True)
    rows = [t for ms, y, x, c, t in screen_raw(log) if t0 + 300 <= ms <= t0 + 2 * BAR - 100 and UI.row(0)[0] <= y < UI.PROGRESS_Y]
    assert not rows, rows[:5]                       # (bar 1 to 2: lights change, the rows' words are not drawn again)


def test_108_4_evolve_nothing_on_top_all_eight_parts_from_the_top_style_on_knob4(tmp_path):   # US-110.2
    """(US-110) EVOLVE on an 8-part TECHNO: row list begins at the top; every part's
    row drawn, the first from the top; KNOB4's cell says STYLE"""
    from conftest import knobs, UI
    from test_evolve import SONG
    from test_new_song import run as ns_run
    steps = SONG + [(220, "enc 2 4"), (300, "btn 12")]          # (NEW SONG KNOB1: PARTS 4 -> 8; PLAY: EVOLVE)
    log, t0 = ns_run(tmp_path, "lights4", steps, 8000)
    top = [t for ms, y, x, c, t in screen_raw(log) if ms > t0 + 400 and y < UI.row(0, nch=8)[0] and t]
    assert not top, top[:10]
    nums = {t.lstrip(">").strip(): y for ms, y, x, c, t in screen_raw(log) if ms > t0 + 400 and y < 188 and x == 16}
    assert set(nums) == {str(k) for k in range(1, 9)}, nums     # (each part's number; two parts may share a role)
    assert UI.PLAYER_TOP <= min(nums.values()) < UI.PLAYER_TOP + 8, ("the first part at the top", nums)
    assert [l for l, v in knobs(log, t0 + 400) if l == "STYLE"], knobs(log, t0 + 400)


def test_108_5_evolve_over_the_player_leaves_no_trace(tmp_path):
    """EVOLVE turned on over the PLAYER: the progress bar is below the parts"""
    from test_time_row import test_100_1_evolve_turned_on_over_the_player_leaves_no_trace as same
    same(tmp_path)
