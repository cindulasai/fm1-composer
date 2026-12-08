"""US-69: MIDI out of the playing piece (host mode). While COMPOSER plays, each part's notes also go out as USB MIDI:
part N on channel N (1..8), the piece's first drums part on 10; the velocities the synth gets; all-notes-off (CC 123)
on each channel used at a stop, a piece change, a part muted (or soloed away); MIDI clock (24 a quarter) with start /
stop. LIBRARY's REC turns MIDI OUT on / off (off at first), kept in blob 3 (prefs.c); the foot says which. The ring is
the FM-1's 64 events: full, an event is dropped and counted, never waited for. Host mode logs what a computer reads
(tests/host.c: "MIDI out ST D1 D2 @frame", a 64-byte packet a millisecond; HOST_MIDI_STALL: a host not reading).
The ring and the all-notes-off owed under a full ring: tests/player_test.c (69.4). (Decision 96.)"""
import re, sys
from conftest import APP, UI, run_host, screen_raw
from test_ui import push, script
from test_link import host_bin  # noqa: F401  (the fixture)

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, encode  # noqa: E402

BTN = {"SEL": 3, "HOME": 8, "PLAY": 12, "REC": 13}
FPT = 60 * 44100 / (120 * 96)                    # frames a tick at 120 BPM
LABEL_Y = UI.LIB_STATUS                                # the footer's MIDI Out confirmation
ROLES = ("lead", "bass", "drums", "pad", "chords", "counter", "arp", "fx")


def events(log):
    """[(ms read, status, d1, d2, frame its audio block began on)] in the order a computer read them"""
    return [(int(m[1]), int(m[2], 16), int(m[3]), int(m[4]), int(m[5]))
            for m in re.finditer(r"^ *(\d+) ms  MIDI out ([0-9A-F]{2}) (\d+) (\d+) @(\d+)$", log, re.M)]


def drops(log):
    return int(re.search(r"MIDI out drops (\d+)", log)[1])


def held(evs):
    """the notes a DAW still holds after these events: {(channel, pitch)}"""
    on = set()
    for _, st, d1, d2, _ in evs:
        ch, kind = st & 15, st & 0xF0
        if kind == 0x90 and d2:
            on.add((ch, d1))
        elif kind in (0x80, 0x90):
            on.discard((ch, d1))
        elif kind == 0xB0 and d1 == 123:
            on = {n for n in on if n[0] != ch}
    return on


def label(log, t0=0, t1=1 << 30):
    """The last MIDI Out confirmation on the Library footer in this interval."""
    got = [t for ms, y, x, c, t in screen_raw(log) if t0 <= ms <= t1 and y == LABEL_Y and t in ("MIDI OUT ON", "MIDI OUT OFF")]
    return got[-1] if got else None


def run(tmp_path, name, data, steps, end, midi=True, env=None):
    """data pushed; REC (MIDI OUT on) when midi; PLAY; then steps [(ms after t0, what)]: (log, wav), t0 (PLAY's time)"""
    lines, t = push(100, data)
    if midi:
        lines.append(f"{t + 20} btn {BTN['REC']}")
    t0 = t + 50
    lines.append(f"{t0} btn {BTN['PLAY']}")
    for ms, what in steps:
        if isinstance(what, bytes):
            lines += push(t0 + ms, what)[0]
        else:
            lines.append(f"{t0 + ms} {what}")
    return run_host(script(tmp_path, name, lines, t0 + end), env=env), t0


TRIO = [[Note(i * 48, 60 + i % 7, 40, 50 + 5 * (i % 12)) for i in range(16)],                      # LEAD 8ths
        [Note(i * 96, 36 + i % 5, 90, 70 + 7 * (i % 8)) for i in range(8)],                         # BASS quarters
        [Note(t, 36 + k % 3, 20, 100 + k % 27)                                                      # DRUMS, uneven
         for k, t in enumerate([0, 72, 96, 168, 192, 264, 288, 384, 456, 480, 552, 600, 672, 744])]]


def three(name="trio"):
    """LEAD, BASS, DRUMS (TRIO: pitch and velocity moving); 2 bars, 120 BPM"""
    return encode(Piece(name, 1200, 2 * 384, [Channel(r, n) for r, n in zip(ROLES[:3], TRIO)], [], None))


def held_long(name, base=60):
    """3 parts (the 3rd drums), each holding a whole-bar note: a mute or a stop finds them sounding; 1 bar, 120 BPM"""
    return encode(Piece(name, 1200, 384, [Channel(r, [Note(0, base + 7 * k, 380, 90 + k)]) for k, r in enumerate(ROLES[:3])], [], None))


