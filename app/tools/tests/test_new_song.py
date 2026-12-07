"""US-38: NEW SONG on the FM-1 (host mode). LIBRARY: SAVE opens the set-up screen (KNOB1 channels, KNOB4 one (US-70),
PRESETS its role, KNOB2 tempo, KNOB3 bars); PLAY makes the empty piece, saved at once as NEW n, and opens it in PLAYER.
The piece re-read from flash (fm1c pull) is byte for byte fm1c's encode() of the same empty piece."""
import sys
from conftest import APP, UI, knobs, run_host, screen, wav_frames, LEFT
from test_ui import push, script, at
from test_link import host_bin  # noqa: F401  (the fixture: xfer.c + lib.c on this computer)
from test_cli import fm1c
from test_edit_ui import song

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, decode, encode  # noqa: E402
SINE_KEY, STD_KIT = 8, 0                         # (US-98) KEYS' first (CHORDS' own sound is not a KEYS one); DRUMS' first kit

BTN = {"HOME": 8, "SAVE": 9, "PLAY": 12, "LFO": 5}
ENC = {"SELECT": 0, "KNOB1": 2, "KNOB2": 3, "KNOB3": 4, "PRESETS": 6, "PART": 5}   # (US-70: KNOB4 picks a part)
AUTO = 1                                                         # a channel's voice: the sound's own (fm1c POLY, AUTO, …)
FOOT = UI.FOOT


def run(tmp_path, name, steps, end, pieces=(), flash=None):
    """push pieces, then steps [(ms after, what)] from LIBRARY: (log, t0)"""
    lines, t = [], 100
    for p in pieces:
        l, t = push(t, p)
        lines += l
    t0 = t + 50
    lines += [f"{t0 + ms} {what}" for ms, what in steps]
    env = {"HOST_FLASH": str(flash)} if flash else None
    log, _ = run_host(script(tmp_path, name, lines, t0 + end), env=env)
    return log, t0


def pulled(tmp_path, host_bin, flash):
    """every library piece as fm1c pulls it: {name: bytes}"""
    port = f"exec:{host_bin} {flash}"
    out = {}
    for line in fm1c("list", "--port", port).stdout.splitlines():
        if not line.startswith("#"):
            continue
        pid, name = line.split()[0].lstrip("#"), line.split(None, 1)[1].rsplit(None, 1)[0].strip()
        dst = tmp_path / f"p{pid}.f1p"
        assert fm1c("pull", pid, "-o", dst, "--port", port).returncode == 0
        out[decode(dst.read_bytes()).name] = dst.read_bytes()
    return out


def empty(name, tempo_x10, bars, roles):
    return encode(Piece(name, tempo_x10, bars * 384, [Channel(r, mode=AUTO) for r in roles]))


