"""US-84: KEYS FOLLOW (host mode). PLAYER, KEYS on (ARP): ENV cycles off, FOLLOW, TRIAD, 7TH, 9TH, SUS4, POWER; FOLLOW's
27 keys play the chord sounding now in the piece (its CHORDS / PAD parts, follow.c): the white keys its tones up, the
black keys a passing note of the scale; `FOLLOW · Am7` large where the position is, following the song; no CHORDS /
PAD part: `FOLLOW: SCALE`, the scale. Host mode logs each key's note (KEY ON ch note) and MIDI out (US-69) shows what
the piece plays. The chord reading itself: tests/follow_test.c (84.1, 84.4)."""
import random, re
from conftest import UI
from test_ui import at, push, script
from test_new_song import run
from conftest import run_host
from fm1c.piece import Piece, Channel, Note, encode

BTN = {"ENV": 4, "SAVE": 9, "ARP": 10, "PLAY": 12, "REC": 13, "HOME": 8}
ENC = {"KNOB1": 2}
WHITE = [k for k in range(27) if (53 + k) % 12 in (0, 2, 4, 5, 7, 9, 11)]
BLACK = [k for k in range(27) if k not in WHITE]
POP = [(0, f"btn {BTN['REC']}"), (100, f"btn {BTN['SAVE']}"), (200, "btn 11"), (300, f"btn {BTN['PLAY']}")]   # MIDI OUT on, POP composed
ROOT = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}


def keys_on(log):
    return [(int(m[1]), int(m[2]), int(m[3])) for m in re.finditer(r"^ *(\d+) ms  KEY ON (\d+) (\d+)$", log, re.M)]


def midi(log):
    return [(int(m[1]), int(m[2], 16), int(m[3]), int(m[4]))
            for m in re.finditer(r"^ *(\d+) ms  MIDI out ([0-9A-F]{2}) (\d+) (\d+) @\d+$", log, re.M)]


def roles(log):
    """the PLAYER rows' roles: {channel: role} (US-109: roles at x 30, the rows in order down the screen)"""
    ys = {}
    for m in re.finditer(r"^ *(\d+) ms  SCREEN (\d+) 30 ([0-9A-F]{4}) ([A-Z]+)$", log, re.M):
        if 0 <= int(m[2]) < 188:                 # (US-110: the rows from the top)
            ys[int(m[2])] = m[4]
    rows = sorted(ys)
    tops = [y for i, y in enumerate(rows) if not i or y - rows[i - 1] > 4]    # (a role in UI_XS sits 2 px lower)
    return {k: ys[y] for k, y in enumerate(tops)}


def sounding(log, chans):
    """[(ms, set of pitch classes)] each time the CHORDS / PAD MIDI channels' notes change: those sounding, else (the
    part resting) the last ones sounded: the notes struck at its latest onset (within 30 ms) and any still held"""
    on, out, last = {}, [], []
    for t, s, p, v in midi(log):
        if s & 15 not in chans:
            continue
        key = (s & 15, p)
        if s & 0xF0 == 0x90 and v:
            on[key] = on.get(key, 0) + 1
            last = [(tt, pp) for tt, pp in last if t - tt < 30] + [(t, p)]
        elif s & 0xF0 in (0x80, 0x90) and on.get(key):
            on[key] -= 1
        now = {pp % 12 for (c, pp), n in on.items() if n}
        out.append((t, now or {pp % 12 for tt, pp in last}))
    return out


def follow_big(log, a, b=10 ** 9):
    return [t for y, t in at(log, a, b) if y == UI.FOOT and t.startswith("FOLLOW")]   # (US-110: the footer says it)


def test_84_2_follow_on_a_composed_pop_every_white_key_a_tone_of_the_chord_sounding(tmp_path):
    """POP composed, KNOB1 to channel 3 (LEAD), ARP (KEYS), ENV (FOLLOW): `FOLLOW · <chord>`; then 8 bars (about 16.5 s
    at 116) of white keys pressed at random: each note a pitch class of the CHORDS part's notes sounding then (the last
    ones sounded when it rests); the chord named on screen has its root among them; a held key keeps its note"""
    rng = random.Random(842)
    steps = POP + [(2300, f"enc {ENC['KNOB1']} 2"), (2400, f"btn {BTN['ARP']}"), (2500, f"btn {BTN['ENV']}")]
    t = 2700
    while t < 2700 + 16600:
        k = rng.choice(WHITE)
        steps += [(t, f"keys {1 << k}"), (t + rng.randrange(60, 200), "keys 0")]
        t += rng.randrange(220, 420)
    log, t0 = run(tmp_path, "fol2", steps, 2700 + 17000)
    assert "KEYS C MAJ FOLLOW" in [x for y, x in at(log, t0 + 2500, t0 + 2600) if y == UI.FOOT]
    names = follow_big(log, t0 + 2500)
    assert names and all(re.fullmatch(r"FOLLOW · [A-G]#?(m|7|m7|maj7|sus4|sus2|dim|m7b5|aug)?", n) for n in names), names
    r = roles(log)
    chans = {c for c, x in r.items() if x in ("CHORDS", "PAD")}
    assert chans, r
    snd = sounding(log, chans)
    presses = [(ms, n) for ms, ch, n in keys_on(log) if ms > t0 + 2600]
    assert len(presses) > 40 and all(ch == 2 for ms, ch, n in keys_on(log) if ms > t0 + 2600)
    checked = 0
    for ms, n in presses:
        before = [s for t, s in snd if t <= ms]
        changes = [t for t, s in snd if abs(t - ms) < 30]
        if changes or not before:               # (within a 30 ms of a chord change: either chord is fair)
            continue
        last = before[-1]
        assert n % 12 in last, (ms, n, sorted(last))
        checked += 1
    assert checked > 30, checked
    shown = set()
    for m in re.finditer(r"^ *(\d+) ms  SCREEN 223 \d+ [0-9A-F]{4} FOLLOW · ([A-G]#?)", log, re.M):   # (US-110: the footer)
        ms, root = int(m[1]), ROOT[m[2]]
        before = [s for t, s in snd if t <= ms + 40 and s]
        if before and not [t for t, s in snd if abs(t - ms) < 60]:
            assert root in before[-1], (ms, m[2], before[-1])
            shown.add(m[2])
    assert shown


