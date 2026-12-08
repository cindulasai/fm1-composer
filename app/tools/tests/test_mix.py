"""US-89: MIX on the FM-1 (host mode). FX opens the selected channel's MIX page (KNOB1 VOLUME, KNOB2 PAN, KNOB3 BASS,
KNOB4 TREBLE), FX again EFFECTS (SPACE ECHO WIDTH DRIVE), again FILTER (CUTOFF RESONANCE), again MIX; SELECT the
channel, the page kept; HOME / LFO back to PLAYER; every knob heard at once; SAVE keeps them with the piece (VOLUME /
PAN in its channel record, the rest in blob 1). A composed song gets AUTO-MIX (feel.c mix_levels, composer.c mix_fx).
The shelves, the cost and the knobs spun in the synth: tests/fx_test.c (89.1, 89.3, 89.9); blob 1's packing and v38's
blob made over: tests/prefs_test.c (89.7)."""
import re, subprocess
from pathlib import Path
import pytest
from conftest import APP, UI, run_host, wav_frames
from test_ui import push, script
from test_fx import fx_page
from test_new_song import run
from fm1c.piece import LONG_MAX, Piece, Channel, Note, encode, decode
from test_gen import gen_host  # noqa: F401  (a fixture)

BTN = {"FX": 2, "SEL": 3, "LFO": 5, "HOME": 8, "SAVE": 9, "PLAY": 12, "REC": 13}
ENC = {"SELECT": 0, "KNOB1": 2, "KNOB2": 3, "KNOB3": 4, "KNOB4": 5}
# AUTO-MIX as composer.c / feel.c set it, by role: (VOLUME, PAN shown, SPACE, ECHO, WIDTH, BASS, TREBLE) before the style
AUTO = {"LEAD": (100, "C", 28, 20, 0, 0, 0), "COUNTER": (88, "R20", 30, 12, 10, 0, 0), "CHORDS": (86, "L15", 40, 0, 24, 0, 0),
        "PAD": (78, "C", 66, 0, 40, -3, 0), "BASS": (100, "C", 8, 0, 0, 0, -3), "DRUMS": (100, "C", 0, 0, 0, 0, 0),
        "PERC": (88, "L20", 16, 0, 0, 0, 0), "ARP": (84, "R10", 28, 40, 0, 0, 0)}


def held(name, chans=1, vol=100, pan=64):
    """a piece of saw leads holding a note each 2 bars long, looped (an even level to measure)"""
    cs = [Channel("lead", [Note(0, 57 + 7 * c, 768, 100)], vol=vol if c == 0 else 100, pan=pan if c == 0 else 64) for c in range(chans)]
    return encode(Piece(name, 1200, 768, cs))


def lr(wav, a, b):
    f = wav_frames(wav)
    l, r = f[int(a * 44.1) * 2:int(b * 44.1) * 2:2], f[int(a * 44.1) * 2 + 1:int(b * 44.1) * 2:2]
    return (sum(x * x for x in l) / len(l)) ** 0.5, (sum(x * x for x in r) / len(r)) ** 0.5


def session(tmp_path, name, pieces, steps, end, flash=None):
    lines, t = [], 100
    for p in pieces:
        l, t = push(t, p)
        lines += l
    lines += [f"{t + ms} {w}" for ms, w in steps]
    log, wav = run_host(script(tmp_path, name, lines, t + end), env={"HOST_FLASH": str(flash)} if flash else None)
    return log, wav, t


