"""US-95: what you change by hand while EVOLVE plays is yours (host mode). A composed song plays in EVOLVE (SAVE, PLAY);
part 4 is CHORDS on PIANO (KEYS). A sound picked by hand stays when PLAY stops EVOLVE and when it plays again (95.2);
a part added while EVOLVE plays stays when it stops (95.3). EVOLVE never moves a hand-picked part's sound:
tests/evolve_test.c 95.1."""
from conftest import UI, run_host, screen_raw
from test_ui import script

CARD = 211                                                     # (the browser card's sound line, over the knob bar)


def fx_sound(tmp_path, name, lines, at, part=None):
    """the picked part's sound (or part n's, 1..8), read on FX opened at ms at (US-109: the PLAYER's rows name the role;
    the sound is on FX)"""
    go = [] if part is None else [f"{at + 50 * (k + 1)} enc 0 1" for k in range(8)]   # (SELECT wraps: each part in turn)
    log, _ = run_host(script(tmp_path, name, lines + [f"{at} btn 2"] + go, at + 600))
    head, got = {}, []
    for ms, y, x, c, t in screen_raw(log):
        if ms >= at and y in (UI.TITLE, UI.TITLE + 1) and "\u00b7" in t:
            head[ms] = t.split("\u00b7", 1)[1].strip()
        elif ms >= at and y == UI.FX_SOUND and t and (part is None or head.get(ms, "").startswith(f"{part} ")):
            got.append(t)
    return got[-1] if got else None


def test_95_2_a_sound_picked_in_evolve_stays_when_play_stops_it_and_plays_again(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "3000 enc 0 3", "3300 enc 6 7",   # composed, EVOLVE; part 4; KEYS -> DRONES
             "4000 btn 12", "5000 btn 12"]                                # STOP, PLAY again
    assert fx_sound(tmp_path, "evh2a", lines[:3], 3100) == "PIANO", "part 4 on PIANO, composed"
    log, _ = run_host(script(tmp_path, "evh2", lines, 6000))
    assert [t for ms, y, x, c, t in screen_raw(log) if 3300 <= ms < 3700 and y == CARD and t == "RAW DRONE"], "picked by hand"
    assert fx_sound(tmp_path, "evh2b", lines[:5], 4500) == "RAW DRONE", "the pick stays: STOP"
    assert fx_sound(tmp_path, "evh2c", lines, 5600) == "RAW DRONE", "the pick stays: PLAY again"


def test_95_3_a_part_added_in_evolve_stays_when_play_stops_it(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "3000 enc 0 4", "3500 keys 0x80", "3800 keys 0",   # + NEW PART, a key: part 5
             "4500 btn 12"]                                                              # STOP
    assert fx_sound(tmp_path, "evh3a", lines[:5], 4000) == "SOFT PAD", "part 5 added (PAD, SOFT PAD)"
    log, _ = run_host(script(tmp_path, "evh3", lines, 5500))
    assert fx_sound(tmp_path, "evh3b", lines, 5000) == "SOFT PAD", "still there after STOP"
    assert [t for ms, y, x, c, t in screen_raw(log) if 4500 <= ms and t == "5"], "its row number 5"