def test_84_2_env_cycles_follow_after_off_and_black_keys_pass_in_the_scale(tmp_path):
    """ENV with KEYS on: FOLLOW, TRIAD, 7TH, 9TH, SUS4, POWER, then off again (the footer says each); FOLLOW's black
    keys play notes of the piece's scale (C MAJ: the white notes)"""
    steps = POP + [(2300, f"enc {ENC['KNOB1']} 2"), (2400, f"btn {BTN['ARP']}")] + [(2500 + 100 * i, f"btn {BTN['ENV']}") for i in range(8)]
    t = 3400
    for k in BLACK:
        steps += [(t, f"keys {1 << k}"), (t + 60, "keys 0")]
        t += 120
    log, t0 = run(tmp_path, "fol2b", steps, t + 300)
    said = [[x for y, x in at(log, t0 + 2500 + 100 * i, t0 + 2599 + 100 * i) if y == UI.FOOT][-1] for i in range(8)]
    assert said == ["KEYS C MAJ FOLLOW", "KEYS C MAJ TRIAD", "KEYS C MAJ 7TH", "KEYS C MAJ 9TH", "KEYS C MAJ SUS4",
                    "KEYS C MAJ POWER", "KEYS C MAJ", "KEYS C MAJ FOLLOW"], said
    notes = [n for ms, ch, n in keys_on(log) if ms >= t0 + 3400]
    assert len(notes) == len(BLACK) and all(n % 12 in (0, 2, 4, 5, 7, 9, 11) for n in notes), notes


def test_84_3_hostile_drums_only_follow_says_scale_keys_off_unchanged(tmp_path):
    """a drums-only piece: FOLLOW says `FOLLOW: SCALE` and the white keys walk C major from C4 (as WHITE), the black
    keys silent; KEYS off after FOLLOW: a white key mutes its channel, as it always did (the same screen and MIDI out
    as a run that never turned KEYS on); mashing ENV / ARP / keys 60 times never faults"""
    drums = encode(Piece("drm", 1200, 4 * 384, [Channel("drums", [Note(t * 96, 36 + t % 3 * 2, 80, 110) for t in range(16)])]))
    lines, t = push(100, drums)
    base = [f"{t + 50} btn {BTN['PLAY']}"]
    seq = [f"{t + 300} btn {BTN['ARP']}", f"{t + 400} btn {BTN['ENV']}"]
    seq += [f"{t + 600 + 100 * i} keys {1 << k}" if j == 0 else f"{t + 650 + 100 * i} keys 0"
            for i, k in enumerate([7, 9, 11, 12, 1]) for j in (0, 1)]
    seq += [f"{t + 1200} btn {BTN['ARP']}"]
    tail = [f"{t + 1400} keys 1", f"{t + 1450} keys 0"]
    log, _ = run_host(script(tmp_path, "fol3", lines + base + seq + tail, t + 2000))
    assert "FOLLOW: SCALE" in follow_big(log, t + 400, t + 2400)
    assert [n for ms, ch, n in keys_on(log)] == [60, 62, 64, 65], keys_on(log)     # C4 D4 E4 F4; A#3 (black) silent
    ref, _ = run_host(script(tmp_path, "fol3ref", lines + base + tail, t + 2000))
    def after(lg):
        return [(y, x) for y, x in at(lg, t + 1400, t + 1999)], [m for m in midi(lg) if m[0] >= t + 1400]
    assert after(log) == after(ref), "KEYS off: the keys mute, as before FOLLOW"
    rng = random.Random(843)
    mash = [f"{t + 50} btn {BTN['PLAY']}"]
    for i in range(60):
        what = rng.choice([f"btn {BTN['ENV']}", f"btn {BTN['ARP']}", f"keys {rng.randrange(1 << 27)}", "keys 0", f"btn {BTN['PLAY']}"])
        mash.append(f"{t + 100 + 7 * i} {what}")
    log4, _ = run_host(script(tmp_path, "fol3m", lines + mash, t + 1500))
    assert "SCREEN" in log4
