"""US-85: every control findable on the FM-1. HOME held 0.6 s on any screen shows what each control does there, now (the
music plays on; letting go brings the screen back; a tap is HOME as before); PRESETS shows the sound's own number; the
keys say how to play along (host mode)."""
import re
from conftest import APP, UI, run_host, screen_raw
from test_ui import script, at, rms
from conftest import wav_frames

SRC = (APP / "firmware/src/composer.c").read_text()
BTN = {"SEL": 3, "HOME": 8, "SAVE": 9, "ARP": 10, "PLAY": 12}
ENC = {"SELECT": 0, "KNOB1": 2, "PRESETS": 6}
ROW_Y = [34 + i * 21 for i in range(9)]          # ui.c ui_help: UI_HEAD_H (30) + 4 + i * HELP_RH


def table(name):
    body = re.search(rf"static const hp_row_t {name}\[\] = \{{(.*?)\}};", SRC, re.S)[1]
    return re.findall(r'\{"([^"]+)", "([^"]+)", (\w+)\}', body)


def handler(name):
    s = SRC.index(f"static void {name}(")
    return SRC[s:SRC.index("\n}\n", s)]


def ctl_of(sym):
    """BTN_OCT_UP -> OCT, ENC_KNOB3 -> KNOB3, BTN_SEL -> SEL ..."""
    n = sym.split("_", 1)[1]
    return "OCT" if n.startswith("OCT") else n


def test_85_1_every_control_a_screen_reads_is_on_its_help_page():
    screens = {"HP_LIBRARY": ["library_input", "library_buttons"], "HP_NEWSONG": ["newsong_input"],
               "HP_PLAYER": ["player_input"], "HP_EDIT": ["edit_input", "tools_input"], "HP_MIX": ["fx_input"],
               "HP_STEPS": ["steps_input"]}
    ignored = {"HP_LIBRARY": {"KNOB1", "KNOB2", "KNOB3", "KNOB4", "PRESETS"}}   # (read only to
    # cancel a delete or be thrown away: they do nothing there, so the page does not list them)
    for t, fns in screens.items():
        labels = " ".join(c for c, _, _ in table(t) + (table("HP_KEYS") if t == "HP_PLAYER" else []))
        used = {ctl_of(s) for f in fns for s in re.findall(r"\b(?:BTN|ENC)_[A-Z0-9_]+", handler(f))}
        for c in sorted(used - ignored.get(t, set())):
            ok = c in labels or (c.startswith("KNOB") and "KNOB1-4" in labels)
            assert ok, f"{t}: {c} is read by {fns} but not on the help page"
        if t != "HP_LIBRARY":
            assert "HOME" in labels, f"{t}: HOME (back) not listed"


def test_85_1b_every_row_fits_its_box_whole():
    for t in ["HP_LIBRARY", "HP_NEWSONG", "HP_PLAYER", "HP_KEYS", "HP_EDIT", "HP_MIX", "HP_STEPS"]:
        for c, w, _ in table(t):
            assert len(c) <= 12 and len(w) <= 18, (t, c, w)


def rows(log, a, b):
    return [(t, c) for ms, y, x, c, t in screen_raw(log) if a <= ms <= b and y in [r + 2 for r in ROW_Y]]


def test_85_2_hold_home_shows_the_help_the_music_plays_on_the_screen_comes_back(tmp_path):
    lines = ["200 btn 9", "600 btn 12",                                  # NEW SONG, PLAY: composing (EVOLVE)
             "3000 btndown 8", "3500 shot", "4000 btnup 8",              # held 1 s while it plays
             "5000 btndown 8", "5200 btnup 8", "5500 btn 8",             # held 0.2 s: a tap, HOME as before (unsaved:
                                                                         # asked, then again: LIBRARY)
             "6000 btndown 8", "7000 btnup 8"]                           # LIBRARY's help
    log, wav = run_host(script(tmp_path, "help2", lines, 7500))
    help_at = [(ms, t) for ms, y, x, c, t in screen_raw(log) if y == UI.CHIP and t == "HELP"]
    assert help_at and 3590 <= help_at[0][0] <= 3700, "the help 0.6 s into the hold, not before"
    got = at(log, 3590, 3990)
    assert (4, "PLAYER") in got and (UI.FOOT, "SELECT MORE · LET GO OF HOME") in got, got
    assert ("PLAY / STOP", UI.TXT) in rows(log, 3590, 3990) and ("SAVE, HOLD: A COPY", UI.TXT) in rows(log, 3590, 3990)
    assert ("COMPOSE AGAIN", UI.TXT) in rows(log, 3590, 3990), "a song composed here: ENV's row"
    assert not [t for _, t in got if t.endswith("..")], "nothing cut short"
    f = wav_frames(wav)
    assert rms(f, 3.6, 3.95) > 300, "the music plays on under the help"
    assert not [t for y, t in at(log, 4000, 4900) if t == "LIBRARY"], "let go of a hold: still the PLAYER"
    assert [t for y, t in at(log, 4000, 4100) if y < 188 and t in ("DRUMS", "BASS", "CHORDS", "LEAD")], "the PLAYER drawn again"
    assert (UI.FOOT, "UNSAVED \xb7 HOME AGAIN: DROP IT") in at(log, 5200, 5400), "a short press is HOME, on its release"
    assert (4, "LIBRARY") in at(log, 6590, 6990) and ("PICK A SONG", UI.TXT) in rows(log, 6590, 6990), "LIBRARY's help"


