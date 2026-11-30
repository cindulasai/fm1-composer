"""US-43: Studio's bar ruler over text2midi's arrangement (timeline.js; desk `bars`, `loop`): click a bar to play from
it, drag across bars to loop them, a Bar · beat readout."""
from test_studio import studio, studio_url  # noqa: F401  (fixtures)
from test_studio_look import browser, open_piece, look  # noqa: F401

T = "() => window.studioDesk.call('transport')"
CALL = "([c, a]) => { try { return window.studioDesk.call(c, a) } catch (e) { return 'ERR ' + e } }"


def ruler(f):
    return f.locator(".studio-ruler")


def test_43_1_click_a_bar_plays_from_it_and_the_readout_follows(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)                                                     # funk suite 1: 40 bars of 4/4 at 108
    bars = f.evaluate("() => window.studioDesk.call('bars')")
    assert len(bars) == 41 and bars[4] == 4 * 3840
    r = ruler(f)
    assert r.is_visible() and r.locator("button").count() == 40
    box, canvas = r.bounding_box(), f.locator("canvas[aria-label^=Arrangement]").bounding_box()
    assert abs(box["width"] - canvas["width"]) < 2                          # as wide as the arrangement
    host = f.locator(".host").first.bounding_box()
    assert host["height"] >= canvas["height"] and box["y"] + box["height"] <= canvas["y"]   # nothing squeezed or overlapping
    assert f.evaluate("""() => { const b = document.querySelector('.studio-ruler button[aria-label="Play from bar 6"]').getBoundingClientRect();
        return document.elementFromPoint(b.left + 3, b.top + 5)?.closest('.studio-ruler') != null; }""")   # the ruler is under the pointer
    b5 = r.get_by_role("button", name="Play from bar 5", exact=True)
    b5x, b6x = b5.bounding_box()["x"], r.get_by_role("button", name="Play from bar 6", exact=True).bounding_box()["x"]
    assert abs((b6x - b5x) - (canvas["width"] - 168) / 40) < 1.5           # a bar's width: the arrangement's scale
    b5.click()
    f.get_by_role("button", name="Stop", exact=True).wait_for()               # text2midi's Play button follows
    t = f.evaluate(T)
    assert t["playing"] and bars[4] <= t["position"] < bars[5], t
    f.wait_for_function("() => document.querySelector('.studio-pos').textContent.startsWith('Bar 5 · beat ')")
    f.wait_for_function("() => document.querySelector('.studio-pos').textContent === 'Bar 6 · beat 1'", timeout=6000)   # it follows
    assert "sect" in r.get_by_role("button", name="Play from bar 5", exact=True).get_attribute("class")   # verse1 starts there


