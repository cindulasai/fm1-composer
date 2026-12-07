"""US-76: SONG on NEW SONG (host mode). SEQ sets LOOP (as before: the piece plays round) or SONG (song.c's arc over
its sections: a sparse intro, verses without the counter, lifted choruses with a fill into each, a half-time bridge,
an outro that fades to its last chord; it plays through once, rings out and stops; the PLAYER's chip says SONG).
The choice is kept with the style (blob 7). song.c itself: tests/song_test.c (76.1-76.6)."""
import os, re, subprocess, sys
from conftest import APP, UI, LEFT, screen
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import BTN as SB, ENC, seeds, loud

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import decode  # noqa: E402

BTN = {**SB, "ENV": 4, "SEQ": 11}
FOOT = UI.FOOT
KEYS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
ROLES = ["drums", "bass", "chords", "lead"]                       # NEW SONG's first four
ALL = ["lead", "counter", "chords", "pad", "bass", "drums", "percussion", "arp", "drone", "fx", "other"]
# TECHNO at 240 BPM, 12 bars: 12 s; SEQ (SONG) at 250 ms, PLAY at 300 ms: it ends at 12.3 s
SONG = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} 3"), (150, f"enc {ENC['KNOB2']} 120"),
        (200, f"enc {ENC['KNOB3']} 4"), (250, f"btn {BTN['SEQ']}"), (270, f"btn {BTN['SEQ']}"), (300, f"btn {BTN['PLAY']}")]
END = 300 + 12000


def foot(log, a, b=10 ** 9):
    return [t for y, t in at(log, a, b) if y == FOOT]


def chips(log, a, b=10 ** 9):
    return [t for y, t in at(log, a, b) if y in (UI.CHIP, UI.PCHIP)]


def form(log, a, b=10 ** 9):
    """NEW SONG's LOOP / SONG ring on the length line, as drawn"""
    return [t for y, t in at(log, a, b) if t in ("LOOP", "SONG", "EVOLVE") and UI.NS_LEN - 4 <= y <= UI.NS_LEN + 4]


def case_of(log, t0, name, mode="song", bars=12):
    made = [m for m in foot(log, t0 + 300, t0 + 400) if m.startswith("TECHNO ")][0]   # "TECHNO A MIN 240 BPM 12 BARS"
    _, tonic, mood = made.split()[:3]
    return (3, int(mood == "MIN"), KEYS.index(tonic), 240, bars, ROLES, seeds(log)[int(name.split()[1])], mode)


def test_76_7_seq_sets_loop_or_song_evolve_first_kept_through_a_power_cycle(tmp_path):
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (100, f"btn {BTN['SEQ']}"), (200, f"btn {BTN['SEQ']}"), (250, f"btn {BTN['SEQ']}"),
             (300, f"btn {BTN['SEQ']}"), (350, f"btn {BTN['SEQ']}"), (400, f"btn {BTN['PLAY']}")]   # (EVOLVE, LOOP, SONG ..)
    log, t0 = run(tmp_path, "song7a", steps, 1500, flash=flash)
    assert form(log, t0, t0 + 99)[-1] == "EVOLVE"                                  # the first time ever: EVOLVE (decision 117)
    assert form(log, t0 + 100, t0 + 199)[-1] == "LOOP" and foot(log, t0 + 100, t0 + 199) == ["LOOP: PLAYS ROUND TILL STOP"]
    assert form(log, t0 + 200, t0 + 249)[-1] == "SONG" and foot(log, t0 + 200, t0 + 249) == ["SONG: PLAYS ONCE, THEN ENDS"]
    assert form(log, t0 + 250, t0 + 299)[-1] == "EVOLVE"
    assert form(log, t0 + 300, t0 + 349)[-1] == "LOOP"
    assert form(log, t0 + 350, t0 + 399)[-1] == "SONG"
    assert (UI.NS_STYLE, "POP") in at(log, t0, t0 + 399)                            # SEQ changed nothing else
    assert "SONG" in chips(log, t0 + 400)                                          # composed: a SONG
    log, t0 = run(tmp_path, "song7b", [(0, f"btn {BTN['SAVE']}")], 100, flash=flash)   # power off, on
    assert form(log, t0)[-1] == "SONG"                                             # kept with the style
    steps = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} -1"), (200, f"btn {BTN['SEQ']}")]   # (US-81: left of POP)
    log, t0 = run(tmp_path, "song7c", steps, 300)                                  # EMPTY: no form, SEQ nothing
    assert not form(log, t0 + 100) and not foot(log, t0 + 200)


