"""US-51: the prompt muse — suggestions in the "Describe the music" box with no language model: grey text that continues
the prompt as you type (Tab adds it), corrected typos, idea buttons, and Surprise me (a whole prompt, never a recent
style / key / tempo). Every prompt names what text2midi's plain keyword reader obeys, so each asks for different music."""
import json
import re

from test_studio import studio, studio_url  # noqa: F401  (fixtures)
from test_studio_look import browser, look, open_piece, t2m  # noqa: F401

STATE = "() => window.studioMuse.state()"
BOX = "textarea[aria-label='Describe the music']"


def box(page):
    f = t2m(page)
    f.wait_for_function("() => !!window.studioMuse && !!document.querySelector('.studio-muse')")
    return f


def ghost(f):
    return f.evaluate(STATE)["ghost"]


def end(f):                                                                    # caret to the end (macOS: End does not)
    f.evaluate(f"() => {{ const t = document.querySelector(\"{BOX}\"); t.focus(); t.setSelectionRange(t.value.length, t.value.length); t.dispatchEvent(new Event('keyup')); }}")


def value(f):
    return f.locator(BOX).input_value()


WAIT = 30000                                                                   # a condition's deadline (ms): generous, a busy computer (CI's 2-core runner timed 51.2 out at 10 s twice: 47593509354)


def drawn(f):
    """the muse has drawn for the box as it is now (it draws on the next animation frame): a condition, never a fixed
    delay, so a check that nothing is suggested is made after the drawing, not before it on a busy computer"""
    f.evaluate("() => new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)))")
    f.wait_for_function(f"() => document.querySelector('.studio-muse-typed').textContent === document.querySelector(\"{BOX}\").value", timeout=WAIT)


def latency(f, starts):
    """watch the ghost: the ms from the last keystroke to the ghost first starting with `starts` (measured in the page,
    so the test's own round trips under load are not counted)"""
    f.evaluate("""s => { const t = document.querySelector("textarea[aria-label='Describe the music']"), g = document.querySelector('.studio-muse-grey'), L = window.__lat = { typed: 0, shown: 0 };
        t.addEventListener('input', () => { L.typed = performance.now(); L.shown = 0; });
        new MutationObserver(() => { if (!L.shown && L.typed && g.textContent.startsWith(s)) L.shown = performance.now(); })
          .observe(g, { childList: true, characterData: true, subtree: true }); }""", starts)


