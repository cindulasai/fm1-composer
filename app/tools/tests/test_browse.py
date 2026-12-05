"""US-72: the sound browser by category on the FM-1 (host mode). PLAYER: ALGORITHM turns the selected channel's
category (KEYS PADS BASS LEADS BELLS STRINGS VOICES DRONES FX, round; a drums channel stays in DRUMS, the 35 kits), landing
on the sound used there last (else its first); PRESETS walks the sounds in it. Each turn shows `PADS 3/6` (amber) over
the sound's name (white, large) where the knob bar and the footer are, 1.5 s; the footer then says `PADS 3/6  WIND`.
A REC pass (its count-in too): ALGORITHM is REC's grid; KEYS on, the category (US-94). The table and the walk: tests/synth_test.c (72.1-72.3)."""
import re, shutil, subprocess, sys
from conftest import APP, UI, run_host, screen_raw, wav_frames
from test_ui import push, script, at, library_with, piece, shot
from test_link import host_bin  # noqa: F401  (the fixture: xfer.c + lib.c on this computer)
from test_cli import fm1c

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Piece, Channel, Note, encode, decode  # noqa: E402

BTN = {"GLO": 7, "SAVE": 9, "ARP": 10, "PLAY": 12, "REC": 13}
ENC = {"SELECT": 0, "ALGORITHM": 1, "KNOB1": 2, "PRESETS": 6}
BR_CAT, BR_SND = 191, 211                       # ui.c ui_player's browser card: UI_KB_Y + 3, + 23
ORDER = ["KEYS", "PADS", "BASS", "LEADS", "BELLS", "STRINGS", "VOICES", "DRONES", "FX"]   # ALGORITHM's round (DRUMS: kits)


def cats(tmp_path):
    """[(category, sound name)] by id, as the firmware has them (render_piece --cats)"""
    exe = tmp_path / "render_cats"
    subprocess.run(["cc", "-O1", "-Wno-unused-function", f"-I{APP}/firmware/src", f"-I{APP}/engines", "-o", str(exe),
                    str(APP / "tests/render_piece.c"), "-lm"], check=True)
    out = subprocess.run([str(exe), "--cats"], capture_output=True, text=True, check=True).stdout.splitlines()
    return [tuple(l.split("\t")) for l in out]


def members(cs):
    """{category: [ids in PRESETS order]}"""
    out = {}
    for i, (c, _) in enumerate(cs):
        out.setdefault(c, []).append(i)
    return out


def browse(cs, mem, here, target):
    """the turns that take a pitched channel from sound here to target, as the firmware walks (mem: the channel's last
    sound in each category, updated): [("ALGORITHM", d), ("PRESETS", d)]"""
    m, c0, c1, out = members(cs), cs[here][0], cs[target][0], []
    if c0 != c1:
        mem[c0] = here
        out.append(("ALGORITHM", (ORDER.index(c1) - ORDER.index(c0)) % len(ORDER)))
        here = mem.get(c1, m[c1][0])
    d = m[c1].index(target) - m[c1].index(here)
    return out + ([("PRESETS", d)] if d else [])


def cards(log, a=0, b=10 ** 9):
    """the browser cards drawn in [a, b]: [(ms, "PADS 3/6", its colour, "SOFT PAD", its colour)]"""
    raw = [(ms, y, c, t) for ms, y, x, c, t in screen_raw(log) if a <= ms <= b and y in (BR_CAT, BR_SND)]
    out = []
    for i, (ms, y, c, t) in enumerate(raw):
        if y == BR_CAT and i + 1 < len(raw) and raw[i + 1][1] == BR_SND:
            out.append((ms, t, c, raw[i + 1][3], raw[i + 1][2]))
    return out


NUM = re.compile(r"  #\d+$")                    # (US-85) the card's sound number, held by test_85_*


def shown(log, a=0, b=10 ** 9):
    return [(NUM.sub("", cat), name) for _, cat, _, name, _ in cards(log, a, b)]


def foot(log, a, b=10 ** 9):
    return [re.sub(r"  #\d+  ", "  ", t) for y, t in at(log, a, b) if y == UI.FOOT]