def test_89_4_mix_page_volume_quieter_pan_left_filter_page_select_save_reload(tmp_path):
    """MIX: KNOB1 -60 makes channel 1 quieter in the audio (at once), KNOB2 to L50 leaves the right side far quieter;
    FX FX shows FILTER; SELECT (one channel) stays on it with FILTER kept (another channel: test_fx 18.6, 89.8); HOME back; SAVE after a stop, power off, on: the
    same VOLUME, PAN, BASS, TREBLE, SPACE, CUTOFF come back"""
    flash = tmp_path / "f.bin"
    steps = [(50, f"btn {BTN['PLAY']}"), (900, f"btn {BTN['FX']}"), (1500, f"enc {ENC['KNOB2']} -50"),
             (2500, f"enc {ENC['KNOB1']} -60"), (3200, f"enc {ENC['KNOB3']} 5"), (3250, f"enc {ENC['KNOB4']} -4"),
             (3300, f"btn {BTN['FX']}"), (3350, f"enc {ENC['KNOB1']} 17"), (3400, f"btn {BTN['FX']}"), (3450, f"enc {ENC['KNOB1']} -27"),
             (3500, f"enc {ENC['SELECT']} 1"), (3600, f"btn {BTN['HOME']}"), (3700, f"btn {BTN['PLAY']}"), (3900, f"btn {BTN['SAVE']}")]
    log, wav, t = session(tmp_path, "mix4", [held("lvl", 1)], steps, 4500, flash)
    head, page, v = fx_page(log, t + 900, t + 1499)
    assert (head, page) == ("FX 1 LEAD", "MIX") and v["VOLUME"] == 100 and v["PAN"] == "C"
    l0, r0 = lr(wav, t + 1000, t + 1450)
    assert fx_page(log, t + 1500, t + 2499)[2]["PAN"] == "L50"
    l1, r1 = lr(wav, t + 1600, t + 2450)
    assert r1 < 0.5 * r0 and l1 > 0.9 * l0, (l0, r0, l1, r1)               # hard left: the right side far quieter
    assert fx_page(log, t + 2500, t + 3199)[2]["VOLUME"] == 40
    l2, r2 = lr(wav, t + 2600, t + 3150)
    assert l2 < 0.6 * l1, (l1, l2)                                          # quieter, at once
    assert fx_page(log, t + 3400, t + 3449)[1] == "FILTER"
    assert fx_page(log, t + 3500, t + 3599)[:2] == ("FX 1 LEAD", "FILTER"), "SELECT on a 1-channel piece: channel 1, FILTER kept"
    assert (UI.FOOT, "KEYS PLAY · FX PAGE · SEL PART") in [(y, x) for ms, y, x in
                                                               [(int(m[1]), int(m[2]), m[3]) for m in re.finditer(r"^ *(\d+) ms  SCREEN (\d+) \d+ [0-9A-F]{4} (.*)$", log, re.M)]
                                                               if t + 3500 <= ms < t + 3600]
    assert "blob 1 saved" in log
    s = [f"100 btn {BTN['PLAY']}", f"400 btn {BTN['FX']}", f"450 btn {BTN['FX']}", f"500 btn {BTN['FX']}"]
    log2, _ = run_host(script(tmp_path, "mix4b", s, 900), env={"HOST_FLASH": str(flash)})
    head, page, v = fx_page(log2, 400)
    assert head == "FX 1 LEAD" and (v["VOLUME"], v["PAN"], v["BASS"], v["TREBLE"], v["SPACE"], v["CUTOFF"]) == (40, "L50", 5, -4, 30 + 17, 100), v   # (SPACE: LEAD's 30, +17)


def test_89_5_pushed_pieces_keep_their_volume_pan_and_no_eq(tmp_path):
    """a Studio / fm1c piece with channel 1 at volume 70, pan 20: MIX shows 70 and L34, BASS / TREBLE 0; played, its
    audio is the very samples of the same piece with the FX screen never opened (opening it changes nothing)"""
    p = held("std", 1, 70, 20)
    log, wav, t = session(tmp_path, "mix5", [p], [(50, f"btn {BTN['PLAY']}"), (300, f"btn {BTN['FX']}")], 1500)
    head, page, v = fx_page(log, t + 300)
    assert (v["VOLUME"], v["PAN"], v["BASS"], v["TREBLE"]) == (70, "L34", 0, 0), v
    _, wav0, _ = session(tmp_path, "mix5ref", [p], [(50, f"btn {BTN['PLAY']}")], 1500)
    assert wav_frames(wav) == wav_frames(wav0)


