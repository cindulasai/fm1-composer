"""US-59: Studio on a phone. One column (text2midi's window, a row divider, a collapsible FM-1), every control at
least 40 px to touch, and touch working: a tap on a bar seeks, a finger dragged across the ruler loops, the divider drags,
the prompt box stays in view. Real served Studio in headless Chromium with a touch screen (Playwright `has_touch`); taps
by `page.touchscreen`, drags by real touch events (CDP Input.dispatchTouchEvent), never the mouse."""
import pytest
from test_studio import studio, studio_url  # noqa: F401  (fixtures)
from test_studio_look import browser, open_piece, t2m  # noqa: F401
from test_studio_mixer import _titled

T = "() => window.studioDesk.call('transport')"


def phone(w=390, h=844):
    return {"viewport": {"width": w, "height": h}, "has_touch": True, "is_mobile": True}


# every control in a document: its touch box (a checkbox: its label) at least 40 x 40 (a slider: 40 tall; a bar of the
# ruler: the ruler is a 40 px strip, a bar as wide as the arrangement makes it: tapped or reached by dragging across);
# and, scrolled through the document, every control wholly in view is the one under its own centre (nothing covers
# it: the sticky title bar of the notes panel excepted, which content scrolls under) and overlaps no other one
TARGETS = """() => {
  const sel = 'button, input, select, textarea, summary, [role=separator], label.loop';
  const box = (e) => (e.matches('input[type=checkbox]') && e.closest('label')) || e;
  const shown = (e) => { const r = e.getBoundingClientRect(), s = getComputedStyle(e);
                         return r.width > 0 && r.height > 0 && s.visibility !== 'hidden' && s.display !== 'none'; };
  const all = [...new Set([...document.querySelectorAll(sel)].map(box))].filter(shown);
  const name = (e) => e.getAttribute('aria-label') || e.id || e.textContent.trim().slice(0, 24) || e.tagName;
  const small = [];
  for (const e of all) {
    const r = e.getBoundingClientRect();
    const bar = e.closest('.studio-ruler'), slider = e.matches('input[type=range]');
    if (r.height < 40 - 0.5 || (!bar && !slider && r.width < 40 - 0.5)) small.push([name(e), Math.round(r.width), Math.round(r.height)]);
  }
  const clip = (e) => { let r = e.getBoundingClientRect(), [t, l, b, rt] = [r.top, r.left, r.bottom, r.right];
    for (let p = e.parentElement; p; p = p.parentElement) {
      if (getComputedStyle(p).overflow === 'visible') continue;
      const q = p.getBoundingClientRect(); t = Math.max(t, q.top); l = Math.max(l, q.left); b = Math.min(b, q.bottom); rt = Math.min(rt, q.right); }
    return Math.abs(t - r.top) < 1 && Math.abs(l - r.left) < 1 && Math.abs(b - r.bottom) < 1 && Math.abs(rt - r.right) < 1; };
  const covered = [], overlaps = [], sticky = document.querySelector('#app .app > main > header');
  const H = document.documentElement.scrollHeight;
  for (let y = 0; ; y += Math.max(100, innerHeight / 2)) {
    scrollTo(0, y);
    const inView = all.filter((e) => { const r = e.getBoundingClientRect();
      return r.top >= 0 && r.left >= 0 && r.bottom <= innerHeight && r.right <= innerWidth && clip(e); });
    const seen = [];
    for (const e of inView) {
      const r = e.getBoundingClientRect(), hit = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2);
      if (hit && (e.contains(hit) || hit.contains(e) && hit.matches('label'))) { seen.push(e); continue; }
      if (sticky && sticky.contains(hit) && !sticky.contains(e)) continue;   // scrolled under the title bar
      covered.push([name(e), hit ? (hit.getAttribute('aria-label') || hit.className || hit.tagName) : null]);
    }
    for (let i = 0; i < seen.length; i++) for (let j = i + 1; j < seen.length; j++) {
      const a = seen[i].getBoundingClientRect(), b = seen[j].getBoundingClientRect();
      if (seen[i].contains(seen[j]) || seen[j].contains(seen[i])) continue;
      if (sticky && sticky.contains(seen[i]) !== sticky.contains(seen[j])) continue;   // scrolling under the title bar
      if (Math.min(a.right, b.right) - Math.max(a.left, b.left) > 0.5 && Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top) > 0.5)
        overlaps.push([name(seen[i]), name(seen[j])]);
    }
    if (y + innerHeight >= H) break;
  }
  scrollTo(0, 0);
  return { n: all.length, small, covered: [...new Set(covered.map(String))], overlaps: [...new Set(overlaps.map(String))],
           wide: document.documentElement.scrollWidth > document.documentElement.clientWidth };
}"""