def test_72_4_algorithm_turns_the_category_presets_the_sound_in_it_back_lands_where_it_was(tmp_path):
    steps = [(50, f"btn {BTN['PLAY']}"), (200, f"enc {ENC['ALGORITHM']} 1"), (400, f"enc {ENC['PRESETS']} 2"),
             (600, f"enc {ENC['ALGORITHM']} -1"), (800, f"enc {ENC['ALGORITHM']} 1"), (850, "shot")]
    (log, wav), t = library_with(tmp_path, ["br4"], steps, 4000, name="br4")
    assert shown(log, t + 200, t + 260) == [("BELLS 1/39", "PLUCK")], cards(log, t + 200, t + 260)   # LEADS -> BELLS' first
    assert shown(log, t + 400, t + 460) == [("BELLS 3/39", "WIRE")]
    assert shown(log, t + 600, t + 660) == [("LEADS 1/19", "SAW LEAD")], "back: the lead's own sound"
    assert shown(log, t + 800, t + 860) == [("BELLS 3/39", "WIRE")], "and BELLS again: where it was left"
    assert all(cc == UI.ACC and nc == UI.TXT for _, _, cc, _, nc in cards(log)), "the category amber, the sound white"
    assert (UI.strip(0), "WIRE") in at(log, t + 800, t + 900)                 # the strip follows
    assert not cards(log, t + 3400) and ("BELLS 3/39  WIRE") in foot(log, t + 3300), "2.5 s (US-85), then the knob bar again"
    assert (192, "PART 1") in at(log, t + 3300) and (192, "PART 1") not in at(log, t + 810, t + 3200)
    assert not [x for y, x in at(log, t) if x.endswith("..")], "nothing cut short"
    img = shot("br4", t + 850)
    px = [img.getpixel((x, y)) for x in range(240) for y in range(190, 240)]
    assert any(r > 200 and 140 < g < 200 and b < 80 for r, g, b in px), "amber on the card"
    assert any(min(p) > 200 for p in px), "white on the card"
    (ref, rwav), _ = library_with(tmp_path, ["br4"], steps[:1], 3000, name="br4ref")
    a, b = wav_frames(rwav), wav_frames(wav)
    turn = int((t + 200) / 1000 * 44100) * 2
    assert a[:turn - 2000] == b[:turn - 2000] and a[turn + 4000:turn + 80000] != b[turn + 4000:turn + 80000], "heard at once"


def test_72_5_algorithm_wraps_round_the_nine_presets_runs_on_into_the_next(tmp_path):
    """(US-97 replaces 72.5's PRESETS half: PRESETS no longer wraps inside a category, it runs on into the next)"""
    steps = [(50, f"btn {BTN['PLAY']}"), (200, f"enc {ENC['ALGORITHM']} 6"), (400, f"enc {ENC['PRESETS']} -1"),
             (600, f"enc {ENC['ALGORITHM']} -1"), (800, f"enc {ENC['ALGORITHM']} 1"), (1000, f"enc {ENC['ALGORITHM']} 9"),
             (1200, f"enc {ENC['PRESETS']} 21")]
    (log, _), t = library_with(tmp_path, ["br5"], steps, 1500, name="br5")
    assert shown(log, t + 200, t + 260) == [("KEYS 1/21", "SINE KEY")], "LEADS + 6: past DRONES and FX, round to KEYS (US-93: nine)"
    assert shown(log, t + 400, t + 460) == [("FX 10/10", "OCEAN")], "KEYS' first - 1: FX's last (US-97)"
    assert shown(log, t + 600, t + 660) == [("DRONES 1/12", "RAW DRONE")], "FX - 1: DRONES"
    assert shown(log, t + 800, t + 860) == [("FX 10/10", "OCEAN")], "back to FX: the sound last used there"
    assert shown(log, t + 1000, t + 1060) == [("FX 10/10", "OCEAN")], "a whole round (9): FX again"
    assert shown(log, t + 1200, t + 1260) == [("KEYS 21/21", "FELT PNO")], "21 on from FX's last: KEYS' first, then 20 more"
    assert not [c for c, _ in shown(log, t) if c.startswith("DRUMS")], "a pitched channel never reaches the kits"


