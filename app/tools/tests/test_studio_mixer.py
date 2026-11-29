"""US-41: Studio's mixer — per-part faders, effects (SoundCraft's DSP), a master fader; heard in Play."""
import re
import subprocess
from pathlib import Path

import pytest
from conftest import APP
from test_studio import studio, studio_url  # noqa: F401  (fixtures)
from test_studio_look import browser, look, open_piece  # noqa: F401

ROOT = APP.parent
DSP = APP / "studio" / "engine" / "crates" / "soundcraft-dsp"
UPSTREAM = ROOT / "research" / "soundcraft"                         # a local clone, when it is on this computer
PARTS = ("lead", "chords", "bass", "drums")                         # funk.classic suite 1


def slide(f, label, value):
    f.evaluate("([l, v]) => { const e = document.querySelector(`input[aria-label=\"${l}\"]`); e.value = String(v);"
               " e.dispatchEvent(new Event('input')); }", [label, value])


def play(page, f):
    look(page, "light")
    f.get_by_role("button", name="Play", exact=True).click()
    f.wait_for_function("() => window.studioDesk.level() > 0.01", timeout=10000)


# ---- 41.2: on the notes panel, heard in Play, kept per piece ----
def test_41_2_a_strip_per_part_and_a_master_fader(studio):
    page, _, _ = studio()
    f = open_piece(page)
    for p in PARTS:
        assert f.locator(f"input[aria-label='Volume {p}']").is_visible()
        assert f.locator(f"button[aria-label='Effects {p}']").is_visible()
    assert f.locator("input[aria-label='Master volume']").is_visible()
    f.click("button[aria-label='Effects bass']")
    fx = f.get_by_role("dialog", name="Effects bass")
    assert fx.is_visible() and "Studio" in fx.inner_text()                    # labelled: heard in Studio only
    assert fx.locator(".studio-tag").get_attribute("title") == \
        "Heard in Studio; Send gives the FM-1 volume and pan, mute and the effects stay here"   # what Send does (US-42)
    assert [fx.locator("input").nth(i).get_attribute("aria-label") for i in range(6)] == \
        [f"{x} bass" for x in ("Pan", "Low", "Mid", "High", "Compressor", "Reverb")]
    page.keyboard.press("Escape")
    assert f.get_by_role("dialog").count() == 0


def test_41_2_faders_change_what_play_sounds_like(studio):
    page, _, _ = studio()
    f = open_piece(page)
    play(page, f)
    slide(f, "Master volume", -60)
    f.wait_for_function("() => window.studioDesk.level() < 1e-4", timeout=5000)        # master down: silence
    slide(f, "Master volume", 0)
    f.wait_for_function("() => window.studioDesk.level() > 0.01", timeout=5000)
    for p in PARTS:
        slide(f, f"Volume {p}", -60)
    f.wait_for_function("() => window.studioDesk.level() < 1e-4", timeout=5000)        # every part down: silence
    slide(f, "Volume drums", 0)
    f.wait_for_function("() => window.studioDesk.level() > 0.01", timeout=5000)        # one part back: heard
    assert [s["gain_db"] for s in f.evaluate("() => window.studioDesk.call('mixer').strips")] == [-60, -60, -60, 0]


def test_41_2_settings_are_kept_per_piece_while_the_page_is_open(studio):
    page, _, _ = studio()
    f = open_piece(page)
    slide(f, "Volume lead", -12)
    f.click("button[aria-label='Effects chords']")
    slide(f, "Reverb chords", 0.5)
    page.keyboard.press("Escape")
    open_piece(page, "funk.classic suite 2")
    f.wait_for_function("() => window.studioMixer.state().title === 'funk.classic suite 2'")
    other = f.evaluate("() => window.studioMixer.state()")
    assert all(s["gain_db"] == 0 and s["reverb"] == 0 for s in other["strips"])        # a new piece starts flat
    open_piece(page, "funk.classic suite 1")
    f.wait_for_function("() => window.studioMixer.state().title === 'funk.classic suite 1'")
    assert f.locator("input[aria-label='Volume lead']").input_value() == "-12"
    desk = f.evaluate("() => window.studioDesk.call('mixer').strips")
    assert desk[0]["gain_db"] == -12 and desk[1]["reverb"] == 0.5                       # and the engine has them


