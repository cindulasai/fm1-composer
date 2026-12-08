"""US-98 (the user's design): PRESETS picks a sound's type, ALGORITHM the sound in that type, before playing, while
playing and after (host mode). NEW SONG: the picked part's PRESETS goes STYLE'S (the style's palette, as before), KEYS ..
FX, DRUMS; ALGORITHM walks the type's sounds; a type sets the part's role by its category and the composed song keeps the
sound (EVOLVE never moves it, ENV composes again with it); back on STYLE'S, the plan's role and the style's sound. The key
and mood moved from ALGORITHM to OCT - / +. PLAYER: tests/test_browse.py (72.4-72.9, the knobs swapped)."""
import re
from conftest import UI, run_host, screen_raw
from test_ui import script, at
from test_evolve_hand import fx_sound

SAVE, PLAY, ENV, OCT_DOWN, OCT_UP = 9, 12, 4, 0, 1
SELECT, ALGORITHM, KNOB4, PRESETS = 0, 1, 5, 6
TO_DRONES = 8                                    # STYLE'S, KEYS, PADS, BASS, LEADS, BELLS, STRINGS, VOICES, DRONES


def foot(log, a, b):
    return [t for y, t in at(log, a, b) if t.startswith("PART ")]


def raw(log, a, b=10 ** 9):
    return [(y, x, t) for ms, y, x, c, t in screen_raw(log) if a <= ms < b]


def test_98_1_new_song_presets_the_type_algorithm_the_sound_the_song_keeps_it_and_its_role(tmp_path):
    lines = ["200 btn 9", "500 enc 5 2", f"800 enc {PRESETS} {TO_DRONES}", f"1000 enc {ALGORITHM} 2", "1300 btn 12"]
    log, _ = run_host(script(tmp_path, "nsp1", lines, 4000))
    assert "PART 3: STYLE'S · PRESETS: TYPE" in foot(log, 500, 800), "STYLE'S at first: the plan"
    assert "PART 3: DRONES · RAW DRONE" in foot(log, 800, 1000), "PRESETS: the type, on its first sound"
    assert [t for y, x, t in raw(log, 800, 1000) if t == "3 DRONE"], "its role: DRONE"
    assert "PART 3: DRONES · DIRT DRONE" in foot(log, 1000, 1300), "ALGORITHM: the sound in it"
    assert fx_sound(tmp_path, "nsp1fx", lines, 3000, part=3) == "DIRT DRONE", "composed with it"
    roles = {t for y, x, t in raw(log, 1300) if x == 30}          # (US-109: the role at x 30)
    assert {"DRUMS", "BASS", "DRONE", "LEAD"} <= roles, roles


def test_98_2_the_pick_stays_through_evolve_and_env_style_s_gives_the_plan_back(tmp_path):
    lines = ["200 btn 9", "500 enc 5 2", f"800 enc {PRESETS} {TO_DRONES}", f"1000 enc {ALGORITHM} 2", "1300 btn 12",
             "40000 btn 4", "40300 btn 4"]                 # PLAY (EVOLVE); ENV twice at 40 s (unsaved: asked)
    log, _ = run_host(script(tmp_path, "nsp2", lines, 43000))
    assert fx_sound(tmp_path, "nsp2a", lines[:5], 20000, part=3) == "DIRT DRONE", "part 3 keeps DIRT DRONE through EVOLVE"
    assert fx_sound(tmp_path, "nsp2b", lines, 42000, part=3) == "DIRT DRONE", "and through ENV"
    assert re.search(r"^ *4\d{4} ms  GEN \d+ \d+$", log, re.M), "ENV composed again"
    back = ["200 btn 9", "500 enc 5 2", f"800 enc {PRESETS} {TO_DRONES}", f"1000 enc {PRESETS} {-TO_DRONES}",
            f"1100 enc {ALGORITHM} 1", "1300 btn 12"]
    log, _ = run_host(script(tmp_path, "nsp3", back, 3000))
    assert "PART 3: STYLE'S · PRESETS: TYPE" in foot(log, 1000, 1100) and [t for y, x, t in raw(log, 1000, 1100) if t == "3 CHORDS"]
    assert [t for y, t in at(log, 1100, 1300) if t == "PRESETS FIRST: SOUND TYPE"], "STYLE'S: ALGORITHM says what first"
    assert fx_sound(tmp_path, "nsp3fx", back, 2500, part=3) not in ("RAW DRONE", "DIRT DRONE", None), "STYLE'S: the style's sound"


def test_98_3_after_stopping_presets_the_type_algorithm_the_sound(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "2500 btn 12", "3000 enc 0 3", f"3300 enc {PRESETS} 7", f"3600 enc {ALGORITHM} 1"]
    log, _ = run_host(script(tmp_path, "nsp4", lines, 4200))
    assert fx_sound(tmp_path, "nsp4fx", lines[:3], 2800, part=4) == "PIANO", "part 4 PIANO (KEYS), composed"
    names = [t for y, x, t in raw(log, 3300, 4200)]
    assert "DRONES 1/12  #193" in names and "RAW DRONE" in names, "stopped: PRESETS 7 on, KEYS to DRONES"
    assert "DRONES 2/12  #194" in names and "SUB DRONE" in names, "ALGORITHM 1 on: the next drone"


def test_98_4_the_key_and_mood_on_oct(tmp_path):
    lines = ["200 btn 9", "500 btn 1", "800 btn 0", "1100 btn 0"]
    log, _ = run_host(script(tmp_path, "nsp5", lines, 1400))
    keys = [t.split(" \xb7 ")[1] for y, x, t in raw(log, 200) if y == UI.NS_LINE and " \xb7 " in t]   # (US-110: on the one line)
    keys = [k for i, k in enumerate(keys) if not i or k != keys[i - 1]]
    assert keys[:4] == ["C MAJOR", "C MINOR", "C MAJOR", "B MINOR"], keys
    for ms, key in ((500, "C MINOR"), (800, "C MAJOR"), (1100, "B MINOR")):
        assert (UI.FOOT, f"KEY: {key}") in at(log, ms, ms + 100)