def test_38_1_set_up_screen_then_an_empty_piece_of_those_channels(tmp_path, host_bin):
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (50, f"enc {ENC['SELECT']} -1"), (100, f"enc {ENC['KNOB1']} 2"), (200, f"enc {ENC['PART']} 3"),
             (300, f"enc {ENC['PRESETS']} -1"), (400, f"enc {ENC['PART']} -1"), (500, f"enc {ENC['PRESETS']} 1"),
             (600, f"enc {ENC['KNOB2']} -2"), (700, f"enc {ENC['KNOB3']} -4"), (800, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "ns1", steps, 1000, flash=flash)
    assert (UI.NS_STYLE, "POP") in at(log, t0, t0 + 49)                          # (US-70) never EMPTY at first
    first = at(log, t0 + 50, t0 + 99)
    for want in ((UI.CHIP, "NEW SONG"), (UI.RIGHT, "116 BPM"), (UI.NS_LEN, "8 BARS \xb7 0:17"), (UI.NS_STYLE, "EMPTY"), (UI.NS_COUNT, "A BLANK GRID"), (UI.ns(0), "> 1 DRUMS"), (UI.ns(1), "  2 BASS"),
                 (UI.ns(2), "  3 CHORDS"), (UI.ns(3), "  4 LEAD"), (FOOT, "PLAY MAKES IT  HOME CANCELS")):
        assert want in first, (want, first)                                   # the defaults
    assert (UI.ns(5), "  6 ARP") in at(log, t0 + 100, t0 + 199)                    # 6 channels: PAD, ARP added
    assert (UI.ns(3), "> 4 DRUMS") in at(log, t0 + 300, t0 + 399)                  # (US-98) STYLE'S, one back: DRUMS, the last type
    assert (UI.ns(2), "> 3 CHORDS") in at(log, t0 + 500, t0 + 599)                  # STYLE'S + 1: KEYS, CHORDS
    assert (UI.RIGHT, "114 BPM") in at(log, t0 + 700, t0 + 799) and (UI.NS_LEN, "4 BARS \xb7 0:08") in at(log, t0 + 700, t0 + 799)
    player = at(log, t0 + 800, t0 + 999)
    assert (4, "NEW 1") in player and (UI.KB_VAL, "114") in player   # (US-109: the tempo on the knob bar, no bar:beat row)
    assert (FOOT, "EMPTY: FILL WITH STEPS / REC") in player
    roles = ("drums", "bass", "chords", "drums", "pad", "arp")
    want = Piece("NEW 1", 1140, 4 * 384, [Channel(r, mode=AUTO) for r in roles])
    want.channels[2].sound, want.channels[3].sound = SINE_KEY, STD_KIT                # (US-98: the types picked, their sounds kept)
    got = pulled(tmp_path, host_bin, flash)
    assert list(got) == ["NEW 1"] and decode(got["NEW 1"]) == want, decode(got["NEW 1"])   # saved at once


def test_38_2_filled_with_steps_saved_newest_first_one_format(tmp_path, host_bin):
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (50, f"enc {ENC['SELECT']} -1"), (100, f"btn {BTN['PLAY']}"), (300, f"btn {BTN['LFO']}"),
             (400, "keys 128"), (460, "keys 0"), (600, f"btn {BTN['LFO']}"), (700, f"btn {BTN['SAVE']}"),
             (800, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "ns2", steps, 1000, pieces=[song(name="older")], flash=flash)
    said = [t for y, t in at(log, t0 + 700, t0 + 799) if y == FOOT]
    assert "SAVED \xb7 PART 2 EMPTY: USE REC" in said, said    # (US-104: kept, and the empty parts said)
    lib = at(log, t0 + 800)
    assert (UI.lib(0), "> NEW 1") in lib and (UI.RIGHT, "2 PIECES") in lib                  # newest first
    raw = pulled(tmp_path, host_bin, flash)["NEW 1"]
    back = decode(raw)
    assert encode(back) == raw and len(back.channels) == 4
    assert [(n.tick, n.pitch) for n in back.channels[0].notes] == [(0, 60)] and all(not c.notes for c in back.channels[1:])