def fx_round(start, edit=False):
    """Visit the four per-part pages in each of the eight parts, keeping distinct edits."""
    events, windows = [], []
    t = start
    for part in range(8):
        for page, changes in enumerate(((-12, 5, 2, -4), (9, 11, 13, 17), (-21, 2), (5, -7, -8, 10))):
            events.append((t, "btn 2"))
            if edit:
                for knob, value in enumerate(changes):
                    events.append((t + 15 + knob * 10, f"enc {2 + knob} {value + part}"))
            windows.append((part, page, t, t + 69))
            t += 70
        events += [(t, "btn 2"), (t + 20, "btn 8"), (t + 30, f"enc 0 {1 if part < 7 else -7}")]
        t += 60
    return events, windows, t


FX_VALUES = [("VOLUME", "PAN", "BASS", "TREBLE"), ("SPACE", "ECHO", "WIDTH", "DRIVE"),
             ("CUTOFF", "RESONANCE"), ("ATTACK", "DECAY", "SUSTAIN", "RELEASE")]


def fx_values(log, t0, windows):
    out = {}
    for part, page, first, last in windows:
        head, label, values = fx_page(log, t0 + first, t0 + last)
        assert head.startswith(f"FX {part + 1} "), (part, page, head)
        out[(part, label)] = tuple(values[k] for k in FX_VALUES[page])
    return out


@pytest.mark.parametrize("save_mode", ["fx", "player", "snapshot"])
def test_fx_on_eight_parts_survives_stop_and_power_cycle(tmp_path, save_mode):
    flash = tmp_path / "fx-all.bin"
    edits, windows, after = fx_round(950, edit=True)
    if save_mode == "fx":
        edits.append((after, "btn 2"))
    stop_round, stop_windows, end = fx_round(after + 540)
    mid = [(after + 150, "btn 9"), (after + 250, "btn 12")]
    if save_mode == "snapshot":
        mid.insert(1, (after + 200, "btn 9"))
    if save_mode == "fx":
        mid.append((after + 350, "btn 8"))
    log, _, t0 = session(tmp_path, "effects-eight", [], [(100, "btn 9"), (160, "enc 2 4"), (450, "btn 12")]
                         + edits + mid + stop_round, end + 150, flash)
    expected = fx_values(log, t0, windows)
    if save_mode == "snapshot":
        assert re.search(r"ms  SAVE \d", log) and ("ALREADY SAVED" in log or "EVOLVE SAVE" in log), "(2.0.2) saved over the song, then nothing new to write"
    assert len(expected) == 32 and len({expected[(i, "FILTER")] for i in range(8)}) == 8
    reopen, reopened, end = fx_round(900)
    log2, _, t1 = session(tmp_path, "effects-eight-reboot", [], [(500, "btn 12")] + reopen, end + 50, flash)
    assert fx_values(log2, t1, reopened) == expected
    assert fx_values(log, t0, stop_windows) == expected


def test_streamed_song_remembers_each_parts_mix(tmp_path):
    flash = tmp_path / "long-mix.bin"
    notes = [Note(i * 48, 60 + i % 5, 36, 100) for i in range(3000)]
    piece = encode(Piece("streamed mix", 1200, 150000, [Channel("lead", notes), Channel("bass", notes)]), LONG_MAX)
    steps = [(40, "btn 12"), (250, "btn 2"), (350, "enc 2 -24"), (450, "enc 3 -10"),
             (550, "enc 0 1"), (650, "enc 2 -37"), (750, "enc 3 15"), (850, "enc 0 -1"),
             (950, "btn 9")]
    log, _, t0 = session(tmp_path, "streamed-mix-save", [piece], steps, 1150, flash)
    expected = [(76, "L10"), (63, "R15")]
    reopened = [(500, "btn 12"), (750, "btn 2"), (950, "enc 0 1")]
    log2, _, t1 = session(tmp_path, "streamed-mix-reboot", [], reopened, 1150, flash)
    for log_, start in ((log, t0 + 850), (log2, t1 + 750)):
        one = fx_page(log_, start, start + 99)[2]
        assert (one["VOLUME"], one["PAN"]) == expected[0]
    two = fx_page(log2, t1 + 950, t1 + 1100)[2]
    assert (two["VOLUME"], two["PAN"]) == expected[1]