def test_85_3_select_turns_the_help_pages_other_knobs_do_nothing(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "1500 btn 12",                   # composed, stopped
             "2000 btndown 8", "2800 enc 0 1", "3200 enc 0 1", "3600 enc 2 3", "3700 enc 6 2", "4000 btnup 8"]
    log, _ = run_host(script(tmp_path, "help3", lines, 4500))
    assert (UI.RIGHT, "1/3") in [(y, t) for y, t in at(log, 2600, 2790)]
    assert (UI.RIGHT, "2/3") in [(y, t) for y, t in at(log, 2800, 3190)] and (UI.RIGHT, "3/3") in [(y, t) for y, t in at(log, 3200, 3590)]
    assert ("LIBRARY", UI.TXT) in rows(log, 3200, 3590), "page 3 ends with HOME: LIBRARY"
    assert not [t for y, t in at(log, 3600, 3990) if "#" in t or "PART" in t], "KNOB1 / PRESETS under the help: nothing"


def test_85_4_presets_shows_the_sounds_own_number_on_every_screen_it_turns(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "1500 btn 12", "2000 enc 2 2",  # stopped; part 3 (LEAD)
             "2500 enc 6 1", "5500 btn 6", "6000 enc 6 1"]                # PRESETS; EDIT, PRESETS
    log, _ = run_host(script(tmp_path, "help4", lines, 6500))
    card = [t for ms, y, x, c, t in screen_raw(log) if 2500 <= ms <= 2600 and y == 191]
    assert card and re.fullmatch(r"[A-Z]+ \d+/\d+  #\d+", card[0]), card
    assert [t for y, t in at(log, 4600, 5400) if y == UI.FOOT and re.search(r"#\d+  ", t)], "the footer keeps it after"
    assert [t for y, t in at(log, 6000, 6400) if y == UI.FOOT and re.search(r"\d+/\d+  #\d+  ", t)], "EDIT: the footer"


def test_85_5_keys_on_a_song_composed_here_play_its_lead_a_white_key_says_it_mutes(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "1500 btn 12",
             "2000 btn 10", "2500 keys 0x80", "2700 keys 0", "3000 btn 10", "3500 keys 0x1", "3600 keys 0",
             "4000 keys 0x1", "4100 keys 0",
             "4300 enc 2 1", "4500 btn 10", "4700 keys 0x80", "4800 keys 0"]   # part 4 picked, KEYS: it stays
    log, _ = run_host(script(tmp_path, "help5", lines, 5000))
    assert re.search(r"^ *25\d\d ms  KEY ON 2 60$", log, re.M), "the keys play part 3, the LEAD, not the drums"
    assert (UI.FOOT, "DRUMS MUTED · ARP PLAYS KEYS") in at(log, 3500, 3900)
    assert (UI.FOOT, "DRUMS ON") in at(log, 4000, 4290)
    assert re.search(r"^ *47\d\d ms  KEY ON 3 60$", log, re.M), "a pitched part picked by hand: KEYS keep it"


def test_85_6_select_past_the_last_part_a_new_part_a_key_adds_it_and_plays_in_it(tmp_path):
    lines = ["200 btn 9", "600 btn 12",                                  # composed, playing (EVOLVE), 4 parts
             "3000 enc 0 4", "3500 keys 0x80", "3800 keys 0",            # SELECT 4 on: `+ NEW PART`; a key
             "4500 enc 0 -1", "4700 enc 0 1", "5000 btn 10"]             # back off it, on again; ARP: KEYS off
    log, _ = run_host(script(tmp_path, "help6", lines, 5500))
    raw = lambda a, b: [(y, t) for ms, y, x, c, t in screen_raw(log) if a <= ms <= b]
    y4 = [y for y, t in raw(0, 2999) if t == "+ NEW PART"]                 # (US-109: under the 4 parts, rows by count)
    assert y4, "always in sight under the parts"
    assert (UI.FOOT, "PLAY A KEY: A NEW PART") in at(log, 3000, 3400)
    assert ("+ NEW PART", UI.ACC) in [(t, c) for ms, y, x, c, t in screen_raw(log) if 3000 <= ms <= 3400], "picked: amber"
    assert re.search(r"^ *35\d\d ms  KEY ON 4 60$", log, re.M), "the key adds part 5 and plays in it"
    assert (UI.FOOT, "PART 5 PAD: KEYS PLAY IT") in at(log, 3500, 3700)
    assert [y for y, t in raw(3500, 3700) if t == "+ NEW PART"], "still offered: a 6th can follow (v2.0.0: its row stays put, the parts share the room above)"
