"""US-77: MORPH a composed song while it plays (host mode). PLAYER, a piece composed here, SEL held: KNOB1 DENSITY
(1/5..5/5, 3/5 as composed), KNOB2 CHORDS (1/N as composed, then the mood's other progressions, flowing on across
sections), PRESETS GROOVE (1/8 as composed, then a new bass line and lead). Said large at once; the turns settle
(250 ms: the last setting wins), the whole song is composed again (gen_morph) and takes over where the piece loops
(bar 1, no stop, no gap), as GLO's new take does; stopped, a section looping or a SONG: at once. The settings as
composed give back the song's very bytes. gen_morph itself: tests/morph_test.c (77.1-77.4)."""
import os, re, subprocess
from conftest import chips, UI, LEFT
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import seeds, loud
from test_edit_ui import song
from test_regen import BTN as RB, ENC as RE_, TECHNO, LOOP, foot, switches, no_gap, composed
from test_song import SONG, case_of
from fm1c.piece import decode

BTN = {**RB, "SEQ": 11}
ENC = {**RE_, "PRESETS": 6}
ROLE_N = ["lead", "counter", "chords", "pad", "bass", "drums", "percussion", "arp", "drone", "fx", "other"]


def turn(ms, enc, d):
    """SEL held, a knob turned"""
    return [(ms, f"btndown {BTN['SEL']}"), (ms + 20, f"enc {ENC[enc]} {d}"), (ms + 40, f"btnup {BTN['SEL']}")]


def morphs(log):
    """the host log's MORPH lines: [(ms, density, chords, groove, gen_morph's result)]"""
    return [tuple(map(int, m)) for m in re.findall(r"^ *(\d+) ms  MORPH (\d+) (\d+) (\d+): (-?\d+)$", log, re.M)]


def big(log, a, b=10 ** 9):
    return Said(t for y, t in at(log, a, b) if y == UI.FOOT)   # (US-110: said on the footer, the top line gone)


class Said(list):
    """footer lines: `"DENSITY 5/5" in said` when a line says it, alone or leading (`DENSITY 5/5 PLAYING`)"""
    def __contains__(self, s):
        return any(t == s or t.startswith(s + " ") for t in self)


def morphed(gen_host, tmp_path, case, name, d, c=0, g=0):  # noqa: F811
    """the piece the FM-1's MORPH makes of the song case at DENSITY d (0..4), CHORDS c, GROOVE g (gen_host)"""
    style, mood, key, tempo, bars, roles, seed, mode = case
    out = tmp_path / "m.f1p"
    r = subprocess.run([gen_host, str(style), str(mood), str(key), str(tempo), str(bars),
                        ",".join(str(ROLE_N.index(x)) for x in roles), str(seed), name, str(out), mode],
                       capture_output=True, text=True, env=dict(os.environ, GEN_HOST_MORPH=f"{d},{c},{g}"))
    assert r.returncode == 0, r.stderr
    return out.read_bytes()


