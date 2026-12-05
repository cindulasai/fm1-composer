"""US-95: what you change by hand while EVOLVE plays is yours (host mode). A composed song plays in EVOLVE (SAVE, PLAY);
part 4 is CHORDS on PIANO (KEYS). A sound picked by hand stays when PLAY stops EVOLVE and when it plays again (95.2);
a part added while EVOLVE plays stays when it stops (95.3). EVOLVE never moves a hand-picked part's sound:
tests/evolve_test.c 95.1."""
from conftest import run_host, screen_raw
from test_ui import script

SOUND_X = 96                                                   # (the strips' sound column)


def sounds(log, a, b):
    return [t for ms, y, x, c, t in screen_raw(log) if a <= ms < b and x == SOUND_X]


def test_95_2_a_sound_picked_in_evolve_stays_when_play_stops_it_and_plays_again(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "3000 enc 0 3", "3300 enc 6 7",   # composed, EVOLVE; part 4; KEYS -> DRONES
             "4000 btn 12", "5000 btn 12"]                                # STOP, PLAY again
    log, _ = run_host(script(tmp_path, "evh2", lines, 6000))
    assert "PIANO" in sounds(log, 600, 3000), "part 4 on PIANO, composed"
    assert "RAW DRONE" in sounds(log, 3300, 3700), "picked by hand: RAW DRONE"
    after = sounds(log, 4000, 6000)
    assert "RAW DRONE" in after and "PIANO" not in after, ("the pick stays: STOP, PLAY again", after)


def test_95_3_a_part_added_in_evolve_stays_when_play_stops_it(tmp_path):
    lines = ["200 btn 9", "600 btn 12", "3000 enc 0 4", "3500 keys 0x80", "3800 keys 0",   # + NEW PART, a key: part 5
             "4500 btn 12"]                                                              # STOP
    log, _ = run_host(script(tmp_path, "evh3", lines, 5500))
    assert "SOFT PAD" in sounds(log, 3500, 4000), "part 5 added (PAD, SOFT PAD)"
    assert "SOFT PAD" in sounds(log, 4500, 5500), "still there after STOP"
    assert [t for ms, y, x, c, t in screen_raw(log) if 4500 <= ms and t == "5"], "its row number 5"