def test_69_1_a_pushed_3_part_piece_goes_out_note_for_note_for_two_bars(tmp_path, host_bin):
    (log, _), t0 = run(tmp_path, "mo1", three(), [], 4000)
    ev = events(log)
    assert drops(log) == 0
    want, mch = [], {0: 0, 1: 1, 2: 9}                                   # parts 1, 2 on channels 1, 2; drums on 10
    for c, notes in enumerate(TRIO):
        for k, n in enumerate(notes):
            want.append((n.tick, c, k, 0x90 | mch[c], n.pitch, n.vel, n.dur))
    want.sort()
    ons = [e for e in ev if e[1] & 0xF0 == 0x90][:len(want)]
    assert [(st, p, v) for *_, st, p, v, _ in want] == [(e[1], e[2], e[3]) for e in ons]   # pitch, channel, velocity, order
    assert ev[0][1] == 0xFA and ev[1][1] == 0xF8                         # start, then the first clock, before any note
    res = [e[4] - w[0] * FPT for e, w in zip(ons, want)]                 # each note's frame less its exact time
    offs = []
    for tick, c, k, st, p, vel, dur in want:                             # each ends on its own channel at its tick + dur
        e = next(e for e in ev if e[1] == (0x80 | mch[c]) and e[2] == p and e[4] >= ons[0][4] + tick * FPT - 300)
        offs.append(e[4] - (tick + dur) * FPT)
    # one start frame puts every note on and off in the 256-frame audio buffer holding its exact time (to the synth's
    # own 32-frame control block): the stamps are the buffers' first frames
    assert max(res + offs) - min(res + offs) < 256 + 32, (min(res + offs), max(res + offs))
    clocks = [e[4] for e in ev if e[1] == 0xF8 and e[4] < ons[0][4] + 768 * FPT - 128]
    assert len(clocks) == 2 * 4 * 24, len(clocks)                        # 24 a quarter, 2 bars
    assert all(abs(c - ons[0][4] - k * 4 * FPT) < 256 + 32 for k, c in enumerate(clocks))
    assert not [e for e in ev if e[1] & 0xF0 not in (0x80, 0x90) and e[1] not in (0xFA, 0xF8)]   # nothing else while it plays


def test_69_2_stop_next_piece_and_mute_let_every_note_go_solo_and_mute_heard(tmp_path, host_bin):
    sel, key = BTN["SEL"], lambda ms, bit: [(ms, f"keys {bit}"), (ms + 60, "keys 0")]
    steps = [*key(1000, 4), (1500, f"btndown {sel}"), *key(1520, 1), (1600, f"btnup {sel}"), (2400, f"btn {BTN['PLAY']}")]
    (log, _), t0 = run(tmp_path, "mo2", held_long("held"), steps, 2800)
    ev = events(log)
    at = lambda ms: [e for e in ev if e[0] >= t0 + ms and e[1] != 0xF8]  # noqa: E731  (clocks aside)
    mute = next(i for i, e in enumerate(ev) if e[0] >= t0 + 1000 and e[1:3] == (0xB1, 123))
    assert held(ev[:mute + 1]) <= {(0, 60), (9, 74)}                    # part 2 muted: its note let go, then CC 123
    assert not [e for e in ev[mute:] if e[1] == 0x91]                    # and nothing of it after
    assert {e[1] & 15 for e in ev if e[0] < t0 + 1000 and e[1] & 0xF0 == 0x90} == {0, 1, 9}
    solo = next(i for i, e in enumerate(ev) if e[0] >= t0 + 1520 and e[1:3] == (0xB9, 123))
    assert held(ev[:solo + 1]) <= {(0, 60)}                              # part 1 soloed: the drums part let go
    assert {e[1] for e in ev[solo:] if e[1] & 0xF0 == 0x90} == {0x90}   # only part 1 after
    stop = [e[1:3] for e in at(2400)]                                    # the note let go, stop, CC 123 on channel 1
    assert stop == [(0x80, 60), (0xFC, 0), (0xB0, 123)], stop
    assert held(ev) == set()                                              # stopped: nothing hangs

    # the next piece (a live send while it plays): the old channels let go before the new piece's first note
    (log, _), t0 = run(tmp_path, "mo2b", held_long("one"), [(900, held_long("two", 40))], 4000)
    ev = events(log)
    assert any(t == "LIVE: two" for ms, y, x, c, t in screen_raw(log) if y == UI.FOOT)
    first = next(i for i, e in enumerate(ev) if e[1] & 0xF0 == 0x90 and e[2] in (40, 47, 54))
    assert held(ev[:first]) == set() and {(0xB0, 123), (0xB1, 123), (0xB9, 123)} <= {e[1:3] for e in ev[:first]}
    assert not [e for e in ev[first:] if e[1] & 0xF0 == 0x90 and e[2] in (60, 67, 74)]   # nothing of the old piece
    assert drops(log) == 0