def test_77_5_density_up_while_playing_heard_from_the_loop_start_no_gap(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + turn(1000, "KNOB1", 2) + [(8800, f"btn {BTN['PLAY']}"), (9000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "morph5", steps, 9200, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    orig, case = composed(gen_host, tmp_path, log, t0, full)
    assert set(foot(log, t0 + 1020, t0 + 1100)) == {"DENSITY 5/5"} and "DENSITY 5/5" in big(log, t0 + 1020, t0 + 1100)
    (ms, d, c, g, n), = morphs(log)
    assert (d, c, g) == (4, 0, 0) and n > 0 and t0 + 1250 <= ms < t0 + 1500
    assert "DENSITY 5/5 FROM BAR 1" in foot(log, ms, ms + 100)
    (sms, tick), = switches(log)
    assert abs(sms - (t0 + 300 + LOOP)) < 150 and tick < 48, (sms, tick)           # at the loop: bar 1, its first beat
    assert "DENSITY 5/5 PLAYING" in foot(log, sms, sms + 100) and "DENSITY 5/5" in big(log, sms, sms + 1400)
    ok, longest = no_gap("morph5", sms)
    assert ok, longest                                                             # no stop, no gap at the switch
    assert loud("morph5", t0 + 1100, t0 + 8700) > 1000                              # it played all along
    assert "SAVED" in foot(log, t0 + 9000)
    want = morphed(gen_host, tmp_path, case, full, 4)
    assert raw == want and decode(raw).channels != orig.channels                   # gen_morph's song, byte for byte
    dr = [i for i, ch in enumerate(orig.channels) if ch.role == "drums"][0]
    assert len(decode(raw).channels[dr].notes) > len(orig.channels[dr].notes)       # busier drums


def test_77_6_chords_then_groove_a_new_progression_and_bass_line_drums_identical(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + turn(1000, "KNOB2", 1) + turn(7000, "PRESETS", 1) + \
        [(14800, f"btn {BTN['PLAY']}"), (15000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "morph6", steps, 15200, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    orig, case = composed(gen_host, tmp_path, log, t0, full)
    said = sorted(set(foot(log, t0 + 1020, t0 + 1100)))
    assert len(said) == 1 and re.fullmatch(r"CHORDS 2/\d+", said[0]), said
    assert set(foot(log, t0 + 7020, t0 + 7100)) == {"GROOVE 2/8"} and "GROOVE 2/8" in big(log, t0 + 7020, t0 + 7100)
    assert [(d, c, g) for _, d, c, g, n in morphs(log) if n > 0] == [(2, 1, 0), (2, 1, 1)]
    sw = switches(log)
    assert len(sw) == 2 and all(t < 48 for _, t in sw) and abs(sw[1][0] - (t0 + 300 + 2 * LOOP)) < 150, sw
    chords = morphed(gen_host, tmp_path, case, full, 2, 1, 0)
    got, mid = decode(raw), decode(chords)
    assert raw == morphed(gen_host, tmp_path, case, full, 2, 1, 1)
    for k, ch in enumerate(orig.channels):
        if ch.role == "drums":
            assert mid.channels[k].notes == ch.notes == got.channels[k].notes      # the drums note for note
        if ch.role in ("chords", "bass"):
            assert mid.channels[k].notes != ch.notes, ch.role                      # a new progression under them
        if ch.role in ("bass", "lead"):
            assert got.channels[k].notes != mid.channels[k].notes, ch.role         # GROOVE: a new bass and lead


def test_77_7_twenty_fast_turns_one_compose_one_swap_the_last_setting_plays(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"btndown {BTN['SEL']}")] + \
        [(1020 + 100 * i, f"enc {ENC['KNOB1']} {1 if i % 3 else -1}") for i in range(20)] + \
        [(3100, f"btnup {BTN['SEL']}"), (8800, f"btn {BTN['PLAY']}"), (9000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "morph7", steps, 9200, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    _, case = composed(gen_host, tmp_path, log, t0, full)
    m = morphs(log)
    assert len(m) == 1 and m[0][0] > t0 + 1020 + 1900 + 200 and m[0][1:4] == (4, 0, 0) and m[0][4] > 0, m   # once, after
    assert len(switches(log)) == 1                                                 # one swap
    assert raw == morphed(gen_host, tmp_path, case, full, 4)                       # the last setting


def test_77_8_turned_back_to_as_composed_gives_back_the_songs_very_bytes(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + turn(1000, "KNOB1", -2) + turn(1500, "KNOB2", 2) + turn(2000, "PRESETS", 3) + \
        turn(7000, "KNOB1", 2) + turn(7300, "KNOB2", -2) + turn(7600, "PRESETS", -3) + \
        [(14800, f"btn {BTN['PLAY']}"), (15000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "morph8", steps, 15200, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    _, case = composed(gen_host, tmp_path, log, t0, full)
    m = [(d, c, g) for _, d, c, g, n in morphs(log) if n > 0]
    assert m == [(0, 0, 0), (0, 2, 0), (0, 2, 3), (2, 2, 3), (2, 0, 3), (2, 0, 0)], m   # (each waiting gives way)
    assert len(switches(log)) == 2
    first, _ = make_c(gen_host, tmp_path, case, full)
    assert raw == first                                                            # the song as composed, byte for byte


def test_77_9_a_piece_not_composed_here_says_so_nothing_changes(tmp_path):
    steps = [(0, f"btn {BTN['PLAY']}")] + turn(300, "KNOB1", 1) + turn(500, "KNOB2", 3) + turn(700, "PRESETS", 1) + \
        [(900, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "morph9", steps, 1100, pieces=[song(name="pushed")])
    assert set(foot(log, t0 + 320, t0 + 400)) == {"MORPH: SONGS MADE HERE ONLY"}
    assert set(foot(log, t0 + 520, t0 + 600)) == {"MORPH: SONGS MADE HERE ONLY"}
    assert not morphs(log) and not switches(log)
    assert not [t for t in big(log, t0 + 300) if t.startswith(("DENSITY", "CHORDS", "GROOVE"))]
    hd = [t for y, t in at(log, t0 + 450, t0 + 899) if "BPM" in t]
    was = [t for y, t in at(log, 0, t0 + 299) if "BPM" in t]
    assert was and set(hd) <= {was[-1]}, (was, hd)                                 # the tempo kept (KNOB2 not tempo)


def test_77_10_a_song_too_big_for_32_kb_says_so_and_keeps_what_plays(tmp_path):
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} 5"), (150, f"enc {ENC['KNOB1']} 7"),
             (200, f"enc {ENC['KNOB3']} 64"), (300, f"btn {BTN['PLAY']}")] + turn(1000, "KNOB1", 2) + turn(2000, "KNOB1", -1)
    log, t0 = run(tmp_path, "morph10", steps, 2600)
    m = morphs(log)
    assert m and m[0][1:] == (4, 0, 0, -3), m                                      # GEN_EFULL
    assert "TOO MANY NOTES TO MORPH" in foot(log, m[0][0], m[0][0] + 100)
    assert not switches(log) and not re.search(r"REGEN NOW", log)                 # nothing changed
    assert "DENSITY 2/5" in foot(log, t0 + 2020, t0 + 2100), foot(log, t0 + 2020)  # back at 3/5: one down is 2/5
    assert loud("morph10", t0 + 1100, t0 + 2500) > 1000                             # it plays on


def test_77_11_song_mode_a_morph_is_heard_at_once_with_the_arc(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = SONG + turn(1500, "KNOB1", -1) + [(3000, f"btn {BTN['PLAY']}"), (3200, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "morph11", steps, 3400, flash=flash)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    (ms, d, c, g, n), = morphs(log)
    assert (d, c, g) == (1, 0, 0) and n > 0
    assert re.search(r"^ *\d+ ms  REGEN NOW$", log, re.M) and not switches(log)    # at once: a SONG never loops
    assert "DENSITY 2/5 PLAYING" in foot(log, ms, ms + 100)
    assert "SONG" in chips(log, ms)                                                      # still a SONG (US-110: its mode)
    case = case_of(log, t0, full)
    assert raw == morphed(gen_host, tmp_path, case, full, 1)                       # gen_morph, felt, the arc


def test_77_12_a_morph_is_unsaved_home_asks_save_keeps_it(tmp_path, host_bin):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps = TECHNO + [(1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['SAVE']}")] + turn(1300, "KNOB1", 1) + \
        [(1800, f"btn {BTN['HOME']}"), (2000, f"btn {BTN['SAVE']}"), (2200, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "morph12", steps, 2400, flash=flash)
    assert "SAVED" in foot(log, t0 + 1100, t0 + 1299)
    (ms, d, c, g, n), = morphs(log)
    assert (d, n > 0) == (3, True) and re.search(r"REGEN NOW", log)               # stopped: at once
    assert "DENSITY 4/5" in foot(log, ms, ms + 100)
    assert set(foot(log, t0 + 1800, t0 + 1899)) == {"UNSAVED \xb7 HOME AGAIN: DROP IT"}
    assert "SAVED" in foot(log, t0 + 2000, t0 + 2199)
    assert len(seeds(log)) == 1
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    assert full.startswith("TECHNO ")