# ---- 41.4: SoundCraft's files, credited ----
def blob(path):
    return subprocess.run(["git", "hash-object", str(path)], capture_output=True, text=True, check=True).stdout.strip()


def test_41_4_copied_soundcraft_files_are_listed_unchanged_with_their_licences():
    prov = (DSP / "PROVENANCE.md").read_text()
    listed = dict((p, b) for b, p in re.findall(r"^([0-9a-f]{40})  (\S+)$", prov, re.M))
    files = sorted(str(p.relative_to(DSP)) for p in (DSP / "src").rglob("*") if p.is_file())
    assert files and sorted(listed) == files, "every copied file is listed, and only those"
    assert all(blob(DSP / p) == b for p, b in listed.items()), "each copy is byte-identical to SoundCraft's"
    commit = re.search(r"at commit ([0-9a-f]{40})", prov).group(1)
    assert (DSP / "LICENSE-MIT").read_text().startswith("MIT License")
    assert "Apache License" in (DSP / "LICENSE-APACHE").read_text()
    for doc in (ROOT / "LICENSING.md", APP / "README.md"):
        text = doc.read_text()
        assert "SoundCraft" in text and "MIT OR Apache-2.0" in text, doc
    if (UPSTREAM / ".git").exists():                                                  # and against SoundCraft's own history
        up = subprocess.run(["git", "-C", str(UPSTREAM), "ls-tree", "-r", commit, "crates/dsp/src"],
                            capture_output=True, text=True)
        if up.returncode == 0:
            theirs = {line.split("\t")[1].removeprefix("crates/dsp/"): line.split()[2] for line in up.stdout.splitlines()}
            assert theirs == listed


# ---- 41.5: hostile ----
def test_41_5_bad_strip_values_are_refused_or_clamped(studio):
    page, _, _ = studio()
    f = open_piece(page)
    call = "([c, a]) => { try { return window.studioDesk.call(c, a) } catch (e) { return 'ERR ' + e } }"
    assert f.evaluate(call, ["strip", {"track": 99, "gain_db": 0}]).startswith("ERR no channel 100")
    assert "not a strip" in f.evaluate(call, ["strip", {"track": 0, "pan": "left"}])
    assert f.evaluate(call, ["strip", {}]).startswith("ERR missing track")
    assert f.evaluate(call, ["master", {}]).startswith("ERR missing gain_db")
    out = f.evaluate(call, ["strip", {"track": 0, "gain_db": 1e30, "pan": -5, "low": 99, "comp": 7, "reverb": -1}])
    assert out["strips"][0] == {"gain_db": 6, "pan": -1, "low": 12, "mid": 0, "high": 0, "comp": 1, "reverb": 0}
    assert f.evaluate(call, ["master", {"gain_db": -1e30}])["master"] == -60


def test_41_5_extremes_mutes_and_a_reload_mid_play_never_break_the_sound(studio):
    page, _, _ = studio()
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    f = open_piece(page)
    play(page, f)
    for t in range(len(PARTS)):
        f.evaluate("t => window.studioDesk.call('strip', {track: t, gain_db: 6, low: 12, mid: 12, high: 12, comp: 1, reverb: 1})", t)
    f.evaluate("() => window.studioDesk.call('master', {gain_db: 6})")
    ms, peak, finite = f.evaluate("() => window.studioDesk.bench(2)")
    assert finite and 0.1 < peak <= 1.0, (peak, finite)                               # loud, soft-clipped, no NaN
    for p in PARTS:
        f.click(f"button[aria-label='Mute {p}']")
    f.evaluate("() => window.studioDesk.bench(4)")                                     # the voices fade, the reverb's tail dies
    ms, peak, finite = f.evaluate("() => window.studioDesk.bench(0.5)")
    assert finite and peak < 1e-3, peak                                               # all muted: silence, nothing stuck
    page.reload()
    f = open_piece(page)
    assert f.evaluate("() => window.studioDesk.call('mixer')")["master"] == 0          # a reload starts clean
    assert not errors, errors