def test_97_2_presets_alone_reaches_any_sound_on_a_new_part(tmp_path):
    """US-97: `+ NEW PART`, PRESETS on: SOFT PAD's PADS, then on into BASS, LEADS, ... with no ALGORITHM; back past
    KEYS' first: FX's last. Every name shown is the catalog's in ALGORITHM's order"""
    cs = cats(tmp_path)
    m = members(cs)
    walk = [sid for c in ORDER for sid in m[c]]
    start = walk.index([i for i, (c, n) in enumerate(cs) if n == "SOFT PAD"][0])
    lines = ["200 btn 9", "600 btn 12", "3000 enc 0 4", f"3500 enc {ENC['PRESETS']} 1"]
    clicks = [1, 5, 20, 40, -100, 1]
    at_ms, k = 3500, start + 1
    want = [(3500, cs[walk[k % len(walk)]])]
    for d in clicks[1:]:
        at_ms += 300
        lines.append(f"{at_ms} enc {ENC['PRESETS']} {d}")
        k += d
        want.append((at_ms, cs[walk[k % len(walk)]]))
    log, _ = run_host(script(tmp_path, "np97", lines, at_ms + 400))
    for ms, (c, n) in want:
        got = shown(log, ms, ms + 100)
        assert got and got[-1][1] == n and got[-1][0].startswith(c + " "), (ms, c, n, got)
    assert len({c for _, (c, _) in want}) >= 4, "PRESETS alone crossed categories"


def test_72_6_a_drums_channel_stays_in_drums_presets_walks_the_35_kits(tmp_path):
    cs = cats(tmp_path)
    kits = [n for c, n in cs if c == "DRUMS"]
    steps = [(50, f"btn {BTN['PLAY']}"), (100, f"enc {ENC['KNOB1']} 2"), (200, f"enc {ENC['ALGORITHM']} 3"),
             (400, f"enc {ENC['ALGORITHM']} -1"), (600, f"enc {ENC['PRESETS']} -1"), (800, f"enc {ENC['PRESETS']} 1")]
    (log, _), t = library_with(tmp_path, ["br6"], steps, 1100, name="br6")
    assert shown(log, t + 200, t + 260) == [("DRUMS 1/35", "STD KIT")], "ALGORITHM: still DRUMS, the kit kept"
    assert shown(log, t + 400, t + 460) == [("DRUMS 1/35", "STD KIT")]
    assert shown(log, t + 600, t + 660) == [("DRUMS 35/35", kits[-1])], "the first kit - 1: the last"
    assert shown(log, t + 800, t + 860) == [("DRUMS 1/35", "STD KIT")]
    strip = {x for y, x in at(log, t + 100) if y == UI.strip(2)} - {"", "DRUMS"}
    assert strip <= set(kits), strip


def test_72_7_a_role_default_sound_255_browses_from_its_default_ids_kept_through_save_and_reboot(tmp_path, host_bin):  # noqa: F811
    notes = [Note(i * 96, 55 + i % 5, 80, 100) for i in range(16)]
    data = encode(Piece("ids", 1200, 4 * 384, [Channel("pad", notes, sound=255), Channel("chords", notes, sound=117)]))
    flash = str(tmp_path / "flash.bin")
    lines, t = push(100, data)
    steps = [(50, f"btn {BTN['PLAY']}"), (150, f"btn {BTN['PLAY']}"), (200, f"enc {ENC['PRESETS']} 1"),
             (400, f"enc {ENC['KNOB1']} 1"), (450, f"enc {ENC['PRESETS']} 1"), (700, f"btn {BTN['SAVE']}")]
    log, _ = run_host(script(tmp_path, "br7", lines + [f"{t + ms} {w}" for ms, w in steps], t + 900), env={"HOST_FLASH": flash})
    assert shown(log, t + 200, t + 260) == [("PADS 2/18", "PWM STR")], "255: the pad's default (SOFT PAD, PADS 1/18), then on"
    assert shown(log, t + 450, t + 510) == [("PADS 7/18", "SUNSET PAD")], "117 (GLASS PAD, PADS 6/18), then on (US-73: was its last)"
    assert "SAVED" in foot(log, t + 700)
    log2, _ = run_host(script(tmp_path, "br7b", [f"100 btn {BTN['PLAY']}", f"300 enc {ENC['PRESETS']} 1"], 600),
                       env={"HOST_FLASH": flash})
    back = at(log2, 100, 299)
    assert (UI.strip(0), "PWM STR") in back and (UI.strip(1), "SUNSET PAD") in back, "the choices come back by id"
    assert shown(log2, 300, 360) == [("PADS 3/18", "WIND")]
    fl = tmp_path / "xflash.bin"
    shutil.copy(flash, fl)
    port = f"exec:{host_bin} {fl}"
    pid = fm1c("list", "--port", port).stdout.split()[0].lstrip("#")
    assert fm1c("pull", pid, "-o", tmp_path / "back.f1p", "--port", port).returncode == 0
    raw = (tmp_path / "back.f1p").read_bytes()
    assert raw == data and [c.sound for c in decode(raw).channels] == [255, 117], "the piece as sent: no format change"


