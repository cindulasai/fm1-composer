"""US-67: another song in one press (host mode). In the PLAYER, on a piece composed on the device (US-66), ENV
(AGAIN) composes a new song from the same knobs (style, key and mood, parts, roles, tempo, bars) and a new seed, and
opens it playing, as PLAY on NEW SONG does. An unsaved piece is asked about first (ENV again composes, any other
button keeps it); a saved one is replaced at once. Pushed / imported / empty pieces: ENV does what it did."""
import struct, sys
from conftest import named, APP, UI
from test_ui import at, push
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import BTN as SB, ENC, title, loud, seeds
from test_edit_ui import song

sys.path.insert(0, str(APP / "tools"))
from fm1c import link  # noqa: E402

BTN = {**SB, "ENV": 4, "SEQ": 11}
FOOT, HINT = UI.FOOT, UI.FOOT                   # (US-109: `PLAYING \xb7 ENV AGAIN` on the status line)
ASK = "UNSAVED: ENV AGAIN = NEW"
MADE = "TECHNO A MIN 130 BPM 8 BARS"
TECHNO = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 3"), (150, "btn 0"), (158, "btn 0"), (166, "btn 0"), (174, "btn 0"), (182, "btn 0"), (190, "btn 0"),
          (200, f"btn {BTN['PLAY']}")]                                   # NEW SONG: TECHNO, A MIN, 4 parts: composed
ROLES = ("drums", "bass", "chords", "lead")
CASE = (3, 1, 9, 130, 8, list(ROLES))                                    # the knobs, as test_gen's cases


def foot(log, a, b):
    return [t for y, t in at(log, a, b) if y == FOOT]


def parts(log, a, b):
    """the PLAYER's channel strips' role names (sections on: composed pieces have them)"""
    ys = {UI.strip(ch, True) for ch in range(8)}
    return sorted({t for y, t in at(log, a, b) if y in ys and t in ("DRUMS", "BASS", "CHORDS", "LEAD", "PAD", "ARP",
                                                                       "COUNTER", "PERC", "FX", "OTHER")})


def test_67_1_saved_one_press_a_new_song_same_knobs_saved_one_kept_new_one_unsaved(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1500, f"btn {BTN['PLAY']}"), (1600, f"btn {BTN['SAVE']}"),   # stopped, saved
                      (1800, f"btn {BTN['ENV']}"),                                   # one press: a new song
                      (3500, f"btn {BTN['HOME']}"), (3600, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "again1", steps, 3800, flash=flash)
    a, b = title(log, t0 + 200, t0 + 299), title(log, t0 + 1800, t0 + 1899)
    assert not [t for y, t in at(log, t0 + 200, t0 + 1499) if y == HINT and t.endswith("ENV AGAIN")]   # (US-111: no hint on the footer)
    # (US-109: on the status line once the song's own line has been read)
    assert (FOOT, "SAVED") in at(log, t0 + 1600, t0 + 1799)
    assert a and b and a != b, (a, b)                                               # a different piece
    assert foot(log, t0 + 1800, t0 + 1899) == [MADE] and (FOOT, MADE) in at(log, t0 + 200, t0 + 299)   # same knobs
    assert parts(log, t0 + 1800, t0 + 1899) == parts(log, t0 + 200, t0 + 299) == sorted(r.upper() for r in ROLES)
    assert not [t for y, t in at(log, t0 + 1800, t0 + 3499) if y == HINT and t.endswith("ENV AGAIN")]   # (US-111)
    assert loud("again1", t0 + 2100, t0 + 3400) > 1000                              # it plays
    assert (FOOT, "UNSAVED \xb7 HOME AGAIN: DROP IT") in at(log, t0 + 3500, t0 + 3599)   # the new one: not saved
    assert (UI.RIGHT, "1 PIECE") in at(log, t0 + 3600)
    got = pulled(tmp_path, host_bin, flash)
    assert len(got) == 1                                                            # the saved one, still there
    (full, raw), = got.items()
    assert full.startswith(a[0].rstrip("."))
    c, _ = make_c(gen_host, tmp_path, (*CASE, seeds(log)[int(full.split()[1])], "fm1"), full)
    assert c == raw


def test_67_2_unsaved_asks_first_again_composes_another_button_keeps_it(tmp_path, host_bin):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1200, f"btn {BTN['ENV']}"),                                 # unsaved: asks
                      (2400, f"btn {BTN['ENV']}"),                                 # again: composes
                      (3600, f"btn {BTN['ENV']}"), (3800, f"btn {BTN['SEQ']}"),    # asks; another button: kept
                      (4800, f"btn {BTN['ENV']}"), (4900, f"btn {BTN['HOME']}"),   # asks; HOME keeps it too
                      (5000, f"btn {BTN['HOME']}"), (5100, f"btn {BTN['HOME']}")]   # (then HOME asks, discards)
    log, t0 = run(tmp_path, "again2", steps, 5300, flash=flash)
    a = title(log, t0 + 200, t0 + 299)
    assert foot(log, t0 + 1200, t0 + 1299) == [ASK]                                # asked, nothing else
    assert set(title(log, t0 + 1200, t0 + 2399)) == set(a)                         # the piece unchanged
    assert loud("again2", t0 + 1300, t0 + 2300) > 1000                             # and still playing
    b = title(log, t0 + 2400, t0 + 2499)[-1:]                                     # (US-110: the one open then)
    assert b and b != a and foot(log, t0 + 2400, t0 + 2499) == [MADE]             # a new piece
    assert loud("again2", t0 + 2700, t0 + 3500) > 1000
    assert foot(log, t0 + 3600, t0 + 3699) == [ASK]
    assert foot(log, t0 + 3800, t0 + 3899) == ["KEPT THIS SONG"]                   # cancelled
    assert set(title(log, t0 + 2500, t0 + 4799)) == set(b)                         # piece unchanged
    assert (FOOT, "SECTION LOOP ON") not in at(log, t0 + 3800, t0 + 4799)          # SEQ did nothing else
    assert loud("again2", t0 + 3900, t0 + 4700) > 1000                             # playing on
    assert foot(log, t0 + 4800, t0 + 4899) == [ASK] and foot(log, t0 + 4900, t0 + 4999) == ["KEPT THIS SONG"]
    assert foot(log, t0 + 5000, t0 + 5099) == ["UNSAVED \xb7 HOME AGAIN: DROP IT"]   # (HOME's own question after)
    assert pulled(tmp_path, host_bin, flash) == {}                                 # nothing saved unasked


