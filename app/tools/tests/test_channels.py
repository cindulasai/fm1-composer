"""US-39: add / remove channels on the FM-1 (host mode). PLAYER, holding SEL: OCT+ adds a channel after the last
(selected, its role the first of NEW SONG's the piece lacks), OCT- asks to remove the selected one (PLAY = yes, any
other button keeps it). The per-channel choices move with their channels; the piece is edited (SAVE as any edit).
The piece's bytes against a model: tests/edit_test.c (39.1)."""
import sys
from conftest import APP, UI, run_host, screen, wav_frames
from test_ui import push, script, at
from test_link import host_bin  # noqa: F401  (the fixture)
from test_new_song import pulled
from test_live import goertzel, hz
from test_live_send import piece as eight

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, Section, decode, encode  # noqa: E402

BTN = {"OCT_DOWN": 0, "OCT_UP": 1, "SEL": 3, "LFO": 5, "HOME": 8, "SAVE": 9, "PLAY": 12}
ENC = {"PRESETS": 6, "ALGORITHM": 1}            # (US-98: ALGORITHM the sound)
FOOT = UI.FOOT
AUTO = 1


def add_keys(ms):
    return [(ms, f"btndown {BTN['SEL']}"), (ms + 20, f"btn {BTN['OCT_UP']}"), (ms + 40, f"btnup {BTN['SEL']}")]


def remove_keys(ms):
    return [(ms, f"btndown {BTN['SEL']}"), (ms + 20, f"btn {BTN['OCT_DOWN']}"), (ms + 40, f"btnup {BTN['SEL']}")]


def run(tmp_path, name, p, steps, end, flash=None, play=False):
    """p pushed and opened (stopped, unless play); then steps [(ms after t0, what)]: (log, wav), t0"""
    lines, t = push(100, p)
    lines += [f"{t + 50} btn {BTN['PLAY']}"] + ([] if play else [f"{t + 100} btn {BTN['PLAY']}"])
    t0 = t + 150
    for ms, what in steps:
        if isinstance(what, bytes):
            l, _ = push(t0 + ms, what)
            lines += l
        else:
            lines.append(f"{t0 + ms} {what}")
    return run_host(script(tmp_path, name, lines, t0 + end), env={"HOST_FLASH": str(flash)} if flash else None), t0


def three(name="three"):
    """LEAD (A4), BASS (A2), PAD (E5), a note each beat; 2 sections, 120 BPM, 8 bars"""
    pitch = {"lead": 69, "bass": 45, "pad": 76}
    chans = [Channel(r, [Note(b * 96, pitch[r], 80, 100) for b in range(32)], vol=110 - 10 * k, pan=30 + 20 * k)
             for k, r in enumerate(pitch)]
    return encode(Piece(name, 1200, 8 * 384, chans, [Section(0, "A"), Section(4 * 384, "B")], (0, 1)))