def test_72_8_hostile_recording_algorithm_is_the_grid_mashing_never_leaves_a_category(tmp_path):
    """(US-94, replaces 72.8's KEYS half) KEYS on: ALGORITHM is the category; in the count-in: REC's grid, the sound kept"""
    steps = [(50, f"btn {BTN['PLAY']}"), (100, f"btn {BTN['ARP']}"), (150, f"enc {ENC['ALGORITHM']} 1"),
             (300, f"btn {BTN['REC']}"), (400, f"enc {ENC['ALGORITHM']} 1"), (450, f"enc {ENC['ALGORITHM']} -1"),
             (500, f"btn {BTN['REC']}"), (600, f"enc {ENC['ALGORITHM']} -1")]
    (log, _), t = library_with(tmp_path, ["br8"], steps, 900, name="br8")
    assert shown(log, t + 150, t + 210) == [("BELLS 1/39", "PLUCK")], "KEYS on: the category"
    assert "REC 1/8 OVERDUB" in foot(log, t + 400, t + 449) and "REC 1/16 OVERDUB" in foot(log, t + 450, t + 499), \
        "in the count-in: REC's grid"
    assert not cards(log, t + 300, t + 599), "no category turned in the pass"
    assert {x for ms, y, xx, c, x in screen_raw(log) if t + 300 <= ms < t + 600 and y == UI.strip(0) and xx == 96} <= {"PLUCK"}
    got = shown(log, t + 600, t + 660)
    assert got and got[-1][0].startswith("LEADS ") and got[-1][1] == "SAW LEAD", "the pass over: the category again"