def check(page, f, label):
    for where, doc in (("page", page), ("text2midi", f)):
        got = doc.evaluate(TARGETS)
        assert got["n"] > (2 if where == "page" else 20), (label, where, got)
        assert not got["wide"], (label, where, "sideways scroll")
        assert not got["small"], (label, where, got["small"])
        assert not got["covered"] and not got["overlaps"], (label, where, got["covered"], got["overlaps"])
    boxes = {s: page.locator(s).bounding_box() for s in ("#t2m", "#split", "#fm1-toggle", "#fm1")}
    assert boxes["#t2m"]["y"] + boxes["#t2m"]["height"] <= boxes["#split"]["y"] + 0.5 <= boxes["#fm1-toggle"]["y"] + 0.5
    assert boxes["#fm1-toggle"]["y"] + boxes["#fm1-toggle"]["height"] <= boxes["#fm1"]["y"] + 0.5   # the FM-1 below the piece
    vw = page.viewport_size["width"]
    assert all(b["x"] >= 0 and b["x"] + b["width"] <= vw + 0.5 for b in boxes.values()), boxes


def touch_drag(page, a, b, steps=10):
    """a real finger: touchStart at a, moves to b, touchEnd (points in the page's CSS pixels)"""
    cdp = page.context.new_cdp_session(page)
    cdp.send("Input.dispatchTouchEvent", {"type": "touchStart", "touchPoints": [{"x": a[0], "y": a[1]}]})
    for k in range(1, steps + 1):
        x, y = a[0] + (b[0] - a[0]) * k / steps, a[1] + (b[1] - a[1]) * k / steps
        cdp.send("Input.dispatchTouchEvent", {"type": "touchMove", "touchPoints": [{"x": x, "y": y}]})
        page.wait_for_timeout(16)
    cdp.send("Input.dispatchTouchEvent", {"type": "touchEnd", "touchPoints": []})
    cdp.detach()


def centre(loc, deadline_s=5.0):
    """the element's centre once it is attached and laid out: the ruler is rebuilt as a piece opens or the screen
    turns, so a button found a moment ago can be replaced; wait for the current one rather than a fixed delay"""
    import time
    end = time.monotonic() + deadline_s
    while True:
        try:
            loc.scroll_into_view_if_needed(timeout=1000)
            b = loc.bounding_box()
            if b and b["width"] > 0:
                return b["x"] + b["width"] / 2, b["y"] + b["height"] / 2
        except Exception:
            if time.monotonic() > end:
                raise
        if time.monotonic() > end:
            raise AssertionError(f"{loc} never laid out")


def bar(f, k):
    return f.get_by_role("button", name=f"Play from bar {k}", exact=True)


def loop_bars(page, f, lo, hi):
    a, b = centre(bar(f, lo)), centre(bar(f, hi))
    touch_drag(page, a, (b[0], a[1]))
    f.wait_for_function(f"() => JSON.stringify(window.studioTimeline.region()) === '[{lo},{hi}]'", timeout=5000)


# ---- 59.1: one column, no sideways scroll, every control 40 px, nothing overlapping ----
@pytest.mark.parametrize("w,h", [(390, 844), (360, 740)])
def test_59_1_phone_one_column_big_targets_nothing_overlapping(studio, w, h):
    page, _, _ = studio(context=phone(w, h))
    f = t2m(page)
    page.wait_for_timeout(300)
    check(page, f, "empty")                                                   # the prompt, its idea buttons, the list
    open_piece(page)
    page.wait_for_timeout(500)
    assert not f.evaluate("() => window.studioLayout.lanes()")               # the strips in their own row (40 px won't fit a lane header)
    check(page, f, "piece")
    f.locator(".studio-fxbtn").first.tap()                                    # a part's effects open: still all reachable
    page.wait_for_timeout(200)
    got = f.evaluate(TARGETS)
    assert not got["wide"] and not got["small"], got
    f.locator(".studio-fxbtn").first.tap()
    tog = page.locator("#fm1-toggle")                                         # the FM-1 folds and unfolds
    assert tog.inner_text().strip() == "FM-1" and tog.get_attribute("aria-expanded") == "true"
    assert page.locator("#fm1").bounding_box()["height"] > 300
    tog.tap()
    assert tog.get_attribute("aria-expanded") == "false" and not page.locator("#fm1").is_visible()
    tog.tap()
    assert tog.get_attribute("aria-expanded") == "true" and page.locator("#fm1").bounding_box()["height"] > 300