def test_41_5_eight_parts_with_every_effect_render_faster_than_twice_real_time(studio):
    page, _, _ = studio()
    f = open_piece(page)
    best = f.evaluate("""() => { let best = null;
        for (const g of window.studioDesk.call('gallery')) {
          const v = window.studioDesk.call('open_example', {id: g.id, seed: 1});
          if (!best || v.tracks.length > best[1]) best = [g.id, v.tracks.length];
        } return best; }""")
    f.evaluate("id => window.studioDesk.call('open_example', {id, seed: 1})", best[0])
    n = best[1]
    assert n >= 6, best                                                                # the widest example in the gallery
    for t in range(n):
        f.evaluate("t => window.studioDesk.call('strip', {track: t, gain_db: 0, low: 6, mid: -3, high: 4, comp: 0.7, reverb: 0.6})", t)
    f.evaluate("() => window.studioDesk.call('play', {})")
    ms, peak, finite = f.evaluate("() => window.studioDesk.bench(10)")
    assert finite and peak > 0.01
    assert ms < 5000, f"{n} parts, every effect: 10 s of sound took {ms:.0f} ms (budget 5000: twice real time)"


# ---- 41.1: the mix itself, rendered (studio/src/mixer_tests.rs, Rust) ----
MIX_TESTS = ("fader_at_the_floor_is_silence", "minus_6_db_is_half_the_amplitude", "pan_hard_left_silences_the_right",
             "low_shelf_minus_12_cuts_below_200_hz_by_9_db", "solo_leaves_only_the_soloed_channel",
             "everything_at_plus_6_never_passes_full_scale_or_nan", "reverb_send_adds_a_tail_after_the_note",
             "hostile_values_are_cleaned", "settings_stay_across_a_reload_of_the_same_channels",
             "minus_6_db_is_half_the_amplitude_on_the_right_too")


def test_41_1_the_mixer_renders_gain_pan_eq_solo_reverb_and_clips_softly():
    import os
    env = {**os.environ, "PATH": f"{os.path.expanduser('~/.cargo/bin')}:{os.environ['PATH']}"}
    r = subprocess.run(["cargo", "test", "--release", "-p", "studio", "--manifest-path",
                        str(APP / "studio" / "engine" / "Cargo.toml"), "--lib", "mixer::tests", "--", "--test-threads=4"],
                       capture_output=True, text=True, env=env, timeout=900)
    out = r.stdout + r.stderr
    assert r.returncode == 0, out[-3000:]
    for name in MIX_TESTS:
        assert f"mixer::tests::test_41_1_{name} ... ok" in out, name


def test_41_2_each_parts_fader_changes_that_parts_measured_level(studio):
    """one part heard alone (the others muted): rendered on, it sounds; its own fader down, silence; back up, it sounds"""
    page, _, _ = studio()
    f = open_piece(page)
    play(page, f)
    peak = lambda s: f.evaluate("s => window.studioDesk.bench(s)", s)[1]             # noqa: E731
    sounds = lambda: any(peak(1) > 0.005 for _ in range(32))                          # noqa: E731  (renders on until it plays)
    for p in PARTS:
        others = [q for q in PARTS if q != p]
        for q in others:
            f.click(f"button[aria-label='Mute {q}']")
        assert sounds(), f"{p} alone sounds"
        slide(f, f"Volume {p}", -60)
        peak(1)                                                                       # the tail fades
        assert max(peak(0.5) for _ in range(4)) < 1e-4, f"{p} down: silence"
        slide(f, f"Volume {p}", 0)
        assert sounds(), f"{p} back up sounds"
        for q in others:
            f.click(f"button[aria-label='Mute {q}']")


def _brief(n, title):
    import json
    from test_engine import BRIEFS
    b = json.loads((BRIEFS / "hiphop-lofi-1.json").read_text())
    roles = ["lead", "counter", "chords", "pad", "bass", "drums", "percussion", "arp"]
    src = b["tracks"]
    b["tracks"] = [{**src[k % len(src)], "id": roles[k], "role": roles[k]} for k in range(n)]
    b["identity"]["title"] = title
    return json.dumps(b)