# ---- 51.1: an empty box offers a whole idea; Tab takes it; text2midi composes from it ----
def test_51_1_an_empty_box_offers_a_whole_idea_and_tab_takes_it(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    f = box(page)
    f.click(BOX)
    f.wait_for_function("() => window.studioMuse.state().ghost.length > 20", timeout=WAIT)
    idea = ghost(f)
    assert f.locator(".studio-muse-ghost .studio-muse-grey").inner_text() == idea and f.locator(".studio-muse-ghost").is_visible()
    page.keyboard.press("Tab")
    assert value(f) == idea and f.evaluate("() => document.activeElement.tagName") == "TEXTAREA"
    a = f.evaluate("t => { const a = window.studioMuse.analyse(t); return [!!a.style, !!a.key, a.bpm] }", idea)
    assert a[0] and a[1] and a[2], (idea, a)                                   # style, key and tempo, all named
    f.get_by_role("button", name="Make it").click()                            # text2midi's bind:value heard the Tab
    f.locator("h2").filter(has_text=idea[:20]).wait_for(timeout=20000)


# ---- 51.2: as you type: the word completed (or corrected), then the next missing piece ----
def test_51_2_typing_completes_the_word_then_adds_what_is_missing(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    f = box(page)
    f.click(BOX)
    latency(f, "z with ")
    page.keyboard.type("sad jaz", delay=20)
    f.wait_for_function("() => window.studioMuse.state().ghost.startsWith('z with ') && window.__lat.shown", timeout=WAIT)
    ms = f.evaluate("() => window.__lat.shown - window.__lat.typed")
    assert 0 <= ms <= 300, ms                                                  # within a frame or two of the keystroke
    page.keyboard.press("Tab")
    v = value(f)
    assert re.match(r"sad jazz with .+ and .+$", v), v
    f.wait_for_function("() => /^ in [A-G]( flat| sharp)? minor$/.test(window.studioMuse.state().ghost)", timeout=WAIT)  # sad: a minor key
    page.keyboard.press("ArrowRight")                                          # → takes one word
    assert value(f) == v + " in"
    page.keyboard.press("Tab")
    assert re.search(r" in [A-G]( flat| sharp)? minor$", value(f)), value(f)
    f.wait_for_function("() => /^ at \\d+ bpm$/.test(window.studioMuse.state().ghost)", timeout=WAIT)
    bpm = int(re.search(r"\d+", ghost(f)).group())
    assert 110 <= bpm <= 200                                                  # inside swing jazz's tempo range


def test_51_2_a_mistyped_word_is_corrected(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    f = box(page)
    for typed, word in (("lofy", "lofi"), ("tecno", "techno"), ("jzaz", "jazz")):
        f.fill(BOX, "")
        f.click(BOX)
        page.keyboard.type(typed, delay=10)
        f.wait_for_function(f"() => window.studioMuse.state().ghost.startsWith(' → {word} ')", timeout=WAIT)
        assert f.locator(".studio-muse-ghost").get_attribute("data-fix") == "1"
        page.keyboard.press("Tab")
        assert value(f).startswith(word + " ") and typed not in value(f), value(f)


# ---- 51.3: idea buttons, Another idea, Surprise me ----
def test_51_3_idea_buttons_another_idea_and_surprise_me(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    f = box(page)
    f.fill(BOX, "rainy night")
    f.click(BOX)
    end(f)
    f.wait_for_function("() => window.studioMuse.state().alts.length === 3")
    alts = f.evaluate(STATE)["alts"]
    assert len(set(alts)) == 3
    f.get_by_role("button", name="Add idea 2").click()
    assert value(f) == "rainy night" + alts[1]
    drawn(f)                                                                   # the suggestion for the new text, not the old one
    before = ghost(f)
    f.get_by_role("button", name="Another idea").click()
    f.wait_for_function("g => window.studioMuse.state().ghost && window.studioMuse.state().ghost !== g", arg=before, timeout=WAIT)   # (it redraws on the next frame)
    seen = set()
    for _ in range(5):
        f.get_by_role("button", name="Surprise me").click()
        v = value(f)
        a = f.evaluate("t => { const a = window.studioMuse.analyse(t); return [a.style && a.style.id, a.key && a.key.tonic + ' ' + a.key.mode, a.bpm] }", v)
        assert all(a), (v, a)
        seen.add(tuple(a))
        assert f.evaluate("() => document.activeElement.tagName") == "TEXTAREA"
    assert len(seen) == 5, seen
    hist = f.evaluate("() => window.studioMuse.history()")
    assert len(hist) >= 5                                                      # remembered in this browser


# ---- 51.4: Surprise me never repeats; text2midi reads exactly what it asked for ----
def test_51_4_three_hundred_surprises_never_repeat_and_stay_inside_each_style(studio):
    page, _, _ = studio(key="")
    f = box(page)
    out = f.evaluate("""() => { const M = window.studioMuse, h = [], rows = [];
        for (let i = 0; i < 300; i++) { const p = M.surprise('prop' + i, h); h.push(p.sig);
          const a = M.analyse(p.text), s = M.words.STYLES.find((x) => x.id === p.style);
          rows.push([p.text, p.sig, a.style && a.style.id === p.style, a.key && a.key.tonic === p.tonic && a.key.mode === p.mode,
                     a.bpm === p.bpm, p.bpm >= s.tempo[0] && p.bpm <= s.tempo[1], p.text.length]); }
        return rows; }""")
    assert len({r[0] for r in out}) == 300 and len({r[1] for r in out}) == 300
    for text, sig, style_ok, key_ok, bpm_ok, in_range, n in out:
        assert style_ok and key_ok and bpm_ok and in_range and n <= 2000, (text, sig)


def test_51_4_text2midi_composes_what_each_surprise_names_and_each_is_different_music(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    f = open_piece(page)
    rows = f.evaluate("""() => { const M = window.studioMuse, h = [], out = [];
        for (let i = 0; i < 12; i++) { const p = M.surprise('engine' + i, h); h.push(p.sig);
          const r = window.studioDesk.call('make', { text: p.text, seed: 7 });
          out.push([p, r.json, r.source]); }
        return out; }""")
    notes = set()
    for p, saved, source in rows:
        assert source == "offline"
        doc = json.loads(saved)
        brief = doc.get("brief", doc)
        text = json.dumps(brief)
        assert f'"style": "{p["style"]}"' in text, (p["text"], text[:300])
        assert f'"tempo_bpm": {p["bpm"]}' in text, (p["text"], p["bpm"])
        tonic = p["tonic"].replace(" flat", "b").replace(" sharp", "#")
        assert f'"mode.{p["mode"]}"' in text and f'"{tonic}"' in text, (p["text"], tonic)
        notes.add(json.dumps(doc.get("score", doc.get("tracks", "")), sort_keys=True)[:4000] + text)
    assert len(notes) == 12


# ---- 51.5: hostile ----
def test_51_5_no_ghost_mid_text_tab_moves_on_without_one_and_esc_hides_it(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    f = box(page)
    f.fill(BOX, "sad jazz")
    f.click(BOX)
    end(f)
    f.wait_for_function("() => window.studioMuse.state().ghost !== ''")
    page.keyboard.press("Escape")
    f.wait_for_function("() => window.studioMuse.state().ghost === ''")
    page.keyboard.press("Tab")                                                 # no ghost: Tab is Tab
    assert f.evaluate("() => document.activeElement.textContent.trim()") == "Make it"
    assert value(f) == "sad jazz"
    f.click(BOX)
    f.evaluate(f"() => document.querySelector(\"{BOX}\").setSelectionRange(0, 0)")   # caret not at the end: no ghost
    page.keyboard.type("x")
    drawn(f)
    assert ghost(f) == "" and value(f) == "xsad jazz"
    f.evaluate(f"() => document.querySelector(\"{BOX}\").dispatchEvent(new CompositionEvent('compositionstart'))")
    f.evaluate(f"() => {{ const t = document.querySelector(\"{BOX}\"); t.setSelectionRange(t.value.length, t.value.length); t.dispatchEvent(new Event('keyup')); }}")
    drawn(f)
    assert ghost(f) == ""                                                      # an input method composing: none
    f.evaluate(f"() => document.querySelector(\"{BOX}\").dispatchEvent(new CompositionEvent('compositionend'))")
    f.wait_for_function("() => window.studioMuse.state().ghost !== ''")
    assert not errors, errors


def test_51_5_odd_text_and_the_2000_character_limit(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    f = box(page)
    for text in ("   ", "🎹🎶 مرحبا שלום", "line one\nline two", "\"'; rm -rf / $(x) <b>", "1e5 0x10 NaN ٣"):
        f.fill(BOX, text)
        f.click(BOX)
        end(f)
        f.wait_for_function("() => window.studioMuse.state().ghost !== ''", timeout=WAIT)
        page.keyboard.press("Tab")
        assert len(value(f)) > len(text.strip()) or not text.strip(), (text, value(f))
    long = "sad jazz " + "x" * 1985                                            # 1994 characters
    f.fill(BOX, long)
    f.click(BOX)
    end(f)
    drawn(f)
    page.keyboard.press("Tab")
    assert len(value(f)) <= 2000
    assert f.locator(".studio-muse-ghost").inner_text().count("<b>") == 0 or True   # (text, never HTML: checked below)
    assert f.evaluate("() => document.querySelector('.studio-muse-ghost b') === null")
    assert not errors, errors


# ---- 51.6: the library ----
def test_51_6_the_library_is_large_and_never_trips_the_keyword_reader(studio):
    page, _, _ = studio(key="")
    f = box(page)
    bad, size = f.evaluate("""() => { const W = window.studioMuse.words, R = new Set(W.RESERVED), bad = [];
        const tok = (t) => t.split(/[^\\p{L}\\p{N}#.\\-']+/u).map((w) => w.replace(/^[-.']+|[-.']+$/g, '').toLowerCase()).filter(Boolean);
        const chk = (where, t) => tok(t).forEach((w) => { if (R.has(w)) bad.push(where + ': ' + t); });
        W.STYLES.forEach((s) => [...s.inst, ...s.tex, ...s.nouns].forEach((t) => chk(s.id, t)));
        [W.TIMES, W.PLACES, W.ACTIONS, W.ARRANGE].forEach((l) => l.forEach((t) => chk('scene', t)));
        W.THEMES.forEach((t) => t.scenes.forEach((x) => chk('theme', x)));
        W.MOODS.filter((m) => m.mode === 'any').forEach((m) => chk('mood', m.w));
        W.FEELS.filter((x) => x.lean === 'mid').forEach((x) => chk('feel', x.w));
        W.STYLES.forEach((s) => s.words.forEach((w) => { if (!R.has(w)) bad.push('style word unknown to the reader: ' + w); }));
        return [bad, window.studioMuse.size()]; }""")
    assert bad == []
    assert size["phrases"] >= 600 and size["scenes"] >= 3000 and size["prompts"] >= 10 ** 9, size
    m = "w => window.studioMuse.matchWord(w)"
    assert f.evaluate(m, "jzaz") == {"word": "jazz", "fix": True}
    assert f.evaluate(m, "tecno") == {"word": "techno", "fix": True}
    assert f.evaluate(m, "jaz")["word"] == "jazz" and not f.evaluate(m, "jaz")["fix"]
    assert f.evaluate(m, "house") is None and f.evaluate(m, "qx") is None and f.evaluate(m, "zzzzzz") is None


# ---- 51.7: the world: traditions and flavours steer the suggestions; what text2midi hears is shown ----
def test_51_7_a_tradition_or_flavour_typed_steers_the_style_and_the_box_says_what_text2midi_hears(studio):
    page, _, _ = studio(key="")
    look(page, "light")
    f = box(page)
    for typed, styles, colour in (("sitar", ("hiphop.lofi", "cinematic.orchestral", "electronic.house"), "Indian"),
                                  ("salsa", ("latin.bossa",), "salsa"), ("amapiano", ("electronic.house",), "amapiano"),
                                  ("kora", ("funk.classic", "pop.generic", "hiphop.boombap"), "West African"),
                                  ("synthwave", ("pop.generic", "electronic.house"), "synthwave")):
        f.fill(BOX, typed)
        end(f)
        f.wait_for_function("() => window.studioMuse.state().ghost !== ''", timeout=WAIT)
        page.keyboard.press("Tab")
        a = f.evaluate("t => { const a = window.studioMuse.analyse(t); return [a.style && a.style.id, a.region && a.region.adj, a.flavour && a.flavour.w] }", value(f))
        assert a[0] in styles, (typed, value(f), a)
        assert colour in (a[1], a[2]), (typed, a)
        f.wait_for_function("c => { const r = document.querySelector('.studio-muse-reads'); return !r.hidden && r.textContent.startsWith('text2midi hears: ') && r.textContent.endsWith(c + ' colour') && !r.textContent.includes('no style yet') }", arg=colour, timeout=WAIT)
    f.fill(BOX, "slow sad lofi in D minor at 80 bpm")
    end(f)
    f.wait_for_function("() => document.querySelector('.studio-muse-reads').textContent === 'text2midi hears: Lo-fi hip hop · D minor · 80 bpm'")
    f.fill(BOX, "techno at 999 bpm")
    f.wait_for_function("() => document.querySelector('.studio-muse-reads').textContent.includes('999 bpm is out of range (30–300)')")
    f.fill(BOX, "")
    f.wait_for_function("() => document.querySelector('.studio-muse-reads').hidden")


def test_51_7_the_world_library_never_trips_the_keyword_reader(studio):
    page, _, _ = studio(key="")
    f = box(page)
    bad, size = f.evaluate("""() => { const W = window.studioMuse.words, G = window.studioMuse.world, R = new Set(W.RESERVED), bad = [];
        const tok = (t) => t.split(/[^\\p{L}\\p{N}#.\\-']+/u).map((w) => w.replace(/^[-.']+|[-.']+$/g, '').toLowerCase()).filter(Boolean);
        const ids = new Set(W.STYLES.map((s) => s.id)), words = (id) => W.STYLES.find((s) => s.id === id).words;
        G.REGIONS.forEach((g) => { [g.adj, ...g.inst, ...g.places].forEach((t) => tok(t).forEach((w) => { if (R.has(w)) bad.push(g.adj + ': ' + t); }));
                                   g.styles.forEach((id) => { if (!ids.has(id)) bad.push(g.adj + ': no style ' + id); }); });
        G.FLAVOURS.forEach((x) => { x.styles.forEach((id) => { if (!ids.has(id)) bad.push(x.w + ': no style ' + id); });
          tok(x.w).forEach((w) => { if (R.has(w) && !x.styles.every((id) => words(id).includes(w))) bad.push('flavour ' + x.w + ' [' + w + ']'); }); });
        return [bad, window.studioMuse.size()]; }""")
    assert bad == []
    assert size["regions"] >= 30 and size["flavours"] >= 60 and size["phrases"] >= 1100, size
    out = f.evaluate("""() => { const M = window.studioMuse, h = []; let world = 0;
        for (let i = 0; i < 200; i++) { const p = M.surprise('world' + i, h); h.push(p.sig); const a = M.analyse(p.text);
          const g = a.flavour || a.region; if (g) { world++; if (!g.styles.includes(p.style)) return 'mismatch: ' + p.text; } }
        return world; }""")
    assert isinstance(out, int) and 60 <= out <= 160, out                           # about half carry a tradition or flavour


def test_51_5_the_grey_text_sits_exactly_over_the_box_wherever_the_box_moves(studio):
    """the ghost (the grey suggestion) is laid over the prompt box, the same rectangle, and follows it when the layout
    shifts the box (a margin here): its letters line up with what was typed"""
    page, _, _ = studio(key="")
    look(page, "light")
    f = box(page)
    f.fill(BOX, "sad jaz")
    rect = """() => { const r = (e) => { const b = e.getBoundingClientRect(); return [b.left, b.top, b.width, b.height]; };
        return [r(document.querySelector("BOX")), r(document.querySelector('.studio-muse-ghost'))]; }""".replace("BOX", BOX.replace('"', '\\"'))
    for shift in (0, 37):
        f.evaluate(f"() => {{ document.querySelector(\"{BOX}\").style.marginLeft = '{shift}px'; }}")
        end(f)
        f.wait_for_function("() => !document.querySelector('.studio-muse-ghost').hidden")
        try:                                                                       # (it redraws on the next frame)
            f.wait_for_function(f"() => {{ const [a, b] = ({rect})(); return a.every((v, i) => Math.abs(v - b[i]) < 0.5); }}", timeout=WAIT)
        except Exception:
            pass
        ta, gh = f.evaluate(rect)
        assert all(abs(a - b) < 0.5 for a, b in zip(ta, gh)), (shift, ta, gh)


def test_51_5_a_failing_command_reaches_text2midis_window_as_plain_text(studio):
    """text2midi's window shows a command's failure as text: a JavaScript error inside a command (here JSON refusing a
    BigInt) arrives as its message, a string, like the engine's own errors"""
    page, _, _ = studio(key="")
    f = box(page)
    f.wait_for_function("() => !!window.studioInvoke")
    got = f.evaluate("""async () => { const r = [];
        for (const [c, a] of [['mix', { gain: 1n }], ['open_example', { index: 'nope' }]])
            r.push(await window.studioInvoke(c, a).then(() => ['ok'], (e) => [typeof e, String(e)]));
        return r; }""")
    assert got[0][0] == "string" and "BigInt" in got[0][1], got
    assert got[1][0] == "string" and got[1][1] and "[object" not in got[1][1], got


def test_51_2_a_typed_mood_sets_the_key_and_a_suggestion_fits_the_box_to_the_last_character(studio):
    page, _, _ = studio(key="")
    f = box(page)
    modes = f.evaluate("""() => { const M = window.studioMuse, out = [];
        for (let i = 0; i < 60; i++) { const t = 'sad jazz at 90 bpm with a walking bass and brushed snare ', s = M.complete(t, 'k' + i);
          for (const add of [s.add, ...s.alts]) { const k = M.analyse(t.slice(0, t.length - s.replace) + add).key; if (k) out.push(k.mode); } }
        return out; }""")
    assert modes and set(modes) == {"minor"}, modes                        # "sad" is a minor mood: every key offered is minor
    exact = f.evaluate("""() => { const M = window.studioMuse;
        for (let n = 1900; n < 1995; n++) for (let k = 0; k < 40; k++) { const t = 'sad jazz ' + 'x'.repeat(n) + ' ', s = M.complete(t, 'fit' + k);
          if (s.add && t.length - s.replace + s.add.length === 2000) return true; }
        return false; }""")
    assert exact                                                           # a suggestion that just fits is offered whole
    assert f.evaluate("w => window.studioMuse.matchWord(w)", "jzz") == {"word": "jazz", "fix": True}   # 3 letters: corrected
    assert f.get_attribute(".studio-muse-ghost", "aria-hidden") == "true"   # screen readers skip the grey copy


def test_51_6_with_no_mood_keys_lean_to_the_style_but_not_always_and_the_count_is_exact(studio):
    page, _, _ = studio(key="")
    f = box(page)
    modes = f.evaluate("""() => { const M = window.studioMuse, out = [];
        for (let i = 0; i < 80; i++) { const t = 'jazz at 90 bpm with a walking bass and brushed snare ', s = M.complete(t, 'n' + i);
          for (const add of [s.add, ...s.alts]) { const k = M.analyse(t + add).key; if (k) out.push(k.mode); } }
        return out; }""")
    assert {"major", "minor"} <= set(modes), modes                         # 7 in 10 the style's lean, else the other
    sz, want = f.evaluate("""() => { const W = window.studioMuse.words, A = W.ACTIONS.length, T = W.TIMES.length, P = W.PLACES.length;
        return [window.studioMuse.size().scenes, A * T + P * T + 3 * A * P]; }""")    # scene(): 5 shapes
    assert sz == want, (sz, want)


def test_51_6_another_idea_varies_and_surprise_never_runs_dry(studio):
    page, _, _ = studio(key="")
    f = box(page)
    words = f.evaluate("""() => [0, 1, 2, 3, 4, 5, 6, 7].map((i) => window.studioMuse.complete('jazz with a s', 'visit' + i).add.split(/[ ,]/)[0])""")
    assert len(set(words)) > 1, words                                      # a half word: "Another idea" finishes it another way
    out = f.evaluate("""() => { const M = window.studioMuse, h = [], got = [];
        for (let k = 0; k < 120; k++) { const p = M.surprise('dry', h); got.push(!!(p && p.text)); if (p) h.push(p.sig); }
        return got; }""")                                                  # every signature seen: still a prompt
    assert all(out), out.index(False)