# ---- 59.2: touch ----
def test_59_2_touch_tap_seeks_drag_loops_divider_resizes_make_it_opens(studio):
    page, calls, _ = studio(context=phone(), script=[("reply", _titled("Made On A Phone"))])
    f = open_piece(page)
    bars = f.evaluate("() => window.studioDesk.call('bars')")
    page.touchscreen.tap(*centre(bar(f, 5)))                                  # a tap on bar 5: plays from it
    f.wait_for_function("() => window.studioDesk.call('transport').playing", timeout=5000)
    t = f.evaluate(T)
    assert bars[4] <= t["position"] < bars[5], t
    f.get_by_role("button", name="Stop", exact=True).tap()
    loop_bars(page, f, 3, 6)                                                  # a finger across bars 3..6: the loop
    assert f.locator(".mixer .loop input").is_checked()
    split = page.locator("#split")                                            # the divider: the piece's height
    assert split.get_attribute("aria-orientation") == "horizontal"
    h0, v0 = page.locator("#t2m").bounding_box()["height"], int(split.get_attribute("aria-valuenow"))
    a = centre(split)
    touch_drag(page, a, (a[0], a[1] - 120))
    h1 = page.locator("#t2m").bounding_box()["height"]
    assert h0 - 140 < h1 < h0 - 90 and int(split.get_attribute("aria-valuenow")) < v0, (h0, h1)
    a = centre(split)
    touch_drag(page, a, (a[0], a[1] + 60))
    assert h1 + 40 < page.locator("#t2m").bounding_box()["height"] < h1 + 80
    page.evaluate("() => scrollTo(0, document.documentElement.scrollHeight)")  # down at the FM-1
    box = f.locator('textarea[aria-label="Describe the music"]')
    box.focus()                                                               # (an on-screen keyboard comes up)
    page.wait_for_timeout(600)
    b, vh = box.bounding_box(), page.viewport_size["height"]
    assert b and 0 <= b["y"] and b["y"] + b["height"] <= vh, (b, vh)          # the box scrolled into view
    page.touchscreen.tap(*centre(box))
    page.keyboard.type("slow sad lofi in D minor at 80 bpm")
    page.touchscreen.tap(*centre(f.get_by_role("button", name="Make it", exact=True)))
    f.locator("h2", has_text="Made On A Phone").wait_for(timeout=30000)
    assert len(calls) == 1


# ---- 59.3: turned mid-play ----
def test_59_3_rotate_mid_play_reflows_and_playback_and_loop_survive(studio):
    page, _, _ = studio(context=phone())
    f = open_piece(page)
    bars = f.evaluate("() => window.studioDesk.call('bars')")
    loop_bars(page, f, 3, 6)
    page.touchscreen.tap(*centre(bar(f, 3)))
    f.wait_for_function("() => window.studioDesk.call('transport').playing", timeout=5000)
    lo, hi = bars[2], bars[6]
    for w, h in ((844, 390), (390, 844), (844, 390), (390, 844)):
        page.set_viewport_size({"width": w, "height": h})
        page.wait_for_timeout(500)
        check(page, f, (w, h))
        assert f.evaluate("() => window.studioTimeline.region()") == [3, 6], (w, h)
        assert f.locator(".mixer .loop input").is_checked()
        seen = [f.evaluate("() => window.studioDesk.bench(2.2)") and f.evaluate(T) for _ in range(3)]
        assert all(s["playing"] and lo <= s["position"] < hi for s in seen), (w, h, seen)


@pytest.mark.parametrize("w,h", [(390, 844), (360, 740)])
def test_59_1_the_sticky_title_bar_keeps_most_of_a_small_screen_for_the_music(studio, w, h):
    page, _, _ = studio(context=phone(w, h))
    f = open_piece(page)
    # on a phone the window itself scrolls (one column); scrolled to the arrangement's end
    f.evaluate("() => { const d = document.scrollingElement; d.scrollTop = d.scrollHeight; }")
    f.wait_for_function("() => document.scrollingElement.scrollTop > 200", timeout=10000)
    over = f.evaluate("""() => { const h = document.querySelector('#app .app > main > header').getBoundingClientRect();
        return [Math.max(0, Math.min(h.bottom, innerHeight) - Math.max(h.top, 0)), innerHeight]; }""")
    assert over[0] <= 0.2 * over[1], (w, over)   # scrolled, the title bar covers at most a fifth of the panel (decision 90)
