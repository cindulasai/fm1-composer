"""US-53: the notes panel as a DAW: the controls in the lanes, room for the whole arrangement, a divider, a sticky
transport, a way in when empty."""
from test_studio import studio, studio_url  # noqa: F401  (fixtures)
from test_studio_look import browser, look, open_piece, t2m  # noqa: F401

GEOM = """() => { const c = document.querySelector('canvas[aria-label^=Arrangement]').getBoundingClientRect(), host = document.querySelector('.host');
  const strips = [...document.querySelectorAll('.mixer[role=group] > .strip')].map((s) => {
    const r = (e) => { const b = e.getBoundingClientRect(); return [b.left, b.top, b.right, b.bottom]; };
    return { m: r(s.querySelector('button[aria-label^=Mute]')), s: r(s.querySelector('button[aria-label^=Solo]')),
             f: r(s.querySelector('input[aria-label^=Volume]')), fx: r(s.querySelector('.studio-fxbtn')) }; });
  return { c: [c.left, c.top, c.right, c.bottom], fits: host.scrollWidth <= host.clientWidth, lanes: window.studioLayout.lanes(), strips }; }"""
RIBBON, LANE, HEADER = 26, 64, 168


def split(page):
    return int(page.get_attribute("#split", "aria-valuenow"))


def test_53_1_each_parts_controls_sit_in_its_lane_header_and_the_whole_arrangement_shows(studio):
    page, _, _ = studio(key="")
    for w, h in ((1440, 900), (1280, 800)):
        look(page, "light", w, h)
        f = open_piece(page)
        page.wait_for_timeout(300)
        g = f.evaluate(GEOM)
        assert g["fits"] and g["lanes"], (w, g["fits"], g["lanes"])
        left, top = g["c"][0], g["c"][1]
        assert len(g["strips"]) == 4
        for i, s in enumerate(g["strips"]):
            lane = (top + RIBBON + i * LANE, top + RIBBON + (i + 1) * LANE)
            for name, (l, t, r, b) in s.items():
                assert left <= l and r <= left + HEADER and lane[0] <= t and b <= lane[1], (w, i, name, (l, t, r, b), lane)
            assert s["m"][1] < lane[0] + 30 and s["f"][1] > lane[0] + 40                   # M / S on the name's line, the fader at the foot
    tracks = lambda: f.evaluate("() => window.studioDesk.call('view').tracks.map((t) => t.locked)")
    f.locator(".mixer .strip button[aria-label='Mute bass']").click()
    assert f.get_attribute(".mixer .strip button[aria-label='Mute bass']", "aria-pressed") == "true"
    f.locator("canvas[aria-label^=Arrangement]").click(position={"x": 20, "y": RIBBON + 2 * LANE + 18})  # the name "bass": locks it, as text2midi does
    f.wait_for_function("() => window.studioDesk.call('view').tracks[2].locked")
    assert tracks() == [False, False, True, False]
    fader = f.locator("input[aria-label='Volume lead']")
    fader.fill("-12")
    assert f.evaluate("() => window.studioMixer.state().strips[0].gain_db") == -12
    f.locator(".studio-fxbtn[aria-label='Effects chords']").click()
    assert f.locator(".studio-fx[aria-label='Effects chords']").is_visible()


def test_53_2_the_divider_gives_room_by_default_moves_by_drag_and_keys_and_is_remembered(studio):
    page, _, _ = studio(key="")
    look(page, "light", 1440, 900)
    f = open_piece(page)
    f.wait_for_function("() => window.studioLayout.lanes()")                      # the default: the whole arrangement fits
    assert 62 <= split(page) <= 72
    look(page, "light", 1280, 800)
    f.wait_for_function("() => window.studioLayout.lanes()")
    d = split(page)
    assert 62 <= d <= 72
    page.focus("#split")
    page.keyboard.press("ArrowLeft")
    assert split(page) == d - 2
    page.keyboard.press("Shift+ArrowLeft")
    assert split(page) == d - 12
    f.wait_for_function("() => !window.studioLayout.lanes()")                     # less room: the strips in their row
    page.keyboard.press("Home")
    assert split(page) == 35
    page.keyboard.press("End")
    assert split(page) == 80
    b = page.locator("#split").bounding_box()
    main = page.locator("main").bounding_box()
    page.mouse.move(b["x"] + b["width"] / 2, b["y"] + 100)
    page.mouse.down()
    page.mouse.move(main["x"] + main["width"] * 0.5, b["y"] + 120, steps=8)       # over the iframes: still the divider's
    page.mouse.up()
    assert 49 <= split(page) <= 51
    assert abs(page.locator("#t2m").bounding_box()["width"] - (main["width"] - 10) * 0.5) < main["width"] * 0.03
    page.reload()
    page.wait_for_selector("#split")
    assert 49 <= split(page) <= 51                                                # remembered in this browser
    page.dblclick("#split")
    assert split(page) == d
    page.reload()
    page.wait_for_selector("#split")
    assert split(page) == d                                                       # reset: forgotten, the default again
    look(page, "light", 800, 900)
    assert not page.locator("#split").is_visible()                                # stacked: no divider