def test_69_3_midi_out_off_sends_nothing_and_the_setting_survives_a_reboot(tmp_path, host_bin):
    flash = tmp_path / "flash.bin"
    env = {"HOST_FLASH": str(flash)}
    home_rec = [(1000, f"btn {BTN['HOME']}"), (1300, f"btn {BTN['REC']}")]
    (log, _), t0 = run(tmp_path, "mo3a", three("off"), home_rec, 4800, midi=False, env=env)
    assert events(log) == [] and drops(log) == 0                         # off (the default): nothing at all
    assert label(log, 0, t0 - 1) is None and label(log, t0 + 1300) == "MIDI OUT ON"
    assert any(t0 + 4300 <= ms < t0 + 4380 and y == LABEL_Y and not t for ms, y, _, _, t in screen_raw(log))
    assert len(re.findall(r"ms  blob 3 saved", log)) == 1                # kept at once
    lines = ["1500 btn 12", "2500 btn 8", "2800 btn 13"]                 # reboot: play (on, as kept), back, REC: off
    log = run_host(script(tmp_path, "mo3b", lines, 3100), env=env)[0]
    assert label(log, 0, 1499) is None and label(log, 2800) == "MIDI OUT OFF"
    ev = events(log)
    assert ev and ev[0][1] == 0xFA and all(1500 <= e[0] <= 2600 for e in ev) and held(ev) == set()
    log = run_host(script(tmp_path, "mo3c", ["1500 btn 12"], 2500), env=env)[0]
    assert label(log, 0, 1499) is None and events(log) == [] and drops(log) == 0   # off, kept


def dense(tempo_x10=3000):
    """8 parts of 16th-note pairs (the 3rd drums), 2 bars, 300 BPM: the most a piece asks of MIDI out at once"""
    chans = [Channel(r, [Note(s * 24, (38 if r == "drums" else 40 + c * 5) + k * 7 + s % 5, 20, 100)
                         for s in range(32) for k in range(2)]) for c, r in enumerate(ROLES)]
    return encode(Piece("dense", tempo_x10, 2 * 384, chans, [], None))


def test_69_4_hostile_a_dense_piece_at_max_tempo_a_stalled_host_and_a_push_while_it_plays(tmp_path, host_bin):
    from conftest import wav_frames
    from test_channels import three as small                             # (3 parts, 2 sections: the live send)
    steps = [(1500, small("pushed")), (4000, f"btn {BTN['PLAY']}")]
    (stalled, wav_s), t0 = run(tmp_path, "mo4a", dense(), steps, 4500, env={"HOST_MIDI_STALL": "1"})
    assert events(stalled) == [] and drops(stalled) > 1000, drops(stalled)   # nothing read: dropped and counted
    live = [ms for ms, y, x, c, t in screen_raw(stalled) if y == UI.FOOT and t == "LIVE: pushed"]
    assert live and t0 + 1500 < live[0] < t0 + 3000                     # the push over SysEx still took over
    (off, wav_o), _ = run(tmp_path, "mo4b", dense(), steps, 4500, midi=False)
    a, b = wav_frames(wav_s), wav_frames(wav_o)
    assert len(a) == len(b) == (t0 + 4500) * 441 // 10 // 256 * 256 * 2 and a == b   # the audio: sample for sample as without MIDI out
    # a host that stops reading for 2 s, across the push and the stop, then reads again: nothing hangs
    (log, wav_r), _ = run(tmp_path, "mo4c", dense(), steps, 4500, env={"HOST_MIDI_STALL": f"{t0 + 1000}-{t0 + 4200}"})
    ev = events(log)
    assert drops(log) > 100 and wav_frames(wav_r) == a
    assert ev and not [e for e in ev if t0 + 1000 <= e[0] < t0 + 4200] and held(ev) == set()
    assert any(t == "LIVE: pushed" for ms, y, x, c, t in screen_raw(log) if y == UI.FOOT)