def test_67_2_save_pressed_while_playing_is_kept_then_one_press_composes(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1200, f"btn {BTN['SAVE']}"), (1400, f"btn {BTN['ENV']}"),   # SAVED at once (US-104), then AGAIN
                      (2500, f"btn {BTN['HOME']}"), (2600, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "again2s", steps, 2800, flash=flash)
    assert (FOOT, "SAVED") in at(log, t0 + 1200, t0 + 1399)
    a, b = title(log, t0 + 200, t0 + 299), title(log, t0 + 1400, t0 + 1499)
    assert b and a != b and ASK not in foot(log, t0 + 1400, t0 + 2499)            # kept first: no question
    got = pulled(tmp_path, host_bin, flash)
    assert len(got) == 1 and next(iter(got)).startswith(a[0].rstrip("."))         # the first one, saved


def test_67_3_pushed_piece_env_unchanged_busy_and_twenty_presses(tmp_path, host_bin):  # noqa: F811
    mine = song(name="mine")
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['PLAY']}")] + [(300 + 40 * k, f"btn {BTN['ENV']}") for k in range(20)] + \
            [(1300, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "again3", steps, 1500, pieces=[mine], flash=flash)
    assert named(log, "mine", t0, t0 + 299)
    assert set(title(log, t0 + 300, t0 + 1299)) <= {"mine"}                        # the same piece throughout
    assert not foot(log, t0 + 300, t0 + 1299)                                      # ENV: nothing, as before
    assert not [t for y, t in at(log, t0) if t.endswith("ENV AGAIN")]              # and no AGAIN shown
    assert (UI.RIGHT, "1 PIECE") in at(log, t0 + 1300)                             # (no edit: HOME goes at once)
    assert pulled(tmp_path, host_bin, flash) == {"mine": mine}


def test_67_3_a_piece_arriving_busy_nothing_composed(tmp_path):
    begin = link.frame(3, struct.pack("<I", 4000)).hex()                            # a push begins, never ends
    steps = TECHNO + [(1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['SAVE']}"),
                      (1200, f"sysex {begin}"), (1220, f"btn {BTN['ENV']}"), (1300, f"btn {BTN['ENV']}")]
    log, t0 = run(tmp_path, "again3b", steps, 1500)
    assert foot(log, t0 + 1220, t0 + 1399) == ["BUSY: A PIECE IS ARRIVING"] * 2
    assert set(title(log, t0 + 1200, t0 + 1500)) <= set(title(log, t0 + 200, t0 + 299))   # nothing composed
    assert MADE not in foot(log, t0 + 1200, t0 + 1500)


def test_67_3_twenty_presses_on_a_composed_piece_no_crash_no_slot_leaked(tmp_path, host_bin):  # noqa: F811
    mine = song(name="mine")
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['SAVE']}")] + \
            [(1300 + 60 * k, f"btn {BTN['ENV']}") for k in range(20)] + \
            [(2700, f"btn {BTN['HOME']}"), (2800, f"btn {BTN['HOME']}"), (2900, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "again3c", steps, 3100, pieces=[mine], flash=flash)
    assert foot(log, t0 + 1300, t0 + 2699).count(MADE) == 10                       # compose, ask, compose, ask, ..
    assert foot(log, t0 + 1300, t0 + 2699).count(ASK) == 10
    assert foot(log, t0 + 2700, t0 + 2899) == ["KEPT THIS SONG", "UNSAVED \xb7 HOME AGAIN: DROP IT"]
    assert (UI.RIGHT, "2 PIECES") in at(log, t0 + 2900)
    got = pulled(tmp_path, host_bin, flash)
    assert len(got) == 2 and got["mine"] == mine                                   # the saved one, mine: no more


def test_67_4_the_new_piece_is_gen_song_of_the_knobs_and_the_seed_in_its_name(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['SAVE']}"), (1300, f"btn {BTN['ENV']}"),
                      (1500, f"btn {BTN['PLAY']}"), (1600, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "again4", steps, 1800, flash=flash)
    got = pulled(tmp_path, host_bin, flash)
    assert len(got) == 2
    for full, raw in got.items():
        assert full.startswith("TECHNO ")
        c, _ = make_c(gen_host, tmp_path, (*CASE, seeds(log)[int(full.split()[1])], "fm1"), full)
        assert c == raw, full                                                      # byte for byte
    assert len(set(got.values())) == 2