def test_song_energy_swing_and_part_solo_survive_reboot(tmp_path):
    flash = tmp_path / "song-mix.bin"
    song_page = [(600 + i * 30, "btn 2") for i in range(5)]
    actions = [(100, "btn 12"), (230, "btndown 3"), (245, "keys 4"), (260, "keys 0"),
               (280, "btnup 3"), *song_page,
               (800, "enc 4 -31"), (850, "enc 5 43"), (950, "btn 9")]
    session(tmp_path, "mix-song-save", [held("mix-state", 2)], actions, 1150, flash)
    log, _, t = session(tmp_path, "mix-song-reboot", [], [(100, "btn 12"), *song_page], 1000, flash)
    from conftest import screen_raw
    assert any(t + 100 <= ms < t + 600 and s == "S" for ms, _, _, _, s in screen_raw(log))
    state = fx_page(log, t + 720)[2]
    assert (state["ENERGY"], state["SWING"]) == (-31, 43)


def test_89_6_auto_mix_on_a_composed_pop_and_cinema_by_role_and_style_no_clip(tmp_path, gen_host):
    """NEW SONG with 8 parts, PLAY composes POP: each channel's MIX and EFFECTS pages show AUTO-MIX for its role (the
    pan, volume, SPACE, ECHO, WIDTH, BASS, TREBLE table); CINEMA the same with more SPACE; neither clips (no sample at
    full scale); gen_host "fm1" writes the same volume / pan, and its notes are byte for byte the piece without
    AUTO-MIX (only the channel records' volume / pan and the CRC differ)"""
    for style, sel, extra in (("POP", 0, 0), ("CINEMA", 11, 20)):
        steps = [(0, f"btn {BTN['SAVE']}"), (50, f"enc {ENC['SELECT']} {sel}"), (100, f"enc {ENC['KNOB1']} 4"), (300, f"btn {BTN['PLAY']}"),
                 (3000, f"btn {BTN['FX']}")]
        for ch in range(8):
            steps += [(3050 + 100 * ch, f"btn {BTN['FX']}"), (3080 + 100 * ch, f"btn {BTN['FX']}"), (3090 + 100 * ch, f"btn {BTN['FX']}"), (3093 + 100 * ch, f"btn {BTN['FX']}"),
                      (3096 + 100 * ch, f"btn {BTN['FX']}"),   # (US-101: five pages)
                      (3099 + 100 * ch, f"enc {ENC['SELECT']} 1")]
        log, t0 = run(tmp_path, f"mix6{style}", steps, 9000)
        seen = 0
        for ch in range(8):
            head, _, v = fx_page(log, t0 + 3000 + 100 * ch, t0 + 3098 + 100 * ch)
            role = head.split()[-1]
            if role not in AUTO:
                continue
            vol, pan, sp, ec, wd, bs, tr = AUTO[role]
            if role not in ("DRUMS", "BASS"):
                sp, ec = sp + extra, ec + (8 if ec and extra else 0)
            elif extra:
                sp += 8
            assert (v["VOLUME"], v["PAN"], v["SPACE"], v["ECHO"], v["WIDTH"], v["BASS"], v["TREBLE"]) == (vol, pan, sp, ec, wd, bs, tr), (style, head, v)
            seen += 1
        assert seen >= 6, seen
        f = wav_frames(APP / f"build/host/mix6{style}.wav")
        assert max(abs(x) for x in f) < 32767 and sum(abs(x) > 3000 for x in f) > 1000, style   # heard, never at full scale
    exe = Path(gen_host).parent / "gen_host_nomix"
    r = subprocess.run(["cc", "-O2", "-Wall", "-Werror", "-Wno-unused-function", "-DFEEL_NO_MIX", "-Ifirmware/src", "-Ifirmware/gen",
                        "-o", str(exe), "tests/gen_host.c"], cwd=APP, capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    for style in (0, 11, 3, 12):
        a, b = tmp_path / "a.f1p", tmp_path / "b.f1p"
        for exe_, out in ((gen_host, a), (str(exe), b)):
            subprocess.run([exe_, str(style), "0", "2", "110", "16", "5,4,2,0,3,7,1,6", "891", "M", str(out), "fm1"], check=True, capture_output=True)
        pa, pb = decode(a.read_bytes()), decode(b.read_bytes())
        assert [(c.role, c.notes, c.sound) for c in pa.channels] == [(c.role, c.notes, c.sound) for c in pb.channels], "notes unchanged"
        assert all((c.vol, c.pan) == (100, 64) for c in pb.channels)
        want = {"lead": (100, 64), "counter": (88, 89), "chords": (86, 45), "pad": (78, 64), "bass": (100, 64), "drums": (100, 64),
                "percussion": (88, 38), "arp": (84, 77)}
        assert all((c.vol, c.pan) == want[c.role] for c in pa.channels), [(c.role, c.vol, c.pan) for c in pa.channels]
        x, y = bytearray(a.read_bytes()), bytearray(b.read_bytes())
        for i in range(x[5]):
            x[48 + 16 * i + 2:48 + 16 * i + 4] = y[48 + 16 * i + 2:48 + 16 * i + 4]
        assert x[:-4] == y[:-4], "only volume / pan (and the CRC) differ"


def test_89_8_hostile_knobs_spun_on_every_page_and_channel_a_one_channel_piece(tmp_path):
    """8 channels playing: every knob of every page turned +-127 every 5 ms on each channel, FX and SELECT between:
    no fault (a sanitized build), every value shown within its range; a 1-channel piece: SELECT stays on channel 1,
    all three pages open"""
    steps, t = [(50, f"btn {BTN['PLAY']}"), (200, f"btn {BTN['FX']}")], 210
    for ch in range(8):
        for page in range(4):                   # (US-91: SONG the 4th)
            for k in range(4):
                for d in (127, -127, 127, 60):
                    steps.append((t, f"enc {ENC['KNOB' + str(k + 1)]} {d}"))
                    t += 5
            steps.append((t, f"btn {BTN['FX']}"))
            t += 5
        steps.append((t, f"enc {ENC['SELECT']} 1"))
        t += 5
    from test_ui import piece
    log, wav, t0 = session(tmp_path, "mix8", [piece("all8")], steps + [(t + 100, f"btn {BTN['SAVE']}")], t + 1500)
    for m in re.finditer(r"SCREEN 122 \d+ [0-9A-F]{4} (\S+)$", log, re.M):
        x = m[1]
        assert x in ("C", "-") or re.fullmatch(r"[LR]([1-9]|[1-4]\d|50)", x) or (x.lstrip("+-").isdigit() and -50 <= int(x) <= 127), x
    log1, _, t1 = session(tmp_path, "mix8b", [held("one", 1)], [(50, f"btn {BTN['PLAY']}"), (200, f"btn {BTN['FX']}"),
                          (300, f"enc {ENC['SELECT']} 3"), (400, f"btn {BTN['FX']}"), (500, f"btn {BTN['FX']}"), (600, f"btn {BTN['FX']}"),
                          (700, f"btn {BTN['FX']}"), (750, f"btn {BTN['FX']}")], 1000)   # (US-101: ADSR, SONG, then MIX)
    assert fx_page(log1, t1 + 300, t1 + 399)[:2] == ("FX 1 LEAD", "MIX")
    assert [fx_page(log1, t1 + a, t1 + a + 49)[1] for a in (400, 500, 600, 750)] == ["EFFECTS", "FILTER", "ADSR", "MIX"]


def test_89_10_each_page_header_knob_names_values_and_footer_as_drawn(tmp_path):
    """FX on an 8-channel piece, FX FX FX: each page's header `MIX · 1 LEAD` / `EFFECTS · 1 LEAD` / `FILTER · 1 LEAD`
    with `1/3`..`3/3`, its knob names above amber values and `KNOB1`.. under them (FILTER: 2), the footer
    `KEYS PLAY · FX PAGE · SEL PART` in white on every page; SELECT: `MIX · 2 BASS`"""
    from test_ui import piece
    steps = [(50, f"btn {BTN['PLAY']}"), (200, f"btn {BTN['FX']}"), (300, f"btn {BTN['FX']}"), (400, f"btn {BTN['FX']}"),
             (500, f"btn {BTN['FX']}"), (600, f"btn {BTN['FX']}"), (700, f"btn {BTN['FX']}"),
             (800, f"enc {ENC['SELECT']} 1")]   # (US-91: SONG; US-101: ADSR 4th, SONG 5th)
    log, _, t = session(tmp_path, "mix10", [piece("all8")], steps, 1000)
    rows = [(int(m[1]), int(m[2]), int(m[3]), int(m[4], 16), m[5])
            for m in re.finditer(r"^ *(\d+) ms  SCREEN (\d+) (\d+) ([0-9A-F]{4}) ?(.*)$", log, re.M)]
    want = [("MIX", "1/5", ["VOLUME", "PAN", "BASS", "TREBLE"]), ("EFFECTS", "2/5", ["SPACE", "ECHO", "WIDTH", "DRIVE"]),
            ("FILTER", "3/5", ["CUTOFF", "RESONANCE"]), ("ADSR", "4/5", ["ATTACK", "DECAY", "SUSTAIN", "RELEASE"]), None,
            ("MIX", "1/5", ["VOLUME", "PAN", "BASS", "TREBLE"])]
    song = [r for r in rows if t + 600 <= r[0] <= t + 699]
    assert "SONG" in [x for *_, x in song] and "5/5" in [x for *_, x in song], "(US-91) the 5th page (US-101): SONG"
    assert [x for ms, y, xx, c, x in song if y == UI.FX_LAB][-4:] == ["DENSITY", "CHORDS", "ENERGY", "SWING"]
    assert [x for ms, y, xx, c, x in song if y == UI.FOOT][-1] == "FX NEXT PAGE \u00b7 PRESETS GROOVE"
    for i, w in enumerate(want):
        if not w:
            continue
        page, right, names = w
        a, b = t + 200 + 100 * i, t + 299 + 100 * i
        txt = [r for r in rows if a <= r[0] <= b]
        heads = [x for ms, y, xx, c, x in txt if x.startswith(page + " ·")]
        assert heads and heads[-1] == f"{page} · 1 LEAD", (page, heads)
        assert right in [x for *_, x in txt]
        lab = [x for ms, y, xx, c, x in txt if y == UI.FX_LAB][-len(names):]
        assert lab == names, (page, lab)
        val = [c for ms, y, xx, c, x in txt if y == UI.FX_VAL][-len(names):]
        assert len(val) == len(names) and all(c == UI.ACC for c in val), (page, val)
        kn = [x for ms, y, xx, c, x in txt if y == UI.FX_KNOB][-len(names):]
        assert kn == [f"KNOB{k + 1}" for k in range(len(names))], (page, kn)
        foot = [(x, c) for ms, y, xx, c, x in txt if y == UI.FOOT]
        assert foot and foot[-1][0] == "KEYS PLAY · FX PAGE · SEL PART" and foot[-1][1] == UI.TXT, (page, foot)      # (C_TXT: near-white)
    sel = [x for ms, y, xx, c, x in rows if t + 800 <= ms and x.startswith("MIX ·")]
    assert sel and sel[-1] == "MIX · 2 BASS", sel
