"""US-44: regenerate a bar range of one part (studio/src/regen.rs through text2midi's session API; Rust tests in
regen_tests.rs, run here so the gate runs them)."""
import os, subprocess
from conftest import APP

REGEN_TESTS = ("test_44_1_inside_from_the_take_outside_as_before_others_untouched_undo_exact",
               "test_44_3_refusals_leave_the_piece_untouched", "test_44_3_the_same_range_twice_and_an_empty_take_and_a_project_file")


def test_44_1_regen_splices_the_take_into_the_bars_and_undoes_exactly():
    env = {**os.environ, "PATH": f"{os.path.expanduser('~/.cargo/bin')}:{os.environ['PATH']}"}
    r = subprocess.run(["cargo", "test", "--release", "-p", "studio", "--manifest-path", str(APP / "studio" / "engine" / "Cargo.toml"),
                        "--lib", "regen::tests", "--", "--test-threads=3"], capture_output=True, text=True, env=env, timeout=900)
    out = r.stdout + r.stderr
    assert r.returncode == 0, out[-3000:]
    for name in REGEN_TESTS:
        assert f"regen::tests::{name} ... ok" in out, name


# ---- 44.2 / 44.3: in Studio ----
import sys  # noqa: E402
from test_studio import studio, studio_url  # noqa: E402,F401  (fixtures)
from test_studio_look import browser, open_piece, look  # noqa: E402,F401

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import decode  # noqa: E402

VIEW = "() => window.studioDesk.call('view')"
F1P = "() => Array.from(window.studioDesk.fitted().f1p)"


def lead(f):
    return next(t for t in f.evaluate(VIEW)["tracks"] if t["id"] == "lead")


def split(notes, a, b):
    return [n for n in notes if not a <= n[0] < b], [n for n in notes if a <= n[0] < b]


def test_44_2_take_bars_of_a_part_keep_undo_send_carries_it(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)                                                      # funk suite 1: the lead from bar 5
    bars = f.evaluate("() => window.studioDesk.call('bars')")
    a, b = bars[4], bars[8]
    panel = f.get_by_role("group", name="Regenerate bars of one part")
    assert panel.is_visible()
    before = lead(f)["notes"]
    f1p0 = bytes(f.evaluate(F1P))
    panel.get_by_label("Part to regenerate").select_option("lead")
    panel.get_by_label("From bar").fill("5")
    panel.get_by_label("To bar").fill("8")
    panel.get_by_role("button", name="Take 2").click()
    f.wait_for_function("() => window.studioRegen.current()?.take === 2")
    t2 = lead(f)
    out0, in0 = split(before, a, b)
    out2, in2 = split(t2["notes"], a, b)
    assert in2 != in0 and t2["locked"]                                        # new bars, the part locked
    assert [n for n in out2 if n[0] >= b] == [n for n in out0 if n[0] >= b]   # after the range: as before
    assert "Bars 5–8 of lead: take 2" in panel.locator("output").inner_text()
    assert f.locator("h2").is_visible() and f.get_by_role("button", name="Undo").first.is_visible()
    panel.get_by_role("button", name="Take 1").click()                        # an alternative for the same bars
    f.wait_for_function("() => window.studioRegen.current()?.take === 1")
    _, in1 = split(lead(f)["notes"], a, b)
    assert in1 != in2
    f1p1 = bytes(f.evaluate(F1P))                                             # Send to FM-1 carries it
    p0, p1 = decode(f1p0), decode(f1p1)
    changed = [k for k in range(len(p0.channels)) if p0.channels[k].notes != p1.channels[k].notes]
    assert len(changed) == 1, changed
    k = changed[0]
    moved = set((n.tick, n.pitch) for n in p0.channels[k].notes) ^ set((n.tick, n.pitch) for n in p1.channels[k].notes)
    assert moved and all(a // 10 - 96 <= t < b // 10 + 96 for t, _ in moved), sorted(moved)[:5]   # (96 PPQ there)
    panel.get_by_role("button", name="Undo", exact=True).click()
    f.wait_for_function("() => window.studioRegen.current() === null")
    assert lead(f)["notes"] == before and not lead(f)["locked"]
    assert bytes(f.evaluate(F1P)) == f1p0
    assert "back as they were" in panel.locator("output").inner_text()


def test_44_2_the_rulers_region_fills_the_bars(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    r = f.locator(".studio-ruler")
    x, y = (r.get_by_role("button", name=f"Play from bar {k}", exact=True).bounding_box() for k in (9, 12))
    page.mouse.move(x["x"] + 3, x["y"] + 5)
    page.mouse.down()
    page.mouse.move(y["x"] + 3, y["y"] + 5, steps=6)
    page.mouse.up()
    panel = f.get_by_role("group", name="Regenerate bars of one part")
    f.wait_for_function("() => document.querySelector('.studio-regen input').value === '9'")
    assert panel.get_by_label("To bar").input_value() == "12"


def test_44_3_a_locked_part_and_bad_bars_are_refused_untouched(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    f.evaluate("() => window.studioDesk.call('lock', {track: 'bass', on: true})")
    f.get_by_role("button", name="Play", exact=True).wait_for()
    v0 = f.evaluate(VIEW)
    panel = f.get_by_role("group", name="Regenerate bars of one part")
    panel.get_by_label("Part to regenerate").select_option("bass")
    panel.get_by_role("button", name="Take 1").click()
    f.wait_for_function("() => document.querySelector('.studio-regen output').textContent.includes('unlock it first')")
    panel.get_by_label("Part to regenerate").select_option("lead")
    panel.get_by_label("From bar").fill("30")
    panel.get_by_label("To bar").fill("99")
    panel.get_by_role("button", name="Take 1").click()
    f.wait_for_function("() => document.querySelector('.studio-regen output').textContent.includes('the piece has bars 1 to 40')")
    assert f.evaluate(VIEW)["tracks"] == v0["tracks"] and f.evaluate("() => window.studioRegen.current()") is None
    assert panel.get_by_role("button", name="Undo", exact=True).is_disabled()


def test_44_3_a_title_ending_in_a_space_does_not_freeze_the_page(studio):
    """text2midi cuts a long prompt's title at a word: it can end in a space (the heading shows it trimmed)."""
    page, _, _ = studio(key="")
    look(page, "light")
    f = next(fr for fr in page.frames if fr.url.rstrip("/").endswith("/t2m"))
    prompt = ("Shuffling and bittersweet swing in D minor, 151 bpm, a smoky club sound and a tenor saxophone, "
              "with a hook that returns in a new key")
    f.fill("textarea[aria-label='Describe the music']", prompt)
    f.get_by_role("button", name="Make it").click()
    f.locator(".studio-regen").wait_for(timeout=10000)
    assert f.evaluate("() => window.studioDesk.call('view').title").endswith(" ")      # the case itself
    page.set_default_timeout(5000)
    assert f.evaluate("() => document.querySelectorAll('.studio-regen').length") == 1   # still answering: one panel
    f.get_by_role("button", name="Play", exact=True).click()
    f.get_by_role("button", name="Stop", exact=True).click()