def test_53_3_the_title_and_transport_stay_on_top_while_the_panel_scrolls(studio):
    page, _, _ = studio(key="")
    look(page, "light", 1280, 720)
    f = open_piece(page)
    f.evaluate("() => { const m = document.querySelector('#app .app > main'); m.scrollTop = m.scrollHeight; }")
    page.wait_for_timeout(200)
    assert f.evaluate("() => document.querySelector('#app .app > main').scrollTop") > 200
    top = f.evaluate("() => document.querySelector('#app .app > main').getBoundingClientRect().top")
    for sel in ("h2", "button[aria-label='Play']", "button:text('New take')"):
        r = f.locator(sel).first.bounding_box()
        assert top - 1 <= r["y"] <= top + 140, (sel, r, top)
    f.locator("button[aria-label='Play']").click()                               # and they work from there
    f.locator("button[aria-label='Stop']").wait_for()
    f.locator("button[aria-label='Stop']").click()


def test_53_4_an_empty_panel_offers_three_ways_in(studio):
    page, _, _ = studio(key="")
    look(page, "light", 1440, 900)
    f = t2m(page)
    steps = f.locator(".studio-start .studio-step")
    steps.first.wait_for()
    assert steps.count() == 3
    assert [s.inner_text().split("\n")[1] for s in steps.all()] == ["Describe it", "Let it surprise you", "Hear an example"]
    f.locator(".studio-step button", has_text="Write a prompt").click()
    assert f.evaluate("() => document.activeElement.getAttribute('aria-label')") == "Describe the music"
    f.locator(".studio-step button", has_text="Give me a prompt").click()
    text = f.input_value("textarea[aria-label='Describe the music']")
    assert len(text) > 30 and f.evaluate("t => !!window.studioMuse.analyse(t).style", text)
    assert f.evaluate("() => document.activeElement.getAttribute('aria-label')") == "Describe the music"
    f.locator(".studio-step button", has_text="Open the first example").click()
    f.locator("h2", has_text="cinematic.orchestral suite 1").wait_for()
    assert f.locator(".studio-start").count() == 0


def test_53_5_narrow_or_changing_the_controls_stay_usable(studio):
    page, _, _ = studio(key="")
    look(page, "light", 1440, 900)
    f = open_piece(page)
    f.wait_for_function("() => window.studioLayout.lanes()")
    look(page, "light", 1024, 768)                                                # too narrow for the lanes: back to a row
    f.wait_for_function("() => !window.studioLayout.lanes()")
    for name in ("lead", "chords", "bass", "drums"):
        for sel in (f"button[aria-label='Mute {name}']", f"input[aria-label='Volume {name}']", f".studio-fxbtn[aria-label='Effects {name}']"):
            assert f.locator(sel).is_visible(), sel
    assert all(not s.get_attribute("style") or "top" not in s.get_attribute("style") for s in f.locator(".mixer > .strip").all())
    f.locator("button[aria-label='Solo drums']").click()
    assert f.get_attribute("button[aria-label='Solo drums']", "aria-pressed") == "true"
    look(page, "light", 1440, 900)
    f.wait_for_function("() => window.studioLayout.lanes()")
    meta = f.inner_text(".meta")
    f.locator("button:text('New take')").click()                                  # a new take re-renders: still in the lanes
    f.wait_for_function("m => document.querySelector('.meta').textContent !== m", arg=meta)
    page.wait_for_timeout(300)
    g = f.evaluate(GEOM)
    assert g["lanes"] and len(g["strips"]) == len(f.evaluate("() => window.studioDesk.call('view').tracks"))
    f.evaluate("() => { const m = document.querySelector('#app .app > main'); m.scrollTop = 300; }")   # scrolled: they go with the lanes
    page.wait_for_timeout(200)
    g = f.evaluate(GEOM)
    assert g["c"][0] <= g["strips"][0]["m"][0] and g["c"][1] + RIBBON <= g["strips"][0]["m"][1] <= g["c"][1] + RIBBON + LANE
    look(page, "light", 390, 844)                                                 # phone: the list above, the notes below
    f.wait_for_function("() => document.querySelector('#app .app > aside').getBoundingClientRect().bottom <= document.querySelector('#app .app > main').getBoundingClientRect().top + 1")


def test_53_1_in_a_lane_header_the_fader_and_the_pan_do_not_overlap(studio):
    page, _, _ = studio()
    look(page, "dark", 1280, 800)
    f = open_piece(page)
    for p in ("lead", "chords", "bass", "drums"):
        v = f.locator(f".studio-lanes input[aria-label='Volume {p}']").bounding_box()
        n = f.locator(f".studio-lanes input[aria-label='Pan {p}']").bounding_box()
        assert v and n and v["width"] >= 60 and n["width"] >= 24, (p, v, n)
        assert v["x"] + v["width"] <= n["x"] or n["x"] + n["width"] <= v["x"] or \
               v["y"] + v["height"] <= n["y"] or n["y"] + n["height"] <= v["y"], (p, v, n)     # side by side, not stacked
