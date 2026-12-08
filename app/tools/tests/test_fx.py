"""US-18: the effects on the device, through host mode: the FX screen, each role's starting effects, saving them
with the piece, and what was saved before (v4) or saved wrong."""
from pathlib import Path
from conftest import UI, run_host, screen, screen_full, screen_raw
from test_ui import push, script, piece, at, library_with
from conftest import wav_frames

BTN = {"FX": 2, "SEL": 3, "HOME": 8, "SAVE": 9, "PLAY": 12, "LFO": 5}
ENC = {"SELECT": 0, "KNOB1": 2, "KNOB2": 3, "KNOB3": 4, "KNOB4": 5, "PRESETS": 6}
ROWS = ["REVERB", "DELAY", "CHORUS", "FILTER", "RESO", "DRIVE"]          # (v4's names; US-89's pages name them anew)
ALIAS = {"SPACE": "REVERB", "ECHO": "DELAY", "WIDTH": "CHORUS", "CUTOFF": "FILTER", "RESONANCE": "RESO"}
BLOB = 4088                                    # host.c: a blob's place in HOST_FLASH (used, length, data)


def fx_page(log, ms0, ms1=10 ** 9):
    """(US-89) the FX pages drawn between ms0 and ms1: (header as v4 named it "FX 1 LEAD", the page last shown "MIX" /
    "EFFECTS" / "FILTER", {knob: value} as last drawn on any page, by v4's names (REVERB ..) and the pages' (SPACE ..,
    VOLUME, PAN, BASS, TREBLE); numbers as ints)"""
    head, page, lab, vals = None, None, {}, {}
    for ms, y, x, _, txt in screen_raw(log):
        if not ms0 <= ms <= ms1:
            continue
        if y in (UI.TITLE, UI.RIGHT) and 13 < x < 150 and "\u00b7" in txt:   # (a long title in UI_S, at y 7)
            page, rest = [t.strip() for t in txt.split("\u00b7", 1)]
            head = "FX " + rest
        elif y == UI.FX_LAB:
            lab[x] = txt
        elif y == UI.FX_VAL:                   # (US-107: a label centred over its whole cell; the value at the cell's x + 2)
            cell = [lx for lx in lab if x - 3 <= lx < x + 56]
            if not cell:
                continue
            name = lab[min(cell)]
            v = int(txt) if txt.lstrip("+-").isdigit() else txt
            vals[name] = v
            if name in ALIAS:
                vals[ALIAS[name]] = v
    return head, page, vals


def blob1(flash):
    data = Path(flash).read_bytes()
    return len(data) - 9 * BLOB + 2 * BLOB      # (the library, the settings, blob 0, then blob 1)


def test_18_6_fx_screen_rows_knobs_home_save_reboot(tmp_path):
    """(US-89: the pages) FX opens MIX, FX again EFFECTS: KNOB2 is ECHO (v4's DELAY), heard at once; SELECT the channel;
    HOME back to PLAYER; SAVE keeps it, a power cycle brings it back"""
    flash = str(tmp_path / "flash.bin")
    keys = [(50, f"btn {BTN['PLAY']}"), (300, f"btn {BTN['FX']}"), (400, f"btn {BTN['FX']}"),
            (500, f"enc {ENC['KNOB2']} 30"), (600, f"enc {ENC['SELECT']} 1"), (700, f"enc {ENC['SELECT']} -1"),
            (800, f"btn {BTN['HOME']}"), (900, f"btn {BTN['PLAY']}"), (1000, f"btn {BTN['SAVE']}")]
    (log, wav), t = library_with(tmp_path, ["wet"], keys, 1800, name="fx1", env={"HOST_FLASH": flash})
    head, page, v = fx_page(log, t + 300, t + 399)
    assert head == "FX 1 LEAD" and page == "MIX" and set(v) == {"VOLUME", "PAN", "BASS", "TREBLE"}
    head, page, v = fx_page(log, t + 400, t + 499)
    assert page == "EFFECTS" and v["DRIVE"] == 0 and v["SPACE"] > 0
    after = fx_page(log, t + 500, t + 599)[2]["DELAY"]
    assert after == v["DELAY"] + 30
    assert fx_page(log, t + 600, t + 699)[:2] == ("FX 2 BASS", "EFFECTS"), "SELECT: the channel, the page kept"
    assert fx_page(log, t + 700, t + 799)[0] == "FX 1 LEAD"
    s = at(log, t + 800, t + 899)
    assert "LEAD" in [t for y, t in s] and "1" in [t for y, t in s], "HOME: back to PLAYER"
    assert (UI.FOOT, "SAVED") in at(log, t + 1000) and "blob 1 saved" in log
    (log0, wav0), _ = library_with(tmp_path, ["wet"], keys[:4], 1800, name="fx0")
    a, b = wav_frames(wav0), wav_frames(wav)
    turn = int((t + 500) / 1000 * 44100) * 2
    assert a[:turn - 2000] == b[:turn - 2000] and a[turn + 2000:turn + 44100] != b[turn + 2000:turn + 44100], "heard"
    log2, _ = run_host(script(tmp_path, "fx2", [f"100 btn {BTN['PLAY']}", f"400 btn {BTN['FX']}", f"500 btn {BTN['FX']}"], 900),
                       env={"HOST_FLASH": flash})
    assert fx_page(log2, 500)[2]["DELAY"] == after, "the saved effects come back after a power cycle"


