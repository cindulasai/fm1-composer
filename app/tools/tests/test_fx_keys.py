"""US-105 (the user, 2026-12-06: "when I press FX button.. I cannot play the notes to see if it sounds good at certain
settings.. the notes should be dynamically audible even when I am in FX screens any page .. while I am adjusting some
params like volume, pan, treble, resonance, attack"). On every FX page the keys play the selected part, KEYS on or
off, playing or stopped; leaving FX ends every note."""
from conftest import APP, wav_frames
from test_new_song import run
from test_again import TECHNO, foot
from test_surprise import loud

BTN = {"FX": 2, "LFO": 5, "HOME": 8, "PLAY": 12}
ENC = {"SELECT": 0, "KNOB1": 2}
STOPPED = TECHNO + [(1000, f"btn {BTN['PLAY']}"), (1400, f"btn {BTN['FX']}"), (1450, f"enc {ENC['SELECT']} 3")]   # composed, stopped, FX (MIX), LEAD
KEY = "keys 0x10"                               # (a white key: C4)


def test_105_1_stopped_on_fx_a_key_is_heard_and_ends_when_let_go(tmp_path):
    log, t0 = run(tmp_path, "fxk1", STOPPED + [(2000, KEY), (2600, "keys 0x0")], 4200)
    assert loud("fxk1", t0 + 1600, t0 + 1990) < 200, "silence before the key"
    assert loud("fxk1", t0 + 2050, t0 + 2550) > 1000, "the key, heard on FX"
    assert loud("fxk1", t0 + 3800, t0 + 4200) < 200, "let go: silence again"


def test_105_2_every_fx_page_plays_and_a_knob_turned_under_a_held_key_changes_it(tmp_path):
    pages = STOPPED[:]
    for p in range(5):                          # MIX EFFECTS FILTER ADSR SONG: a key on each, then FX
        pages += [(2000 + p * 700, KEY), (2300 + p * 700, "keys 0x0"), (2650 + p * 700, f"btn {BTN['FX']}")]
    log, t0 = run(tmp_path, "fxk2", pages, 6000)
    for p in range(5):
        assert loud("fxk2", t0 + 2050 + p * 700, t0 + 2300 + p * 700) > 1000, p
    filt = STOPPED + [(1500, f"btn {BTN['FX']}"), (1600, f"btn {BTN['FX']}")]    # FILTER
    a, _ = run(tmp_path, "fxk2a", filt + [(2000, KEY), (3000, "keys 0x0")], 3500)
    b, _ = run(tmp_path, "fxk2b", filt + [(2000, KEY), (2300, f"enc {ENC['KNOB1']} -40"), (3000, "keys 0x0")], 3500)
    wa, wb = wav_frames(APP / "build/host/fxk2a.wav"), wav_frames(APP / "build/host/fxk2b.wav")
    turn = int((t0 + 2300) / 1000 * 44100) * 2                  # (the knob's moment)
    assert wa[:turn - 2000] == wb[:turn - 2000], "the same up to the turn"
    assert wa[turn:turn + 40000] != wb[turn:turn + 40000], "CUTOFF heard on the held note"


def test_105_3_playing_on_fx_a_key_adds_a_note_over_the_piece(tmp_path):
    steps = TECHNO + [(1200, f"btn {BTN['FX']}"), (2000, KEY), (2600, "keys 0x0")]
    a, t0 = run(tmp_path, "fxk3a", steps, 3000)
    b, _ = run(tmp_path, "fxk3b", steps[:-2], 3000)
    wa, wb = wav_frames(APP / "build/host/fxk3a.wav"), wav_frames(APP / "build/host/fxk3b.wav")
    s, e = int((t0 + 2050) / 1000 * 44100) * 2, int((t0 + 2550) / 1000 * 44100) * 2
    assert wa[s:e] != wb[s:e], "the key is heard over the playing piece"


def test_105_4_leaving_fx_or_changing_part_with_a_key_held_leaves_no_note(tmp_path):
    for leave in ("HOME", "LFO"):
        log, t0 = run(tmp_path, f"fxk4{leave}", STOPPED + [(2000, KEY), (2400, f"btn {BTN[leave]}"), (3800, "keys 0x0")], 4600)
        assert loud(f"fxk4{leave}", t0 + 2050, t0 + 2350) > 1000
        assert loud(f"fxk4{leave}", t0 + 3300, t0 + 3790) < 200, f"{leave}: the note ended when FX was left"
    log, t0 = run(tmp_path, "fxk4sel", STOPPED + [(2000, KEY), (2300, f"enc {ENC['SELECT']} 1"), (2600, "keys 0x0")], 4200)
    assert loud("fxk4sel", t0 + 3800, t0 + 4200) < 200, "released on the next part: the first part's note ended"


def test_105_5_fx_says_the_keys_play(tmp_path):
    log, t0 = run(tmp_path, "fxk5", STOPPED, 2200)
    assert "KEYS PLAY \xb7 FX PAGE \xb7 SELECT PART" in foot(log, t0 + 1400, t0 + 2200), foot(log, t0 + 1400, t0 + 2200)
    src = (APP / "firmware/src/composer.c").read_text()
    assert '{"KEYS", "HEAR THE PART", 0}' in src.split("HP_MIX[] = {", 1)[1].split("};", 1)[0]
