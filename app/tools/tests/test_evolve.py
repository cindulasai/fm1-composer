"""US-87: EVOLVE (decision 112). The playing piece grows forever from itself: one change at a phrase boundary (a part's
notes, a part's sound, or a chapter), personalities on KNOB4, STOP gives the song back as it was. evolve.c itself:
tests/evolve_test.c (87.1-87.8, run here); host mode: NEW SONG's SEQ (LOOP, SONG, EVOLVE), SEQ held in the PLAYER."""
import re, subprocess
from conftest import APP, UI, screen, wav_frames
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_song import case_of, foot, chips, BTN, ENC

KNOB4 = 5
# TECHNO at 240 BPM (a bar a second), 4 bars: GROW moves every 8 bars, the first after 4
SONG = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} 3"), (150, f"enc {ENC['KNOB2']} 120"),
        (200, f"enc {ENC['KNOB3']} 4")]
EVOLVE = SONG + [(250, f"btn {BTN['SEQ']}"), (270, f"btn {BTN['SEQ']}"), (300, f"btn {BTN['PLAY']}")]
LOOP = SONG + [(300, f"btn {BTN['PLAY']}")]
MOVE = re.compile(r"^ *(\d+) ms  EVOLVE (\d+) (\d+) (\d+) (.*?) \| (\w+) \| tick (\d+)$", re.M)


def moves(log):
    return [(int(ms), int(n), int(k), int(ch), lab, chap, int(t)) for ms, n, k, ch, lab, chap, t in MOVE.findall(log)]


def hush(name, a_ms, b_ms, win=0.25):
    """the longest run of quiet windows (peak < 40) between a_ms and b_ms, in seconds"""
    w = wav_frames(APP / f"build/host/{name}.wav")
    n, run_, worst = int(win * 44100) * 2, 0, 0
    for o in range(int(a_ms / 1000 * 44100) * 2, int(b_ms / 1000 * 44100) * 2 - n, n):
        run_ = run_ + 1 if max(abs(v) for v in w[o:o + n]) < 40 else 0
        worst = max(worst, run_)
    return worst * win


def test_87_1_to_8_the_engine_gates(tmp_path):
    """evolve_test.c: 20 songs (all 18 styles) x 10,000 moves (87.1-87.4), re-orchestration (87.5), hostile pieces
    (87.6), the profile table (87.7), the personalities (87.8)"""
    exe = APP / "build/unit/evolve_test"
    exe.parent.mkdir(parents=True, exist_ok=True)
    san = subprocess.run(["sh", "tests/sanflags.sh"], cwd=APP, capture_output=True, text=True).stdout.split()
    subprocess.run(["cc", "-O1", "-g", "-Wall", "-Werror", "-Wno-unused-function", *san, "-Ifirmware/src", "-Ifirmware/gen",
                    "-Ifirmware/hal", "-Iengines", "-o", str(exe), "tests/evolve_test.c", "-lm"], cwd=APP, check=True)
    r = subprocess.run([str(exe)], cwd=APP, capture_output=True, text=True, timeout=1200)
    assert r.returncode == 0 and r.stdout.rstrip().endswith("OK: 0 failures"), r.stdout[-3000:]
    assert len(re.findall(r"^song +\d+ ", r.stdout, re.M)) == 20


