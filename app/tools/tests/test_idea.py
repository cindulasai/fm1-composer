"""US-82: compose around my idea (host mode). NEW SONG, a style picked: REC, a bar of clicks (`PLAY YOUR IDEA  4 3 2 1`,
the beats large), then up to 2 bars played on the note keys or MIDI IN (`BAR 1`, `BAR 2` large, the notes as dots, heard
on the style's lead sound); REC again ends it sooner; no note: nothing changes. The key it was played in sets
ALGORITHM's, `YOUR IDEA` / `6 NOTES · C MAJOR` large, then its line in amber; PLAY / GLO / ENV compose on it (the lead
states it, gen.c), GLO's new take and MORPH keep it; REC held 1 s or EMPTY clears it. The composer side: tests/idea_test.c."""
import os, re, subprocess
from conftest import ns_at, APP, UI, screen_raw
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import seeds, loud
from test_regen import regens
from test_morph import morphs
from fm1c.piece import decode

BTN = {"HOME": 8, "SAVE": 9, "PLAY": 12, "REC": 13, "GLO": 7, "ENV": 4, "SEL": 3}
ENC = {"STYLE": 0, "ALGORITHM": 1, "KNOB1": 2, "KNOB2": 3}
ROLE_N = ["lead", "counter", "chords", "pad", "bass", "drums", "percussion", "arp", "drone", "fx", "other"]
KEYS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
ROLES = ["drums", "bass", "chords", "lead"]
BIG = 102                                                           # the beats, BAR n, YOUR IDEA: large, the parts' place
BIG2 = 132                                                          # "6 NOTES · C MAJOR"
POP120 = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['KNOB2']} 4"), (300, f"btn {BTN['REC']}")]   # POP at 120: a bar 2 s
GO = 2300                                                           # the count-in's end: REC + a bar
TUNE = [60, 64, 67, 64, 62, 60]                                     # C E G E D C, on eighths from the bar line


def key(m):
    return 1 << (m - 53)                                            # the note keys: F3 (bit 0) .. G5


def play(notes, t=GO + 30, step=250, hold=150):
    out = []
    for i, m in enumerate(notes):
        out += [(t + i * step, f"keys {key(m)}"), (t + i * step + hold, "keys 0")]
    return out


def foot(log, a, b=10 ** 9):
    return [t for y, t in at(log, a, b) if y == UI.FOOT]


def ideas(log):
    """the host log's IDEA lines: [(ms, key, mood, "P@S+L,...")]"""
    return [(int(m[1]), int(m[3]), int(m[4]), ",".join(m[5].split()))
            for m in re.finditer(r"^ *(\d+) ms  IDEA (\d+) key (\d+) mood (\d+):(.*)$", log, re.M)]


def gh(gen_host, tmp_path, style, mood, k, tempo, bars, seed, name, idea=None, mode="fm1", env=None, roles=ROLES):  # noqa: F811
    """the piece gen_host makes, as the FM-1 keeps it; idea: (key, mood, "P@S+L,...") as composed on"""
    out = tmp_path / "g.f1p"
    e = dict(os.environ, **(env or {}))
    if idea:
        e["GEN_HOST_IDEA"] = f"{idea[0]},{idea[1]}:{idea[2]}"
    r = subprocess.run([gen_host, str(style), str(mood), str(k), str(tempo), str(bars), ",".join(str(ROLE_N.index(x)) for x in roles),
                        str(seed), name, str(out), mode], capture_output=True, text=True, env=e)
    assert r.returncode == 0, r.stderr
    return out.read_bytes()