def test_94_1_a_part_just_added_picks_a_drone_with_the_keys_still_on_it(tmp_path):
    """US-94: a song composed (4 parts), SELECT to `+ NEW PART`, a key: part 5 (PAD, SOFT PAD), KEYS on it; ALGORITHM
    6 on: DRONES (not REC's grid); PRESETS 2 on: DIRT DRONE; the keys play it on part 5, heard"""
    lines = ["200 btn 9", "600 btn 12", "3000 enc 0 4", "3500 keys 0x80", "3800 keys 0",
             f"4000 enc {ENC['ALGORITHM']} {ORDER.index('DRONES') - ORDER.index('PADS')}", f"4300 enc {ENC['PRESETS']} 2",
             "4600 keys 0x80", "5600 keys 0"]
    log, wav = run_host(script(tmp_path, "nd94", lines, 6000))
    assert (UI.FOOT, "PART 5 PAD ADDED \u00b7 KEYS PLAY IT") in at(log, 3500, 3700)
    assert shown(log, 4000, 4060) == [("DRONES 1/12", "RAW DRONE")], "KEYS on: ALGORITHM is the category"
    assert not [x for x in foot(log, 4000, 4299) if x.startswith("REC ")], "not REC's grid"
    assert shown(log, 4300, 4360) == [("DRONES 3/12", "DIRT DRONE")]
    assert re.search(r"^ *46\d\d ms  KEY ON 4 60$", log, re.M), "the keys still play part 5"
    f = wav_frames(wav)
    x = f[int(5.0 * 44100) * 2:int(5.6 * 44100) * 2]
    assert max(abs(v) for v in x) > 250, "heard"


    cs = cats(tmp_path)
    m = members(cs)
    roles = ["lead", "bass", "drums", "pad", "chords", "counter", "arp", "fx"]
    steps, here, rounds = [(50, f"btn {BTN['PLAY']}")], 0, []
    for k in range(24):                                          # each round: a channel, a category turn, a sound turn
        ch, da, dp = (k * 5) % 8, (-1) ** k * (k % 11 + 1), (-1) ** (k // 2) * (k * 7 % 40)
        ms = 200 + 150 * k
        steps += [(ms, f"enc {ENC['KNOB1']} {ch - here}"), (ms + 20, f"enc {ENC['ALGORITHM']} {da}")]
        steps += [(ms + 40, f"enc {ENC['PRESETS']} {dp}")] if dp else []
        rounds.append((ms, ch))
        here = ch
    (log, _), t = library_with(tmp_path, ["br8m"], steps, 200 + 150 * 24 + 200, name="br8m")
    for ms, ch in rounds:
        got = cards(log, t + ms, t + ms + 149)
        assert got, (ms, ch)
        for _, cat, _, name, _ in got:
            c, i, n = re.fullmatch(r"(\w+) (\d+)/(\d+)  #\d+", cat).groups()
            assert int(n) == len(m[c]) and 1 <= int(i) <= int(n) and cs[m[c][int(i) - 1]][1] == name, (ms, cat, name)
            assert (c == "DRUMS") == (roles[ch] == "drums"), (ms, ch, cat)
    assert "ERROR" not in log and not [x for y, x in at(log, t) if x.endswith("..")]


def test_72_9_every_sound_is_shown_whole_with_its_place(tmp_path):   # (US-73: 175; US-75: 187; US-80: 192; US-93: 204 now)
    cs = cats(tmp_path)
    m = members(cs)
    steps, want, ms = [(50, f"btn {BTN['PLAY']}")], [], 200
    for c in ORDER[ORDER.index("BELLS"):] + ORDER[:ORDER.index("BELLS")]:   # the lead (LEADS) turned on: BELLS first
        steps.append((ms, f"enc {ENC['ALGORITHM']} 1"))
        want.append((f"{c} 1/{len(m[c])}", cs[m[c][0]][1]))
        for i in range(1, len(m[c])):
            ms += 40
            steps.append((ms, f"enc {ENC['PRESETS']} 1"))
            want.append((f"{c} {i + 1}/{len(m[c])}", cs[m[c][i]][1]))
        ms += 40
    steps.append((ms, f"enc {ENC['KNOB1']} 2"))                 # channel 3: DRUMS
    for i in range(1, 36):
        ms += 40
        steps.append((ms, f"enc {ENC['PRESETS']} 1"))
        want.append((f"DRUMS {i % 35 + 1}/35", cs[m['DRUMS'][i % 35]][1]))
    (log, _), t = library_with(tmp_path, ["br9"], steps, ms + 300, name="br9")
    got = shown(log, t + 200)
    got = [g for k, g in enumerate(got) if k == 0 or g != got[k - 1]]
    drums_first = got.index(("DRUMS 1/35", "STD KIT"))           # (KNOB1 shows the drums channel's own first)
    assert got[:drums_first] + got[drums_first + 1:] == want, [g for g in got if g not in want][:5]
    assert {n for _, n in got} == {n for _, n in cs} and len(want) == len(cs) == 204
    assert not [x for y, x in at(log, t) if x.endswith("..")], "every name whole"


def test_96_1_presets_or_algorithm_on_the_new_part_row_adds_it_and_changes_it_never_the_part_above(tmp_path):
    """US-96: a song composed (4 parts; part 4 CHORDS on PIANO), SELECT to `+ NEW PART`: PRESETS 1 on adds part 5 (PAD)
    on the next pad after SOFT PAD; in a second run ALGORITHM 6 on adds it on DRONES' RAW DRONE. Part 4 keeps PIANO"""
    from test_evolve_hand import sounds
    part4_y = 118                                            # (part 4's row in EVOLVE's PLAYER)
    pads = [n for c, n in cats(tmp_path) if c == "PADS"]
    for knob, d, want in (("PRESETS", 1, ("PADS 2/18", pads[(pads.index("SOFT PAD") + 1) % len(pads)])),
                          ("ALGORITHM", ORDER.index("DRONES") - ORDER.index("PADS"), ("DRONES 1/12", "RAW DRONE"))):
        lines = ["200 btn 9", "600 btn 12", "3000 enc 0 4", f"3500 enc {ENC[knob]} {d}"]
        log, _ = run_host(script(tmp_path, f"np96{knob}", lines, 4300))
        raw = [(y, x, t) for ms, y, x, c, t in screen_raw(log) if ms >= 3500]
        assert [t for y, x, t in raw if x == 16 and t == "5"], (knob, "part 5 added")
        assert shown(log, 3500, 3600)[-1] == want, (knob, shown(log, 3500, 3600))
        assert [t for y, x, t in raw if x == 96 and t == want[1]], (knob, "part 5's strip")
        p4 = [t for y, x, t in raw if x == 96 and y == part4_y]
        assert set(p4) <= {"PIANO"} and "PIANO" in sounds(log, 600, 3000), (knob, "part 4 keeps PIANO", p4)