def test_38_3_one_and_eight_channels_clashing_names_and_cancel(tmp_path, host_bin):
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (100, f"btn {BTN['HOME']}"),                          # cancel: nothing made
             (200, f"btn {BTN['SAVE']}"), (250, f"enc {ENC['SELECT']} -1"), (300, f"enc {ENC['KNOB1']} -9"), (350, f"enc {ENC['PART']} 5"),
             (400, f"btn {BTN['PLAY']}"), (600, f"btn {BTN['HOME']}"),
             (700, f"btn {BTN['SAVE']}"), (750, f"enc {ENC['SELECT']} -1"), (800, f"enc {ENC['KNOB1']} 9"), (850, f"enc {ENC['PART']} 9"),
             (900, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "ns3", steps, 1100, pieces=[song(name="NEW 1")], flash=flash)
    assert (UI.RIGHT, "1 PIECE") in at(log, t0 + 100, t0 + 199)                     # HOME: back, the library as it was
    assert knobs(log, t0 + 300, t0 + 349)[0] == ("PARTS", "1") and (UI.NS_COUNT, "A BLANK GRID") in at(log, t0 + 250, t0 + 399) and (UI.ns(0), "> 1 DRUMS") in at(log, t0 + 350, t0 + 399)
    assert (4, "NEW 2") in at(log, t0 + 400, t0 + 599)                        # NEW 1 taken: the next free
    assert knobs(log, t0 + 800, t0 + 849)[0] == ("PARTS", "8") and (UI.ns(7), "> 8 PERC") in at(log, t0 + 850, t0 + 899)
    got = pulled(tmp_path, host_bin, flash)
    assert sorted(got) == ["NEW 1", "NEW 2", "NEW 3"]
    assert got["NEW 2"] == empty("NEW 2", 1160, 8, ["drums"])
    assert got["NEW 3"] == empty("NEW 3", 1160, 8, ["drums", "bass", "chords", "lead", "pad", "arp", "counter", "percussion"])


def test_38_3_library_full_makes_nothing(tmp_path, host_bin):
    big = [song([Note(i * 24, 60 + i % 12, 10, 90) for i in range(5322)], f"big{k}", bars=999) for k in range(9)]
    small = song(name="small")
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['SAVE']}"), (50, f"enc {ENC['SELECT']} -1"), (100, f"btn {BTN['PLAY']}"), (200, f"btn {BTN['HOME']}")]
    log, t0 = run(tmp_path, "nsfull", steps, 300, pieces=[*big, small], flash=flash)
    assert (FOOT, "LIBRARY FULL") in at(log, t0 + 100, t0 + 199)
    assert not any(txt.startswith("NEW ") for _, txt in at(log, t0 + 100, t0 + 199)) and (UI.RIGHT, "10 PIECES") in at(log, t0 + 200)
    got = pulled(tmp_path, host_bin, flash)
    assert sorted(got) == sorted([f"big{k}" for k in range(9)] + ["small"])
    for p in [*big, small]:                                                  # the library untouched: byte for byte
        assert got[decode(p).name] == p, decode(p).name


def test_38_3_an_empty_piece_plays_silent_and_loops_its_length(tmp_path):
    steps = [(0, f"btn {BTN['SAVE']}"), (50, f"enc {ENC['SELECT']} -1"), (100, f"enc {ENC['KNOB2']} 127"), (200, f"enc {ENC['KNOB3']} -9"),
             (300, f"btn {BTN['PLAY']}"), (400, f"btn {BTN['PLAY']}")]
    log, t0 = run(tmp_path, "nsplay", steps, 3000)
    w = wav_frames(APP / "build/host/nsplay.wav")                                # an empty piece played: silence
    seg = w[int((t0 + 500) / 1000 * 44100) * 2:int((t0 + 2900) / 1000 * 44100) * 2]
    assert seg and max(abs(v) for v in seg) < 50, max(abs(v) for v in seg)
    assert (UI.RIGHT, "240 BPM") in at(log, t0 + 200, t0 + 299) and (UI.NS_LEN, "1 BAR \xb7 0:01") in at(log, t0 + 200, t0 + 299)               # clamped: 240, 1 bar
    left = [txt for ms, y, txt in screen(log) if y == UI.TITLE and LEFT.fullmatch(txt) and ms >= t0 + 400]   # (US-109:
    left = [t for i, t in enumerate(left) if not i or t != left[i - 1]]     # the seconds left, in the header)
    assert left and set(left) <= {"-0:01", "-0:00"}, left                        # a 1 s loop: never more than a second left
    assert not [t for y, t in at(log, t0 + 1500, t0 + 2999) if y == FOOT and t.startswith("STOP")]   # round again, still playing
    assert (FOOT, "PLAYING") in at(log, t0 + 400, t0 + 499)