def test_39_2_add_pick_its_sound_fill_it_remove_another_save(tmp_path, host_bin):
    flash = tmp_path / "f.bin"
    steps = [*add_keys(0), (100, f"enc {ENC['ALGORITHM']} 1"),
             (200, f"btn {BTN['LFO']}"), (300, "keys 128"), (360, "keys 0"), (500, f"btn {BTN['LFO']}"),
             (600, "enc 0 -3"), *remove_keys(700), (800, f"btn {BTN['HOME']}"),           # asked, then kept
             *remove_keys(900), (1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['SAVE']}")]
    (log, _), t0 = run(tmp_path, "ch2", three(), steps, 1300, flash=flash)
    assert (FOOT, "PART 4 DRUMS: KEYS PLAY IT") in at(log, t0, t0 + 99)   # (US-85: KEYS on)
    row = [txt.lstrip(">") for y, txt in at(log, t0, t0 + 99) if y in (UI.strip(3, True, 4), UI.strip(3, True, 4) + 2)]
    assert "4" in row and "DRUMS" in row, row                                 # selected; the first role the piece lacks
    kit = [txt for y, txt in at(log, t0 + 100, t0 + 199) if y == 211 and txt]   # (US-109: the sound on the browser card)
    assert kit and kit[-1] != "STD KIT", kit                                  # ALGORITHM: its next sound
    assert (4, "4 DRUMS *") in at(log, t0 + 200, t0 + 499)              # STEPS fills the new channel
    assert (FOOT, "REMOVE CH 1? PLAY = YES") in at(log, t0 + 700, t0 + 799)
    assert (FOOT, "KEPT CH 1") in at(log, t0 + 800, t0 + 899)
    assert (FOOT, "CH 1 REMOVED") in at(log, t0 + 1000, t0 + 1099) and (FOOT, "SAVED") in at(log, t0 + 1100)
    back = pulled(tmp_path, host_bin, flash)["three"]
    old = decode(three())
    want = Piece("three", 1200, 8 * 384, old.channels[1:] + [Channel("drums", [Note(0, 60, 24, 100)], mode=AUTO)],
                 old.sections, old.key)
    assert back == encode(want), (decode(back), want)                         # sections, key, volumes and pans kept


def test_39_3_eight_max_one_min_and_no_room(tmp_path):
    (log, _), t0 = run(tmp_path, "ch8", eight("alpha"), [*add_keys(0)], 200)
    assert (FOOT, "8 CHANNELS MAX") in at(log, t0)
    one = encode(Piece("one", 1200, 4 * 384, [Channel("lead", [Note(0, 60, 96, 100)])]))
    (log, _), t0 = run(tmp_path, "ch1", one, [*remove_keys(0), (100, f"btn {BTN['PLAY']}")], 300)
    assert (FOOT, "A SONG NEEDS 1 CHANNEL") in at(log, t0, t0 + 99) and (FOOT, "STOPPED") not in at(log, t0 + 100)
    after = [txt for _, txt in at(log, t0 + 100)]                            # PLAY after it: nothing new, the channel stays
    assert not any("REMOVE" in txt for txt in after) and "STEPS" not in after, after
    full = encode(Piece("full", 1200, 999 * 384, [Channel("lead", [Note(i, 60 + i % 12, 10, 90) for i in range((32768 - 68 - 8) // 6)])]))
    assert 32768 - 16 < len(full) <= 32768
    (log, _), t0 = run(tmp_path, "chfull", full, [*add_keys(0)], 200)
    assert (FOOT, "PIECE FULL") in at(log, t0)


def test_39_3_removed_while_playing_lets_go_mutes_follow(tmp_path):
    steps = [(400, "keys 16"), (460, "keys 0"),                               # mute channel 3 (PAD; A3, the 3rd white key)
             *remove_keys(1000), (1100, f"btn {BTN['PLAY']}")]                 # remove channel 2 (BASS) while playing
    (log, wav), t0 = run(tmp_path, "chplay", three(), [(0, "enc 0 1"), *steps], 3000, play=True)
    assert (FOOT, "CH 2 REMOVED") in at(log, t0 + 1100)
    f = wav_frames(wav)
    s = (t0 + 1150) / 1000
    before, after = (s - 0.6, s - 0.1), (s + 0.3, s + 1.6)
    assert goertzel(f, *before, hz(45)) > 50 * (goertzel(f, *after, hz(45)) + 1), "the bass let go at once"
    assert goertzel(f, *after, hz(69)) > 0.3 * goertzel(f, *before, hz(69)), "the lead plays on"
    assert goertzel(f, *after, hz(76)) * 50 < goertzel(f, *after, hz(69)), "the pad, now channel 2, still muted"


def test_39_3_a_live_send_waiting_holds_for_the_stop(tmp_path):
    steps = [(300, three("gamma")), *add_keys(1000)]
    (log, _), t0 = run(tmp_path, "chlive", three(), steps, 1400, play=True)
    texts = [txt for y, txt in at(log, t0 + 300) if y == FOOT]
    assert "NEXT: gamma" in texts and "NEXT AT STOP: gamma" in texts and "LIVE: gamma" not in texts, texts


def test_39_3_a_role_turned_back_to_the_first_is_lead(tmp_path):
    """NEW SONG (US-98: PRESETS the part's sound type, its role following): KEYS makes part 4 CHORDS; turned back one,
    STYLE'S, it is the plan's LEAD again"""
    from test_new_song import ENC as NS_ENC, run as ns_run
    steps = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {NS_ENC['PART']} 3"),              # row 4: LEAD (KNOB4)
             (200, f"enc {NS_ENC['PRESETS']} 1"), (300, f"enc {NS_ENC['PRESETS']} -1")]   # KEYS, then back
    log, t0 = ns_run(tmp_path, "nsrole", steps, 400)
    assert "> 4 CHORDS" in [t for _, t in at(log, t0 + 200, t0 + 299)]
    assert "> 4 LEAD" in [t for _, t in at(log, t0 + 300, t0 + 399)], at(log, t0 + 300, t0 + 399)


def test_39_3_a_section_of_the_longest_name_launches_and_says_its_whole_name(tmp_path):
    """sections named with the most letters a name holds (8): its key launches it and the footer says the whole name
    (the host build stops on any write past a buffer)"""
    p = encode(Piece("long", 1200, 8 * 384, [Channel("lead", [Note(0, 60, 96, 100)])],
                     [Section(0, "ABCDEFGH"), Section(4 * 384, "IJKLMNOP")]))
    (log, _), t0 = run(tmp_path, "sname", p, [(0, f"keys {1 << 14}"), (40, "keys 0")], 300)   # F#4 + 1: section 2
    assert (FOOT, "PLAYING IJKLMNOP") in at(log, t0), [x for x in at(log, t0) if x[0] == FOOT]


def test_39_3_a_key_past_the_last_section_launches_nothing(tmp_path):
    p = encode(Piece("two", 1200, 8 * 384, [Channel("lead", [Note(0, 60, 96, 100)])],
                     [Section(0, "ONE"), Section(4 * 384, "TWO")]))
    (log, _), t0 = run(tmp_path, "sname3", p, [(0, f"keys {1 << 15}"), (40, "keys 0")], 300)   # the third section's key
    assert not [x for x in at(log, t0) if x[0] == FOOT and x[1].startswith(("PLAYING", "NEXT"))]


def test_39_4_a_live_switch_to_the_same_role_with_another_sound_takes_the_new_sound(tmp_path):
    """delta (PAD, sound 1) -> gamma (PAD, sound 3): after the switch, channel 1's harmonics are gamma's sound 3's,
    not delta's sound 1's (the screen shows the piece's table either way; this listens)"""
    import math
    from test_live_send import foot, session, sound_of

    def pads(name, snd):
        chans = [Channel(r, [Note(t * 96, (36 if r == "drums" else 50 + c * 5) + t % 2, 90, 100) for t in range(16)],
                         sound=snd if c == 0 else Channel(r).sound) for c, r in enumerate(["pad", "bass", "drums"])]
        return encode(Piece(name, 1000, 4 * 384, chans))

    def timbre(first, then):
        (log, wav), t = session(tmp_path, f"snd{first}{then}", [(600, pads("gamma", then))], 3400, first=pads("delta", first))
        live = min(ms for ms, txt in foot(log, t + 600) if txt == "LIVE: gamma")
        f, s0, s1 = wav_frames(wav), (live + 600) / 1000, (t + 3300) / 1000           # (after the cut notes fade)
        v = [sum(goertzel(f, s0, s1, hz(n) * h) for n in (50, 51)) ** 0.5 for h in range(1, 9)]   # D3/D#3 harmonics
        m = math.sqrt(sum(x * x for x in v)) or 1
        (fx, _), u = session(tmp_path, f"snd{first}{then}fx", [(100, "btn 2")], 400, first=pads("delta", first))   # (US-109:
        return [x / m for x in v], ([x for y, x in at(fx, u + 100, u + 390) if y == UI.FX_SOUND and x] or [None])[-1]   # on FX)
    got, was = timbre(1, 3)
    want, own = timbre(3, 3)
    old, _ = timbre(1, 1)
    assert was != own                                                                  # two sounds, one role
    d = lambda a, b: math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))
    assert d(got, old) > 0.3 and d(got, want) < d(got, old), (d(got, want), d(got, old))   # nearer sound 3 than sound 1


def test_39_3_removing_from_eight_channels_frees_the_last_slot_cleanly(tmp_path):
    """8 channels, the 3rd removed: 7 left, the freed 8th slot reset (the host build stops on any read or write past
    its 8 slots)"""
    (log, _), t0 = run(tmp_path, "rm8", eight("alpha"), [(0, "enc 0 2"), *remove_keys(100), (200, f"btn {BTN['PLAY']}")], 600)
    assert (FOOT, "CH 3 REMOVED") in at(log, t0 + 200)


def test_39_3_remove_keeps_the_mutes_below_moves_the_selection_and_allows_two_to_one(tmp_path):
    from test_live_send import strip
    four = encode(Piece("four", 1200, 4 * 384, [Channel(r, [Note(0, 60, 96, 100)]) for r in ("lead", "bass", "pad", "arp")]))
    steps = [(0, "keys 4"), (40, "keys 0"),                                   # mute channel 2 (G3, the 2nd white key)
             (100, "enc 0 2"), *remove_keys(200), (300, f"btn {BTN['PLAY']}")]   # select channel 3, remove it
    (log, _), t0 = run(tmp_path, "rmmute", four, steps, 600)
    assert (FOOT, "CH 3 REMOVED") in at(log, t0 + 300)
    assert "MUTED" in strip(log, t0 + 300, t0 + 590, 1), "channel 2 still muted"
    assert "MUTED" not in strip(log, t0 + 300, t0 + 590, 2), "channel 3 (was 4) not muted"
    steps = [(0, "enc 0 2"), *remove_keys(100), (200, f"btn {BTN['PLAY']}")]   # the last of 3 selected and removed
    tri = encode(Piece("tri", 1200, 4 * 384, [Channel(r, [Note(0, 60, 96, 100)]) for r in ("lead", "bass", "pad")]))
    (log, _), t0 = run(tmp_path, "rmlast", tri, steps, 500)
    assert (FOOT, "CH 3 REMOVED") in at(log, t0 + 200)
    from conftest import screen_raw
    assert [t for ms, y, x, c, t in screen_raw(log) if t0 + 200 <= ms <= t0 + 490 and y == UI.strip(1, nch=2) + 2
            and t.lstrip(">") == "2" and c == UI.ACC], "the selection moves to the new last channel (its number amber)"
    two = encode(Piece("two", 1200, 4 * 384, [Channel(r, [Note(0, 60, 96, 100)]) for r in ("lead", "bass")]))
    (log, _), t0 = run(tmp_path, "rmtwo", two, [(0, "enc 0 1"), *remove_keys(100), (200, f"btn {BTN['PLAY']}")], 500)
    assert (FOOT, "REMOVE CH 2? PLAY = YES") in at(log, t0 + 100, t0 + 199) and (FOOT, "CH 2 REMOVED") in at(log, t0 + 200)
