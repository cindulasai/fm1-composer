"""US-70: composing on the FM-1 feels alive (host mode). NEW SONG: SELECT the STYLE, ALGORITHM the key and mood,
KNOB3 the LENGTH (bars and m:ss at the tempo), KNOB4 picks a part and PRESETS its role; PLAY / GLO / ENV each compose
from a seed never used before (a count kept in flash, through a bijection), with the brief's own variety drawn from
it (gen_vary); a composed piece plays in a loop until stopped. 70.4 (C == Rust on varied briefs) is test_gen.py."""
import re
from conftest import chips, ns_at, APP, UI, knobs, screen, wav_frames, LEFT
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import BTN as SB, ENC, seeds, loud
from test_browse import cats, members

BTN = {**SB, "ENV": 4}
FOOT = UI.FOOT
BUF = 256                                                         # frames in one audio buffer (tests/host.c)
KEYS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def foot(log, a, b):
    return [t for y, t in at(log, a, b) if y == FOOT]


def test_70_1_select_style_algorithm_key_length_part_roles_then_play_composes_exactly_that(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 7"),              # FUNK
             (200, "btn 1"), (208, "btn 1"), (216, "btn 1"), (224, "btn 1"), (300, f"enc {ENC['KNOB3']} 8"),      # two keys up; 16 bars
             (400, f"enc {ENC['KNOB2']} -8"), (500, f"enc {ENC['KNOB4']} 1"),         # 100 BPM; part 2
             (600, f"enc {ENC['PRESETS']} 5"), (700, f"btn {BTN['PLAY']}"),           # (US-98) BELLS: ARP; composed
             (2500, f"btn {BTN['PLAY']}"), (2600, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "alive1", steps, 2800, flash=flash)
    assert (UI.NS_STYLE, "FUNK") in ns_at(log, t0 + 100, t0 + 199)
    key = [t for y, t in ns_at(log, t0 + 200, t0 + 299) if y == UI.NS_COUNT][-1]       # e.g. "E MINOR"
    tonic, mood = key.split()
    assert tonic in KEYS and mood in ("MAJOR", "MINOR")
    assert (UI.NS_LEN, "16 BARS \xb7 0:36") in ns_at(log, t0 + 300, t0 + 399)              # 16 bars at FUNK's 108: 0:35.6
    assert (UI.NS_LEN, "16 BARS \xb7 0:38") in ns_at(log, t0 + 400, t0 + 499) and (UI.RIGHT, "100 BPM") in ns_at(log, t0 + 400, t0 + 499)
    assert knobs(log, t0 + 400, t0 + 499)[2] == ("LENGTH", "16")
    assert (UI.ns(1), "> 2 BASS") in at(log, t0 + 500, t0 + 599)                    # KNOB4: the part
    assert (UI.ns(1), "> 2 ARP") in at(log, t0 + 600, t0 + 699)                     # PRESETS: its role
    assert [t for y, t in at(log, t0 + 600, t0 + 699) if y == UI.NS_HINT and t.startswith("PART 2: BELLS \u00b7 ")]
    made = f"FUNK {tonic} {mood[:3]} 100 BPM 16 BARS"
    assert foot(log, t0 + 700, t0 + 799) == [made]                                  # what was composed
    assert "LOOP" in chips(log, t0 + 700, t0 + 2400)   # playing in a loop
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    n = int(full.split()[1])
    case = (7, int(mood == "MINOR"), KEYS.index(tonic), 100, 16, ["drums", "arp", "chords", "lead"], seeds(log)[n], "fm1")
    c, said = make_c(gen_host, tmp_path, case, full)
    snd = 48 + 16 * 1 + 1                                                          # (US-98) part 2's sound byte: the BELLS picked
    assert raw[snd] in members(cats(tmp_path))["BELLS"] and len(c) == len(raw), said
    assert c[:snd] + c[snd + 1:-4] == raw[:snd] + raw[snd + 1:-4], said           # gen_song's, byte for byte, but that (and its seal)


def test_70_2_twenty_presses_twenty_pieces_no_seed_twice_across_a_power_cycle(tmp_path, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    def presses(t):                                                                 # 10 pieces: PLAY, ENV, GLO, ENV
        s = [(t, f"btn {BTN['SAVE']}"), (t + 50, "btn 11"), (t + 100, f"enc {ENC['STYLE']} 3"), (t + 200, f"btn {BTN['PLAY']}")]
        t += 200
        for _ in range(4):
            s += [(t + 300, f"btn {BTN['ENV']}"), (t + 400, f"btn {BTN['ENV']}")]   # unsaved: asked, then a new one
            t += 400
        s += [(t + 300, f"btn {BTN['HOME']}"), (t + 400, f"btn {BTN['HOME']}"), (t + 500, f"btn {BTN['SAVE']}"),
              (t + 600, f"btn {BTN['GLO']}")]
        t += 600
        for _ in range(4):
            s += [(t + 300, f"btn {BTN['ENV']}"), (t + 400, f"btn {BTN['ENV']}")]
            t += 400
        return s, t
    s1, end1 = presses(0)
    log1, t1 = run(tmp_path, "alive2a", s1, end1 + 300, flash=flash)
    s2, end2 = presses(0)                                                           # power off, on: the same flash
    log2, t2 = run(tmp_path, "alive2b", s2, end2 + 300, flash=flash)
    a, b = seeds(log1), seeds(log2)
    assert len(a) == len(b) == 10, (a, b)
    assert min(b) > max(a)                                                          # the count goes on after power-up
    every = list(a.values()) + list(b.values())
    assert len(set(every)) == 20                                                    # no seed twice
    names = [t for log in (log1, log2) for t in re.findall(r"^ *\d+ ms  TITLE (.*)$", log, re.M)]   # (US-110: each opened)
    assert len({n for n in names if n.split()[-1].isdigit()}) == 20, names          # 20 pieces, each its own name
    pieces = {make_c(gen_host, tmp_path, (3, 1, 9, 130, 8, ["drums", "bass", "chords", "lead"], s, "fm1"), "T 1")[0]
              for s in every}
    assert len(pieces) == 20                                                        # 20 seeds: 20 different songs


def test_70_3_a_composed_piece_loops_without_a_gap_and_stop_stops(tmp_path):
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 3"), (150, f"enc {ENC['KNOB2']} 120"),   # TECHNO, 240 BPM
             (200, f"enc {ENC['KNOB3']} -9"), (300, f"btn {BTN['PLAY']}"),         # 6 bars (its sections): 6 s
             (14300, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "alive3", steps, 15300)
    assert (UI.NS_LEN, "6 BARS \xb7 0:06") in ns_at(log, t0 + 200, t0 + 299)
    start = min(int(m[1]) for m in re.finditer(r"^ *(\d+) ms  MODE LOOP$", log, re.M))   # (US-110: host mode logs the mode)
    from conftest import playing_section
    pos = playing_section(log, t0 + 300)                                           # (US-109: the amber pill)
    first = pos[0][1]
    again = [ms for ms, t in pos if t == first and ms > t0 + 5500]
    assert again and again[0] < t0 + 6600, pos[-20:]                                # past 6 bars: the first section again
    w = wav_frames(APP / "build/host/alive3.wav")
    for k in (1, 2):                                                               # each wrap: sound on, no gap
        loop = (t0 + 300 + k * 6000) / 1000
        seg = [abs(v) for v in w[int((loop - 0.3) * 44100) * 2:int((loop + 0.3) * 44100) * 2]]
        quiet = longest = 0
        for i in range(0, len(seg), 2):
            quiet = quiet + 1 if max(seg[i], seg[i + 1]) <= 2 else 0
            longest = max(longest, quiet)
        assert longest <= BUF, (k, longest)
        assert max(seg) > 1000
    assert loud("alive3", t0 + 6400, t0 + 14200) > 1000                            # still playing, twice round
    assert loud("alive3", t0 + 14500, t0 + 15300) < 50                             # STOP: silence
    assert "STOP" in chips(log, t0 + 14300, t0 + 14500) and start < t0 + 1000


def test_70_5_longest_densest_is_cut_and_says_so_plays_loops_knobs_while_composing(tmp_path):
    twist = [f"enc {ENC[k]} {d}" for k, d in (("STYLE", 3), ("ALGORITHM", -5), ("KNOB1", -9), ("KNOB3", -40),
                                              ("KNOB4", 7), ("PRESETS", 4))]   # (not KNOB2: PLAYER's tempo, the timing)
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 7"), (150, f"enc {ENC['KNOB1']} 9"),   # FUNK, 8 parts
             (200, f"enc {ENC['KNOB3']} 99"), (240, f"enc {ENC['KNOB2']} 100"),    # 64 bars, 240 BPM
             (250, f"enc {ENC['KNOB2']} 100"),
             (300, f"btn {BTN['PLAY']}")] + [(301 + i // 3, w) for i, w in enumerate(twist * 3)]
    log, t0 = run(tmp_path, "alive5", steps, 300 + 66000)
    assert (UI.NS_LEN, "64 BARS \xb7 1:04") in ns_at(log, t0 + 250, t0 + 299)
    msg = foot(log, t0 + 300, t0 + 399)
    cut = [m for m in msg if m.startswith("CUT TO ")]
    assert cut and cut[0].endswith(" BARS: 32 KB IS FULL"), msg                    # said, not silently shorter
    bars = int(cut[0].split()[2])
    assert 6 <= bars < 64
    assert loud("alive5", t0 + 600, t0 + 300 + bars * 1000 - 200) > 1000           # it plays
    from conftest import playing_section
    pos = playing_section(log, t0 + 1000)                                         # (US-109: the amber pill)
    assert any(t == pos[0][1] and ms > t0 + 300 + bars * 1000 - 600 for ms, t in pos), pos[-10:]   # and loops
    assert loud("alive5", t0 + 300 + bars * 1000 + 200, t0 + 300 + bars * 1000 + 3000) > 1000
    assert re.search(r"GEN \d+ \d+", log)


def test_70_6_fresh_flash_save_then_play_composes_and_plays_no_knob_touched(tmp_path):
    """the user's first press: NEW SONG never opens on EMPTY (POP the first time, then the style last composed);
    EMPTY is the last of SELECT's list and says what it makes"""
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "alive6", [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"btn {BTN['PLAY']}")], 2100, flash=flash)
    assert (UI.NS_STYLE, "POP") in ns_at(log, t0, t0 + 99)
    assert foot(log, t0 + 100, t0 + 199)[0].startswith("POP ") and loud("alive6", t0 + 200, t0 + 2100) > 1000
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 3"), (200, f"btn {BTN['PLAY']}"),   # TECHNO
             (400, f"btn {BTN['HOME']}"), (500, f"btn {BTN['HOME']}"), (600, f"btn {BTN['SAVE']}"),
             (700, f"enc {ENC['STYLE']} -4")]   # (US-81: TECHNO, back past POP)
    log, t0 = run(tmp_path, "alive6b", steps, 800, flash=flash)                 # (power off, on)
    assert (UI.NS_STYLE, "POP") in ns_at(log, t0, t0 + 99)                            # the last composed: POP
    assert (UI.NS_STYLE, "TECHNO") in ns_at(log, t0 + 600, t0 + 699)                  # TECHNO composed: NEW SONG on it
    assert (UI.NS_STYLE, "EMPTY") in ns_at(log, t0 + 700) and (UI.NS_COUNT, "A BLANK GRID") in ns_at(log, t0 + 700)
    log, t0 = run(tmp_path, "alive6c", [(0, f"btn {BTN['SAVE']}")], 100, flash=flash)   # power off, on: TECHNO
    assert (UI.NS_STYLE, "TECHNO") in ns_at(log, t0, t0 + 99)