def test_76_8_song_is_gen_host_song_byte_for_byte_loop_is_unchanged(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "song8", SONG + [(1000, f"btn {BTN['PLAY']}"), (1200, f"btn {BTN['SAVE']}")], 1400, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    case = case_of(log, t0, full)
    c, said = make_c(gen_host, tmp_path, case, full)
    assert c == raw, said                                                          # gen_vary, gen_song, feel, song.c
    loop, _ = make_c(gen_host, tmp_path, case[:7] + ("fm1",), full)
    assert loop != raw                                                             # the arc made it another piece
    s, l = decode(raw), decode(loop)
    assert s.sections == l.sections and [c.role for c in s.channels] == [c.role for c in l.channels]
    assert sum(len(c.notes) for c in s.channels) != sum(len(c.notes) for c in l.channels)
    flash2 = tmp_path / "g.bin"                                                     # LOOP: as before (gen_host "fm1")
    steps = [x for x in SONG if x[0] != 270] + [(1000, f"btn {BTN['PLAY']}"), (1200, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "song8b", steps, 1400, flash=flash2)
    assert "LOOP" in chips(log, t0 + 300, t0 + 999)
    (tmp_path / "b").mkdir()
    (full, raw), = pulled(tmp_path / "b", host_bin, flash2).items()
    c, said = make_c(gen_host, tmp_path, case_of(log, t0, full, "fm1"), full)
    assert c == raw, said


def test_76_9_song_plays_through_once_rings_out_and_stops(tmp_path):
    log, t0 = run(tmp_path, "song9", SONG, END + 3000)
    assert "SONG" in chips(log, t0 + 300, t0 + 1000) and "LOOP" not in chips(log, t0 + 300)
    stop = [ms for ms, y, t in screen(log) if y in (UI.CHIP, UI.PCHIP) and t == "STOP" and ms > t0 + 1000]
    from conftest import playing_section
    pos = [(ms, t.upper()) for ms, t in playing_section(log, t0 + 2600, stop[0] - 150)]   # (past its 2-bar intro; US-109: the amber pill)
    assert not [ms for ms, t in pos if t.startswith("INTRO")], pos[-5:]              # never round again
    assert pos[-1][1].startswith("OUTRO"), pos[-5:]                                 # it got to the outro's end
    assert stop and abs(stop[0] - (t0 + END)) < 300, (stop[:1], t0 + END)            # at its end, by itself
    assert loud("song9", t0 + 600, t0 + END - 300) > 1000                            # it played
    assert loud("song9", t0 + END + 10, t0 + END + 60) > 30                          # the last notes ring out (no hush)
    assert loud("song9", t0 + END + 2000, t0 + END + 3000) < 50                      # then silence
    assert "STOPPED" in foot(log, t0 + END - 200)


def take_notes(gen_host, tmp_path, case, name, ch, take, length):  # noqa: F811
    style, mood, key, tempo, bars, roles, seed = case[:7]
    out = tmp_path / "part.f1p"
    r = subprocess.run([gen_host, str(style), str(mood), str(key), str(tempo), str(bars), ",".join(str(ALL.index(x)) for x in roles),
                        str(seed), name, str(out), "song"], capture_output=True, text=True,
                       env=dict(os.environ, GEN_HOST_PART=f"{ch},{take}"))
    assert r.returncode == 0, r.stderr
    p = decode(out.read_bytes())
    return [n for n in p.channels[0].notes if n.tick < length]


def test_76_10_glo_and_env_keep_working_in_a_song(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = SONG + [(1000, f"enc {ENC['KNOB1']} 1"), (1500, f"btn {BTN['GLO']}"), (3000, f"btn {BTN['PLAY']}"),
                    (3200, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "song10", steps, 3400, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    case = case_of(log, t0, full)
    (rch, take, n), = [tuple(map(int, m)) for m in re.findall(r"^ *\d+ ms  REGEN ch (\d+) take (\d+): (-?\d+)$", log, re.M)]
    assert rch == 1 and n > 0
    assert foot(log, t0 + 1500, t0 + 1600) == ["NEW BASS PLAYING"]                  # a SONG never comes round: at once
    assert not re.search(r"REGEN SWITCH", log)
    song, _ = make_c(gen_host, tmp_path, case, full)
    orig, got = decode(song), decode(raw)
    for k, (a, b) in enumerate(zip(got.channels, orig.channels)):
        if k != 1:
            assert a.notes == b.notes, k                                           # the rest note for note
    assert got.channels[1].notes == take_notes(gen_host, tmp_path, case, full, 1, take, orig.len_ticks)   # the take, arced
    assert got.channels[1].notes != orig.channels[1].notes
    steps = SONG + [(1000, f"btn {BTN['ENV']}"), (1100, f"btn {BTN['ENV']}")]      # ENV: unsaved, asked; again: another
    log, t0 = run(tmp_path, "song10b", steps, 1100 + 12000 + 1000)
    assert len(seeds(log)) == 2
    assert "SONG" in chips(log, t0 + 1200, t0 + 2000)
    stop = [ms for ms, y, t in screen(log) if y in (UI.CHIP, UI.PCHIP) and t == "STOP" and ms > t0 + 1200]
    assert stop and abs(stop[0] - (t0 + 1100 + 12000)) < 400, stop[:1]               # and it too plays once