def test_43_2_drag_loops_the_region_esc_clears_it(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    bars = f.evaluate("() => window.studioDesk.call('bars')")
    r = ruler(f)
    a, b = (r.get_by_role("button", name=f"Play from bar {k}", exact=True).bounding_box() for k in (6, 3))
    page.mouse.move(a["x"] + 3, a["y"] + 5)
    page.mouse.down()
    page.mouse.move(b["x"] + 3, b["y"] + 5, steps=8)                          # right to left: the same region
    page.mouse.up()
    assert f.evaluate("() => window.studioTimeline.region()") == [3, 6]
    assert f.locator(".mixer .loop input").is_checked()                       # Loop turned on
    lo, hi = bars[2], bars[6]
    LOOPING = "([lo, hi, on]) => window.studioDesk.call('loop', { from: lo, to: hi }).looping === on"   # (the same region again: asks)
    f.wait_for_function(LOOPING, arg=[lo, hi, True], timeout=10000)           # the checkbox reached the engine
    f.get_by_role("button", name="Play from bar 3", exact=True).click()
    f.wait_for_function("([lo, hi]) => { const t = window.studioDesk.call('transport'); return t.playing && lo <= t.position && t.position < hi }",
                        arg=[lo, hi], timeout=10000)                          # playing from bar 3 (it starts a moment after)
    seen = []
    for _ in range(3):                                                        # 3 passes of 4 bars at 108 BPM (~8.9 s each)
        seen += [f.evaluate("() => window.studioDesk.bench(2.2)") and f.evaluate(T)["position"] for _ in range(4)]
    assert all(lo <= p < hi for p in seen), seen
    assert len(set(p // 3840 for p in seen)) >= 3                             # it went round, inside the region
    f.locator(".mixer .loop input").uncheck()                                 # Loop off: on past it
    f.wait_for_function(LOOPING, arg=[lo, hi, False], timeout=10000)
    f.evaluate("() => window.studioDesk.bench(10)")
    assert f.evaluate(T)["position"] >= hi
    page.keyboard.press("Escape")
    assert f.evaluate("() => window.studioTimeline.region()") is None
    assert f.evaluate(CALL, ["loop", {}]) == {"region": None, "looping": False}


def test_43_3_refusals_clips_zero_width_and_keyboard(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    bars = f.evaluate("() => window.studioDesk.call('bars')")
    end = bars[-1]
    for bad in ({"from": 10, "to": 10}, {"from": 20, "to": 10}, {"from": -1, "to": 10}, {"from": "a", "to": 10},
                {"from": end, "to": end + 10}, {"from": 5}):
        assert f.evaluate(CALL, ["loop", bad]).startswith("ERR not a region"), bad
    assert f.evaluate(CALL, ["loop", {"from": bars[38], "to": end + 99999}])["region"] == [bars[38], end]   # clipped to the end
    r = ruler(f)
    b = r.get_by_role("button", name="Play from bar 9", exact=True).bounding_box()
    page.mouse.move(b["x"] + 4, b["y"] + 5)
    page.mouse.down()
    page.mouse.up()                                                           # no width: a click
    f.get_by_role("button", name="Stop", exact=True).wait_for()
    assert bars[8] <= f.evaluate(T)["position"] < bars[9]
    f.get_by_role("button", name="Stop", exact=True).click()
    r.get_by_role("button", name="Play from bar 40", exact=True).focus()
    page.keyboard.press("Enter")                                              # keyboard: Enter plays from the focused bar
    f.get_by_role("button", name="Stop", exact=True).wait_for()
    assert bars[39] <= f.evaluate(T)["position"] < end
    assert r.get_attribute("aria-label").startswith("Bars:")


def test_43_3_a_phone_shows_the_ruler_and_piece_without_sideways_scrolling(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    look(page, "dark", 390, 844)
    f.wait_for_function("() => document.documentElement.scrollWidth <= document.documentElement.clientWidth + 1", timeout=10000)
    f.wait_for_function("() => { const a = document.querySelector('aside').getBoundingClientRect(), m = document.querySelector('main').getBoundingClientRect(); return m.top >= a.bottom - 1 && m.width > 300; }", timeout=10000)   # stacked, full width
    assert f.locator(".studio-ruler").is_visible()
    assert f.evaluate("() => getComputedStyle(document.querySelector('.studio-regen button')).borderRadius") != "0px"   # Studio's controls styled


def test_43_2_a_region_dragged_with_loop_already_on_leaves_it_on(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    f.locator(".mixer .loop input").check()                                   # Loop on before the drag
    r = ruler(f)
    a, b = (r.get_by_role("button", name=f"Play from bar {k}", exact=True).bounding_box() for k in (2, 4))
    page.mouse.move(a["x"] + 3, a["y"] + 5)
    page.mouse.down()
    page.mouse.move(b["x"] + 3, b["y"] + 5, steps=8)
    page.mouse.up()
    assert f.evaluate("() => window.studioTimeline.region()") == [2, 4]
    assert f.locator(".mixer .loop input").is_checked(), "a region never turns Loop off"


def test_43_1_the_ruler_numbers_bar_1_and_every_step_after_it(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    labels = ruler(f).locator("button").all_text_contents()
    assert labels[0] == "1", labels[:8]
    shown = [i for i, t in enumerate(labels) if t]
    step = shown[1] - shown[0] if len(shown) > 1 else 1
    assert all(labels[i] == str(i + 1) for i in shown) and shown == list(range(0, len(labels), step)), labels


def test_43_1_a_width_change_resizes_the_ruler_in_place_its_bars_are_kept(studio):
    page, _, _ = studio()
    look(page, "light")
    f = open_piece(page)
    ruler(f).locator("button").first.wait_for()
    f.evaluate("() => { window.__bar6 = document.querySelector('.studio-ruler button[aria-label=\"Play from bar 6\"]'); }")
    w0 = f.evaluate("() => window.__bar6.getBoundingClientRect().width")
    page.set_viewport_size({"width": 1100, "height": 720})       # the arrangement narrows
    f.wait_for_function(f"() => window.__bar6.getBoundingClientRect().width < {w0} - 0.2", timeout=10000)
    assert f.evaluate("() => window.__bar6.isConnected"), "the same bar button, resized: a test or a finger holding it keeps it"
    box, canvas = ruler(f).bounding_box(), f.locator("canvas[aria-label^=Arrangement]").bounding_box()
    assert abs(box["width"] - canvas["width"]) < 2