def test_18_7_each_role_starts_with_its_effects(tmp_path):
    keys = [(50, f"btn {BTN['PLAY']}"), (290, f"btn {BTN['FX']}")]               # (US-89) each channel: all three pages
    for k in range(5):
        keys += [(300 + 100 * k + d, f"btn {BTN['FX']}") for d in (10, 20, 30, 40, 50)] + [(370 + 100 * k, f"enc {ENC['SELECT']} 1")]
    (log, _), t = library_with(tmp_path, ["roles"], keys, 1200)
    want = {"FX 1 LEAD": None, "FX 2 BASS": 0, "FX 3 DRUMS": 0, "FX 4 PAD": None, "FX 5 CHORDS": None}
    for k, name in enumerate(want):
        head, _, v = fx_page(log, t + 300 + 100 * k, t + 369 + 100 * k)
        assert head == name
        assert v["FILTER"] == 127 and v["BASS"] == 0 and v["TREBLE"] == 0 and v["VOLUME"] == 100 and v["PAN"] == "C"
        assert v["FILTER"] == 127 and v["DRIVE"] == 0 and v["RESO"] == 0
        if want[name] == 0:
            assert v["REVERB"] == 0, name
        else:
            assert v["REVERB"] > 0, name


def test_18_8_v4_prefs_crafted_values_and_mashing(tmp_path):
    flash = str(tmp_path / "flash.bin")
    keys = [(50, f"btn {BTN['PLAY']}"), (600, f"enc {ENC['KNOB1']} 1"), (650, f"enc {ENC['PRESETS']} 5"),
            (800, "keys 0x10"), (850, "keys 0x0"), (900, f"btn {BTN['PLAY']}"), (1000, f"btn {BTN['SAVE']}")]
    (log, _), t = library_with(tmp_path, ["old"], keys, 1500, name="v4a", env={"HOST_FLASH": flash})
    chosen = [txt for y, txt in at(log, t + 650, t + 899) if y == 211 and txt][-1]   # (US-109: the card says the sound)
    data = bytearray(Path(flash).read_bytes())
    b1 = blob1(flash)
    assert data[b1] == 1, "the effects were saved in blob 1"
    data[b1] = 0                                   # as v4 left it: no blob 1
    Path(flash).write_bytes(data)
    s = [f"100 btn {BTN['PLAY']}", f"500 btn {BTN['FX']}", f"550 btn {BTN['FX']}", f"600 btn {BTN['FX']}"]   # (US-89: every page)
    log2, _ = run_host(script(tmp_path, "v4b", s, 900), env={"HOST_FLASH": flash})
    p = at(log2, 100, 499)
    third = [y for y, t in p if t in ("LEAD", "BASS", "DRUMS", "PAD", "CHORDS", "COUNTER", "FX", "ARP") and y < UI.PROGRESS_Y]
    assert len(third) > 2 and any(t == "MUTED" and abs(y - third[2]) <= 4 for y, t in p), "v4's mute is kept (part 3's lane)"
    ls, _ = run_host(script(tmp_path, "v4s", [f"100 btn {BTN['PLAY']}", f"300 btn {BTN['FX']}", f"400 enc {ENC['SELECT']} 1"], 600),
                     env={"HOST_FLASH": flash})
    assert [t for y, t in at(ls, 400, 599) if y == UI.FX_SOUND and t][-1:] == [chosen], "v4's sound is kept (on FX)"
    head, _, v = fx_page(log2, 500)
    assert head == "FX 1 LEAD" and v["REVERB"] > 0 and v["FILTER"] == 127, "no saved effects: the role's"
    run_host(script(tmp_path, "v4c", [f"100 btn {BTN['PLAY']}", f"300 btn {BTN['PLAY']}", f"400 btn {BTN['SAVE']}"], 900),
             env={"HOST_FLASH": flash})
    data = bytearray(Path(flash).read_bytes())
    assert data[b1] == 1
    v0 = b1 + 4 + 8 + 6                            # (used, length; magic, stamp; the entry's id and stamp)
    # (US-89, FXP2) every effect of every channel at or past its range: the six's bits all set (RESO 15), BASS's five
    # bits 01111 (+15), TREBLE's 10000 (-16): read as 127 .. RESO 10, BASS +12, TREBLE -12
    data[v0:v0 + 48] = bytes([0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x7F] * 8)
    data[v0 + 48] = 0xFF
    Path(flash).write_bytes(data)
    log3, _ = run_host(script(tmp_path, "v4d", s, 900), env={"HOST_FLASH": flash})
    head, _, v = fx_page(log3, 500)
    v = {k: x for k, x in v.items() if k in ROWS + ["BASS", "TREBLE"]}
    assert head == "FX 1 LEAD" and v == {"REVERB": 127, "DELAY": 127, "CHORUS": 127, "FILTER": 127, "RESO": 10, "DRIVE": 127,
                                         "BASS": 12, "TREBLE": -12}, v
    lines, tt = push(100, piece("mash"))
    lines += [f"{tt + d} btn {BTN[b]}" for d, b in [(0, "PLAY"), (2, "FX"), (4, "SAVE"), (6, "FX"), (8, "SAVE"), (10, "FX"),
                                                     (12, "PLAY"), (14, "FX"), (16, "HOME"), (18, "FX"), (20, "HOME")]]
    lines[3:3] = [f"104 btn {BTN['FX']}", f"106 btn {BTN['SAVE']}"]       # (during the push, too)
    log4, _ = run_host(script(tmp_path, "mash", lines, tt + 600), env={"HOST_FLASH": str(tmp_path / "f2.bin")})
    last = [txt for ms, y, txt in screen(log4) if y == UI.FOOT]
    assert "LIBRARY" in log4 or any(txt == "FX" for _, _, txt in screen(log4))
    assert not [x for x in last if "FAILED" in x], last