def lead_first_bar(p):
    """the lead's pitch classes in the bar of its first note, in order"""
    ch = [c for c in p.channels if c.role == "lead"][0]
    bar = ch.notes[0].tick // 384
    return [n.pitch % 12 for n in ch.notes if n.tick // 384 == bar]


def in_order(got, want):
    it = iter(got)
    return all(w in it for w in want)


def test_82_6_rec_count_in_six_notes_your_idea_large_key_set_play_composes_on_it(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = POP120 + [(150, "btn 1"), (158, "btn 1"), (166, "btn 1"), (174, "btn 1"), (182, "btn 1"), (4000, "shot")] + play(TUNE) + [(9500, f"btn {BTN['PLAY']}"), (11500, f"btn {BTN['PLAY']}"),
                                                                          (11700, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "idea6", steps, 11900, flash=flash)
    assert (UI.NS_COUNT, "D MINOR") in ns_at(log, t0 + 150, t0 + 299)                   # (ALGORITHM moved off C MAJOR)
    assert "PLAY · REC IDEA · GLO SURPRISE" in foot(log, t0, t0 + 299)    # what REC, PLAY, GLO do here
    cnt = foot(log, t0 + 300, t0 + GO - 10)
    assert cnt == ["PLAY YOUR IDEA  4", "PLAY YOUR IDEA  4 3", "PLAY YOUR IDEA  4 3 2", "PLAY YOUR IDEA  4 3 2 1"], cnt
    beats = [t for y, t in at(log, t0 + 300, t0 + GO - 10) if y == BIG]
    assert beats[:4] == ["4", "3", "2", "1"], beats                                # the beats, large
    assert loud("idea6", t0 + 300, t0 + 400) > 1500                                  # the count-in's click
    bars = [t for y, t in at(log, t0 + GO - 10, t0 + 6300) if y == BIG]
    assert bars[0] == "BAR 1" and "BAR 2" in bars, bars
    assert "PLAY UP TO 2 BARS · REC ENDS IT" in foot(log, t0 + GO - 10, t0 + GO + 100)
    assert loud("idea6", t0 + GO + 40, t0 + GO + 200) > 1000                         # the notes, heard as played
    from PIL import Image
    px = Image.open(APP / f"build/host/idea6-{t0 + 4000}.ppm").convert("RGB").getpixel((9, 13))
    assert px[0] > 240 and px[1] < 90 and px[2] < 90, px                                               # the chip red while it is played
    (ms, k, mood, notes), = ideas(log)
    assert abs(ms - (t0 + 6300)) < 60 and (k, mood) == (0, 0), (ms, k, mood)        # 2 bars, then C MAJOR, as played
    assert [int(n.split("@")[0]) for n in notes.split(",")] == TUNE
    assert [int(n.split("@")[1].split("+")[0]) for n in notes.split(",")] == [0, 2, 4, 6, 8, 10], notes   # on the grid
    shown = ns_at(log, ms, ms + 100)
    assert (BIG, "YOUR IDEA") in shown and (BIG2, "6 NOTES · C MAJOR") in shown and (UI.NS_COUNT, "C MAJOR") in shown
    assert "PLAY USES IT · HOLD REC CLEARS" in foot(log, ms, ms + 100)
    later = [(y, x, c, t) for m, y, x, c, t in screen_raw(log) if ms + 2400 < m < t0 + 9400]
    assert (UI.NS_HINT - 1, 10, UI.ACC, "YOUR IDEA") in later and (UI.NS_HINT - 1, 104, UI.TXT, "HOLD REC CLEARS") in later
    assert "GLO SURPRISE · WITH YOUR IDEA" in foot(log, ms + 2400, t0 + 9400)   # the large card gone, the line amber
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    seed = seeds(log)[int(full.split()[1])]
    want = gh(gen_host, tmp_path, 0, 0, 0, 120, 8, seed, full, (0, 0, notes))
    assert raw == want                                                             # gen_host on the idea, byte for byte
    got, plain = decode(raw), decode(gh(gen_host, tmp_path, 0, 0, 0, 120, 8, seed, full))
    assert in_order(lead_first_bar(got), [m % 12 for m in TUNE]), lead_first_bar(got)   # the lead states it
    for a, b in zip(got.channels, plain.channels):
        if a.role != "lead":
            assert a.notes == b.notes, a.role                                       # the rest as without it


def test_82_7_no_notes_nothing_changes_rec_in_the_count_in_ends_it(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = POP120 + [(150, "btn 1"), (158, "btn 1"), (166, "btn 1"), (1000, f"btn {BTN['REC']}"), (1500, f"btn {BTN['REC']}"),
                      (8000, f"btn {BTN['PLAY']}"), (9500, f"btn {BTN['PLAY']}"), (9700, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "idea7", steps, 9900, flash=flash)
    assert foot(log, t0 + 1000, t0 + 1100) == ["NO NOTES: REC TO TRY AGAIN"]          # REC in the count-in: over, nothing
    assert "NO NOTES: REC TO TRY AGAIN" in foot(log, t0 + 7400, t0 + 7999)           # 2 bars of nothing: nothing
    assert not ideas(log) and (UI.NS_COUNT, "C# MINOR") in ns_at(log, t0 + 7400, t0 + 7999)   # the key as set
    assert not [t for y, t in at(log, t0 + 7400, t0 + 7999) if "YOUR IDEA" in t and y != UI.FOOT]
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    assert raw == gh(gen_host, tmp_path, 0, 1, 1, 120, 8, seeds(log)[int(full.split()[1])], full)   # as before v35


def test_82_8_hostile_two_hundred_notes_mashed_capped_at_32_plays(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    mash = []
    for i in range(200):                                            # keys and MIDI IN, every 20 ms, held across
        t = GO - 300 + i * 20
        mash.append((t, f"keys {key(53 + i * 7 % 27) | key(53 + i * 11 % 27)}"))
        mash.append((t + 5, f"midi 0x90 {30 + i % 90} {1 + i % 127}"))
        if i % 3 == 0:
            mash.append((t + 9, f"midi 0x80 {30 + (i - 3) % 90} 0"))
    steps = POP120 + mash + [(GO + 4400, "keys 0"), (9500, f"btn {BTN['PLAY']}"), (11500, f"btn {BTN['PLAY']}"),
                             (11700, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "idea8", steps, 11900, flash=flash)
    (ms, k, mood, notes), = ideas(log)
    v = notes.split(",")
    assert 16 <= len(v) <= 32, len(v)                                              # one a 16th at most: never more than 32
    steps_ = [int(n.split("@")[1].split("+")[0]) for n in v]
    assert steps_ == sorted(set(steps_)) and all(0 <= s < 32 for s in steps_)
    assert all(1 <= int(n.split("+")[1]) <= 32 - s for n, s in zip(v, steps_))
    assert f"{len(v)} NOTES · {KEYS[k]} {'MINOR' if mood else 'MAJOR'}" in [t for y, t in at(log, ms, ms + 100) if y == BIG2]
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    assert raw == gh(gen_host, tmp_path, 0, mood, k, 120, 8, seeds(log)[int(full.split()[1])], full, (k, mood, notes))
    assert loud("idea8", t0 + 9600, t0 + 11400) > 1000                              # it plays


def test_82_9_midi_in_chords_the_top_notes_are_the_tune(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    chords = [(57, 60, 64), (57, 60, 65), (55, 59, 62, 67), (57, 60, 64)]       # Am, F/A, G, Am: A MINOR
    steps = list(POP120)
    for i, c in enumerate(chords):
        t = GO + 20 + i * 500
        steps += [(t + j, f"midi 0x90 {m} 90") for j, m in enumerate(c)] + [(t + 400 + j, f"midi 0x80 {m} 0") for j, m in enumerate(c)]
    steps += [(9500, f"btn {BTN['PLAY']}"), (11500, f"btn {BTN['PLAY']}"), (11700, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "idea9", steps, 11900, flash=flash)
    (ms, k, mood, notes), = ideas(log)
    assert (k, mood) == (9, 1), (k, mood)                                          # A MINOR, from every note
    assert notes == "64@0+3,65@4+3,67@8+3,64@12+3", notes                       # a chord: its top note, the tune
    assert (UI.NS_COUNT, "A MINOR") in ns_at(log, ms, ms + 100)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    assert raw == gh(gen_host, tmp_path, 0, 1, 9, 120, 8, seeds(log)[int(full.split()[1])], full, (9, 1, notes))


def test_82_10_rec_held_a_second_or_empty_clears_it(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = POP120 + play(TUNE) + [(7000, f"btndown {BTN['REC']}"), (8200, f"btnup {BTN['REC']}"),
                                   (9000, f"btn {BTN['PLAY']}"), (10500, f"btn {BTN['PLAY']}"), (10700, f"btn {BTN['SAVE']}"),
                                   (10900, f"btn {BTN['HOME']}"), (11000, f"btn {BTN['SAVE']}"), (11100, f"btn {BTN['REC']}")] + \
        play(TUNE, t=11100 + 2030) + [(18000, f"enc {ENC['STYLE']} -1"), (18200, f"btn {BTN['REC']}")]
    log, t0 = run(tmp_path, "idea10", steps, 18400, flash=flash)
    assert len(ideas(log)) == 2
    assert "IDEA CLEARED" in foot(log, t0 + 7900, t0 + 8100)                         # held 1 s: cleared, nothing kept
    assert (UI.NS_HINT, "PART 1: STYLE'S \u00b7 PRESETS: TYPE") in at(log, t0 + 8000, t0 + 8999)
    assert "PLAY · REC IDEA · GLO SURPRISE" not in foot(log, t0 + 7900, t0 + 8100)
    assert loud("idea10", t0 + 8100, t0 + 8900) < 50                                 # (the count-in it began: stopped)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    assert raw == gh(gen_host, tmp_path, 0, 0, 0, 120, 8, seeds(log)[int(full.split()[1])], full)   # composed as without it
    assert foot(log, t0 + 18000, t0 + 18100)[:1] == ["IDEA CLEARED"]                  # EMPTY: cleared
    assert "PICK A STYLE, THEN REC" in foot(log, t0 + 18200, t0 + 18300)             # REC on EMPTY: says what it needs


def test_82_11_glo_surprise_and_env_again_keep_the_idea(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = POP120 + play(TUNE) + [(9500, f"btn {BTN['GLO']}"), (11500, f"btn {BTN['ENV']}"), (11700, f"btn {BTN['ENV']}"),
                                   (13500, f"btn {BTN['PLAY']}"), (13700, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "idea11", steps, 13900, flash=flash)
    (ms, k, mood, notes), = ideas(log)
    assert "GLO SURPRISE · WITH YOUR IDEA" in foot(log, ms + 2400, t0 + 9499)
    made = [t for t in foot(log, t0 + 9500, t0 + 9600) if t.endswith("BARS")][0]    # e.g. "CINEMA D MIN 84 BPM 8 BARS"
    w = made.split()
    names = ["POP", "ROCK", "HOUSE", "TECHNO", "TRAP", "BOOMBAP", "LOFI", "FUNK", "JAZZ", "REGGAE", "BOSSA", "CINEMA",
             "AMBIENT", "DNB", "RNB", "AFRO", "SYNTHWV", "CHIP"]
    style = names.index(w[0])
    tempo, bars = int(w[-4]), int(w[-2])
    got = pulled(tmp_path, host_bin, flash)
    assert len(got) == 1 and seeds(log)                                            # ENV: AGAIN, the second, kept
    (full, raw), = got.items()
    n = int(full.split()[1])
    assert full.startswith(w[0]) and n == max(seeds(log))
    want = gh(gen_host, tmp_path, style, int(w[2] == "MIN"), KEYS.index(w[1]), tempo, bars, seeds(log)[n], full, (k, mood, notes))
    assert raw == want                                                             # AGAIN of the surprise: on the idea


def test_82_12_a_new_take_of_the_lead_and_a_morph_keep_the_idea(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = POP120 + play(TUNE) + [(9500, f"btn {BTN['PLAY']}"), (10000, f"enc {ENC['KNOB1']} 2"), (10200, f"btn {BTN['GLO']}"),
                                   (12000, f"btn {BTN['PLAY']}"), (12200, f"btn {BTN['SAVE']}"),
                                   (12600, f"btndown {BTN['SEL']}"), (12620, f"enc {ENC['KNOB1']} 2"), (12640, f"btnup {BTN['SEL']}"),
                                   (13500, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "idea12", steps, 13700, flash=flash)
    (ms, k, mood, notes), = ideas(log)
    (rms_, ch, take, r), = regens(log)
    (mms, d, c, g, m), = morphs(log)
    assert r > 0 and m > 0 and d == 4
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    seed = seeds(log)[int(full.split()[1])]
    idea = (k, mood, notes)
    song = decode(gh(gen_host, tmp_path, 0, 0, 0, 120, 8, seed, full, idea))
    assert song.channels[ch].role == "lead"
    take_ = decode(gh(gen_host, tmp_path, 0, 0, 0, 120, 8, seed, full, idea, env={"GEN_HOST_PART": f"{ch},{take}"})).channels[0]
    assert in_order([n.pitch % 12 for n in take_.notes if n.tick // 384 == take_.notes[0].tick // 384], [m_ % 12 for m_ in TUNE])
    assert take_.notes != song.channels[ch].notes                                   # the idea again, its answers new
    want = gh(gen_host, tmp_path, 0, 0, 0, 120, 8, seed, full, idea, env={"GEN_HOST_MORPH": "4,0,0"})
    assert raw == want                                                             # the morph: on the idea too