def test_41_5_solo_then_a_new_take_one_and_eight_parts_and_effects_while_fitting(studio):
    from test_studio_t2m import make
    errors = []
    page, _, _ = studio()
    page.on("pageerror", lambda e: errors.append(str(e)))
    f = open_piece(page)
    play(page, f)
    f.click("button[aria-label='Solo lead']")
    seed = f.evaluate("() => window.studioDesk.call('view').seed")
    f.click("button:has-text('New take')")                                   # the solo'd take replaced
    f.wait_for_function("s => window.studioDesk.call('view').seed !== s", arg=seed)
    ms, peak, finite = f.evaluate("() => window.studioDesk.bench(1)")
    assert finite, "a new take after a solo: no NaN"
    page, _, _ = studio(script=[("reply", _brief(1, "One Part")), ("reply", _brief(8, "Eight Parts"))])
    page.on("pageerror", lambda e: errors.append(str(e)))
    from test_studio_t2m import frame
    f = frame(page)
    for title in ("One Part", "Eight Parts"):
        make(f)
        f.locator("h2", has_text=title).wait_for(timeout=30000)
        n = len(f.evaluate("() => window.studioDesk.call('view').tracks"))
        f.wait_for_function("n => window.studioMixer.state().strips.length === n", arg=n)
        assert n == (1 if title == "One Part" else 8), (title, n)
        for t in range(n):
            f.evaluate("t => window.studioDesk.call('strip', {track: t, low: 12, comp: 1, reverb: 1, pan: -1})", t)
        f.get_by_role("button", name="Play", exact=True).click()
        made = f.evaluate("() => { const m = window.studioDesk.fitted(); return [m.channels, m.f1p.length] }")   # Send's fit, effects on
        assert 1 <= made[0] <= n and made[1] > 48, made                       # (fit keeps what the FM-1 can play)
        ms, peak, finite = f.evaluate("() => window.studioDesk.bench(1)")
        assert finite and peak <= 1.0, (title, peak)
        f.get_by_role("button", name="Stop", exact=True).click() if f.get_by_role("button", name="Stop", exact=True).count() else None
    assert not errors, errors


def test_41_2_each_strip_has_a_pan_and_the_fx_panels_pan_follows_it(studio):
    page, _, _ = studio()
    f = open_piece(page)
    for p in PARTS:
        assert f.locator(f".strip input[aria-label='Pan {p}']").is_visible()
    slide(f, "Pan lead", -0.5)
    assert f.evaluate("() => window.studioDesk.call('mixer').strips")[0]["pan"] == -0.5      # the engine has it
    f.click("button[aria-label='Effects lead']")
    fx = f.get_by_role("dialog", name="Effects lead")
    assert fx.locator("input[aria-label='Pan lead']").input_value() == "-0.5"              # the FX panel shows it
    fx.locator("input[aria-label='Pan lead']").evaluate("e => { e.value = '0.3'; e.dispatchEvent(new Event('input')); }")
    assert f.locator(".strip > .studio-add input[aria-label='Pan lead']").input_value() == "0.3"   # and the strip follows
    assert f.evaluate("() => window.studioMixer.state().strips")[0]["pan"] == 0.3


def test_41_5_a_solo_on_a_part_the_next_piece_lacks_does_not_silence_it(studio):
    import json
    from test_engine import BRIEFS
    from test_studio_t2m import frame, make
    b = json.loads((BRIEFS / "hiphop-lofi-1.json").read_text())
    b["tracks"] = [{**t, "id": "bass", "role": "bass"} for t in b["tracks"] if t["role"] == "bass"][:1]
    b["identity"]["title"] = "Bass Only"
    page, _, _ = studio(script=[("reply", json.dumps(b))])
    f = open_piece(page)
    play(page, f)
    f.click("button[aria-label='Solo chords']")                               # chords alone (strip 2: a solo kept by
                                                                              # position would silence the bass)
    f = frame(page)
    make(f)                                                                   # a new piece with no lead at all, made
                                                                              # while playing (US-56: it opens)
    f.locator("h2", has_text="Bass Only").wait_for(timeout=30000)
    f.get_by_role("button", name="Play", exact=True).click()
    peaks = [f.evaluate("() => window.studioDesk.bench(1)")[1] for _ in range(24)]   # its bass comes in after ~12 s
    assert max(peaks) > 0.05, peaks                                           # heard: the solo did not stick