def test_87_9_new_song_seq_evolve_grows_at_phrase_lines_stop_gives_the_song_back(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "evo9", EVOLVE + [(40300, f"btn {BTN['PLAY']}"), (40500, f"btn {BTN['SAVE']}")], 40800, flash=flash)
    assert "EVOLVE" in [t for y, t in at(log, t0 + 270, t0 + 299) if UI.NS_LEN - 4 <= y <= UI.NS_LEN + 4]
    assert "EVOLVE: IT GROWS FROM ITSELF, ON AN.." in foot(log, t0 + 270, t0 + 299)
    assert "EVOLVE" in chips(log, t0 + 400, t0 + 40000) and "LOOP" not in chips(log, t0 + 400, t0 + 40000)
    assert "EVOLVING GROW" in [t for y, t in at(log, t0 + 400, t0 + 40000) if y == UI.POS]
    mv = moves(log)
    assert len(mv) >= 4, mv                                                        # the first after 4 bars, then every 8
    assert all(1536 - 24 <= t % 1536 for *_, t in mv), mv                          # its last 16th before the phrase line
    assert len({(k, ch) for _, _, k, ch, *_ in mv}) == len(mv)                     # never the same move again
    assert set(foot(log, mv[0][0], mv[0][0] + 50)) & {mv[0][4][:35]}, mv[0]       # said as it happens
    assert hush("evo9", t0 + 400, t0 + 40200) <= 0.5                              # it never goes quiet
    assert "EVOLVE END after" in log
    (full, raw), = pulled(tmp_path, host_bin, flash).items()                       # saved: the song as composed
    c, said = make_c(gen_host, tmp_path, case_of(log, t0, full, "fm1"), full)
    assert c == raw, said


def test_87_10_player_seq_held_evolves_short_seq_still_loops_a_section_knob4_personality(tmp_path):
    steps = LOOP + [(2000, f"btndown {BTN['SEQ']}"), (2700, f"btnup {BTN['SEQ']}"),
                    (3000, f"enc {KNOB4} 2"), (5000, f"btn {BTN['SEQ']}"),
                    (20000, f"btndown {BTN['SEQ']}"), (20700, f"btnup {BTN['SEQ']}")]
    log, t0 = run(tmp_path, "evo10", steps, 22000)
    assert "LOOP" in chips(log, t0 + 400, t0 + 1999)
    st = [int(m) - t0 for m in re.findall(r"^ *(\d+) ms  EVOLVE START", log, re.M)]
    assert len(st) == 1 and 2600 <= st[0] <= 2650, st                               # at 0.6 s held, not when let go
    assert "EVOLVING FROM THE SONG" in foot(log, t0 + 2600, t0 + 2700)
    assert not [t for t in foot(log, t0 + 2000, t0 + 2999) if t.startswith("SECTION LOOP") or t == "NO SECTIONS"]
    assert "EVOLVE" in chips(log, t0 + 2700, t0 + 19000)
    assert "EVOLVE: DREAM" in foot(log, t0 + 3000, t0 + 3100)                     # AUTO, GROW, DREAM
    assert "EVOLVING DREAM" in [t for y, t in at(log, t0 + 3000, t0 + 19000) if y == UI.POS]
    assert [t for t in foot(log, t0 + 5000, t0 + 5100) if t.startswith("SECTION LOOP") or t == "NO SECTIONS"]
    assert moves(log) and "EVOLVE START DREAM" not in log                          # (it started as AUTO's GROW)
    assert "EVOLVE OFF: THE SONG AS IT WAS" in foot(log, t0 + 20550, t0 + 20800)
    assert "EVOLVE END after" in log and "LOOP" in chips(log, t0 + 20800, t0 + 22000)
    kb = [t for y, t in at(log, t0 + 3000, t0 + 19000)]
    assert "DREAM" in kb                                                           # KNOB4's bar: the personality


def test_87_11_hold_seq_toggled_50_times_while_playing_nothing_breaks_the_song_comes_back(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps, t = list(LOOP), 1000
    for _ in range(50):
        steps += [(t, f"btndown {BTN['SEQ']}"), (t + 650, f"btnup {BTN['SEQ']}")]
        t += 800
    steps += [(t + 6000, f"btn {BTN['PLAY']}"), (t + 6200, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "evo11", steps, t + 6500, flash=flash)
    assert log.count("EVOLVE START") == 25 and log.count("EVOLVE END after") == 25
    assert hush("evo11", t0 + 400, t0 + t + 5900) <= 0.5
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    c, said = make_c(gen_host, tmp_path, case_of(log, t0, full, "fm1"), full)
    assert c == raw, said
