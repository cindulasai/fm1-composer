"""US-74: a song composed on the FM-1 picks contrasting sounds from its style's palette and grooves (host mode).
feel.c after gen.c: each part's sound from the style's palette (no two pitched parts on one sound, LEAD and CHORDS in
different categories), each note's onset and velocity humanized from the seed. The palettes and the feel's bounds:
tests/feel_test.c (74.1-74.7). Here: the FM-1 keeps exactly what gen_host "fm1" makes (74.8), PRESETS still wins
(74.9), a pushed piece is played and kept untouched (74.10)."""
import re, sys
from conftest import APP, UI
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_surprise import BTN, ENC, seeds, loud
from test_browse import cats, members, shown

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Piece, Channel, Note, encode, decode  # noqa: E402

KEYS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
ROLES = ["drums", "bass", "chords", "lead"]                      # NEW SONG's first four
FEEL = APP / "firmware/src/feel.c"


def palette(style):
    """{slot: [sound ids]} of feel.c's FEEL_PAL for the style (0 POP .. 11 CINEMA), read from the source"""
    src = FEEL.read_text()
    ids = {m[0]: int(m[1]) for m in re.findall(r"^#define (FL_\w+)\s+FSND\((\d+),", src, re.M)}
    body = src[src.index("FEEL_PAL["):]
    blocks = re.findall(r"\{   /\* (\w+)[^*]*\*/\n(.*?)\}\},?\n", body, re.S)
    rows = re.findall(r"\{([^{}]*)\}", blocks[style][1] + "}")
    slots = ["lead", "counter", "chords", "pad", "bass", "arp", "kit"]
    return {s: [ids[x.strip()] for x in r.split(",") if x.strip() in ids] for s, r in zip(slots, rows)}


def compose(tmp_path, name, style_turns, extra=(), end=3000):
    """NEW SONG from LIBRARY: SELECT style_turns from POP, PLAY at 200, SAVE (kept when stopped), PLAY stops it"""
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (50, "btn 11"), (100, f"enc {ENC['STYLE']} {style_turns}"), (200, f"btn {BTN['PLAY']}"), *extra,
             (2500, f"btn {BTN['SAVE']}"), (2600, f"btn {BTN['PLAY']}"), (2800, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, name, steps, end, flash=flash)
    return log, t0, flash


def test_74_8_composed_song_kept_as_gen_host_fm1_makes_it_palette_sounds_distinct_lead_chords_differ(tmp_path, host_bin, gen_host):  # noqa: F811
    cs = cats(tmp_path)
    for style in (6, 0, 11):                                                     # LOFI, POP, CINEMA
        d = tmp_path / str(style)
        d.mkdir()
        log, t0, flash = compose(d, f"feel8_{style}", style)
        made = [t for y, t in at(log, t0 + 200, t0 + 400) if y == UI.FOOT and " BPM " in t][0]   # "LOFI D MIN 75 BPM 8 BARS"
        _, tonic, mood, tempo, _, bars = made.split()[:6]
        (full, raw), = pulled(d, host_bin, flash).items()
        seed = seeds(log)[int(full.split()[1])]
        case = (style, int(mood == "MIN"), KEYS.index(tonic), int(tempo), int(bars), ROLES, seed, "fm1")
        c, said = make_c(gen_host, d, case, full)
        assert c == raw, said                                                     # the FM-1 keeps feel.c's piece
        plain, _ = make_c(gen_host, d, case[:7] + ("vary",), full)
        p, g = decode(raw), decode(plain)
        assert [ch.role for ch in p.channels] == [ch.role for ch in g.channels]
        assert [[n.pitch for n in ch.notes] for ch in p.channels] == [[n.pitch for n in ch.notes] for ch in g.channels]
        pal, got = palette(style), {ch.role: ch.sound for ch in p.channels}
        for ch in p.channels:
            slot = "kit" if ch.role in ("drums", "percussion") else ch.role
            assert ch.sound in pal[slot], (style, ch.role, ch.sound, pal[slot])   # from its style's palette
        pitched = [ch.sound for ch in p.channels if ch.role not in ("drums", "percussion")]
        assert len(set(pitched)) == len(pitched)                                  # no two on one sound
        assert cs[got["lead"]][0] != cs[got["chords"]][0], (cs[got["lead"]], cs[got["chords"]])
        strips = [t for y, t in at(log, t0 + 200, t0 + 400) if y in [UI.strip(k, True) for k in range(4)]]
        assert cs[got["lead"]][1] in strips and cs[got["chords"]][1] in strips   # the strips name them
        assert loud(f"feel8_{style}", t0 + 600, t0 + 2400) > 1000                 # and it plays


def test_74_9_presets_still_wins_over_the_palette(tmp_path, host_bin):  # noqa: F811
    cs = cats(tmp_path)
    m = members(cs)
    extra = [(400, f"enc {ENC['KNOB1']} 2"), (600, f"enc {ENC['ALGORITHM']} 1")]   # channel 3 (the lead), ALGORITHM + 1 (US-98)
    log, t0, flash = compose(tmp_path, "feel9", 6, extra)
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    lead = [ch for ch in decode(raw).channels if ch.role == "lead"][0].sound
    cat = cs[lead][0]
    want = m[cat][(m[cat].index(lead) + 1) % len(m[cat])]
    assert shown(log, t0 + 600, t0 + 660) == [(f"{cat} {m[cat].index(want) + 1}/{len(m[cat])}", cs[want][1])]
    assert (UI.strip(2, True), cs[want][1]) in at(log, t0 + 600, t0 + 900)             # the lead plays the user's sound


def test_74_10_pushed_piece_played_and_kept_untouched(tmp_path, host_bin):  # noqa: F811
    notes = [Note(k * 96 + (k % 3), 50, 60 + k % 5, 40 + k * 7 % 80) for k in range(16)]   # off the grid, soft
    data = encode(Piece("PUSHED", 1200, 1536, [Channel("lead", notes, sound=135), Channel("chords", notes, sound=135),
                                                Channel("drums", [Note(k * 96, 10, 36, 100) for k in range(16)], sound=0)]))
    flash = tmp_path / "f.bin"
    steps = [(50, f"btn {BTN['PLAY']}"), (1800, f"btn {BTN['PLAY']}"), (2000, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "feel10", steps, 2400, pieces=[data], flash=flash)
    assert loud("feel10", t0 + 300, t0 + 1700) > 1000                             # it played
    assert "GEN " not in log                                                      # nothing composed
    got = pulled(tmp_path, host_bin, flash)
    assert list(got.values()) == [data]                                           # byte for byte as pushed