def test_41_2_the_strip_pan_moves_the_open_fx_panels_pan_and_nothing_else(studio):
    page, _, _ = studio()
    f = open_piece(page)
    f.click("button[aria-label='Effects lead']")
    fx = f.get_by_role("dialog", name="Effects lead")
    low = fx.locator("input[aria-label='Low lead']").input_value()
    f.locator(".strip > .studio-add input[aria-label='Pan lead']").evaluate(
        "e => { e.value = '0.7'; e.dispatchEvent(new Event('input')); }")     # the strip's pan, panel open
    assert fx.locator("input[aria-label='Pan lead']").input_value() == "0.7"
    assert fx.locator("input[aria-label='Low lead']").input_value() == low   # the EQ did not move with it


# ---- US-56: a piece made while Play is running opens (and the old one stops: the engine never plays a piece not shown) ----
SAVED = "() => Object.keys(JSON.parse(localStorage.getItem('composer-studio.t2m-projects') || '{}')).length"


def _titled(title):
    import json
    from test_engine import BRIEFS
    b = json.loads((BRIEFS / "hiphop-lofi-1.json").read_text())
    b["identity"]["title"] = title
    return json.dumps(b)


def _opened_stopped(f, title):
    f.locator("h2", has_text=title).wait_for(timeout=30000)
    assert f.evaluate("() => window.studioDesk.call('view').title") == title
    f.wait_for_function("() => !window.studioDesk.call('transport').playing", timeout=5000)   # the old piece is not heard
    f.get_by_role("button", name="Play", exact=True).wait_for(timeout=5000)                  # the window agrees


def test_56_1_make_it_while_playing_opens_the_new_piece_and_play_plays_it(studio):
    from test_studio_t2m import make
    page, calls, _ = studio(script=[("reply", _titled("Made While Playing"))])
    f = open_piece(page)
    play(page, f)
    make(f)
    _opened_stopped(f, "Made While Playing")
    assert len(calls) == 1
    f.get_by_role("button", name="Play", exact=True).click()
    f.wait_for_function("() => window.studioDesk.call('transport').playing", timeout=5000)
    f.wait_for_function("() => window.studioDesk.level() > 0.01", timeout=20000)             # the new piece sounds
    assert f.evaluate("() => window.studioDesk.call('view').title") == "Made While Playing"


def test_56_2_make_it_twice_while_playing_or_stop_during_the_reply_one_piece_no_stale_play(studio):
    page, calls, _ = studio(script=[("slow", _titled("Only Once")), ("reply", _titled("Never Asked"))])
    f = open_piece(page)
    before = f.evaluate(SAVED)
    play(page, f)
    f.fill("textarea", "slow sad lofi in D minor at 80 bpm")
    f.evaluate("() => { const b = [...document.querySelectorAll('button')].find((x) => x.textContent === 'Make it');"
               " b.click(); b.click(); }")                                     # twice, before it can grey out, playing
    _opened_stopped(f, "Only Once")
    page.wait_for_timeout(1500)
    assert len(calls) == 1 and f.evaluate(SAVED) == before + 1                 # one piece made, one saved
    assert f.locator("h2", has_text="Never Asked").count() == 0
    page, calls, _ = studio(script=[("slow", _titled("Stopped Meanwhile"))])
    f = open_piece(page)
    play(page, f)
    f.fill("textarea", "slow sad lofi in D minor at 80 bpm")
    f.evaluate("() => { const by = (t) => [...document.querySelectorAll('button')].find((x) => x.textContent === t);"
               " by('Make it').click(); by('Stop').click(); }")              # Stop while the reply is on its way
    _opened_stopped(f, "Stopped Meanwhile")
    assert f.evaluate("() => window.studioDesk.bench(1)")[1] < 1e-3           # silence: nothing stale left playing
