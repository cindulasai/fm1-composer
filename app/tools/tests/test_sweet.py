"""US-73: the SWEET pack, 37 more sounds (firmware/src/sweet.c: Skiff, JIANT, originals) at ids 138..174 (host mode).
The rows, their uniqueness, categories and renders: tests/sweet_test.c (73.1-73.5). Here: the PLAYER reaches and plays
each one (73.6), an old piece keeps its sounds (73.7), hostile ids and a drums part (73.8), the provenance (73.9)."""
import re, shutil, sys
from conftest import APP, UI, run_host
from test_ui import push, script, at
from test_link import host_bin  # noqa: F401  (the fixture: xfer.c + lib.c on this computer)
from test_cli import fm1c
from test_browse import BTN, ENC, cats, members, browse, shown, foot
from conftest import wav_frames

sys.path.insert(0, str(APP / "tools"))
from fm1c import sounds  # noqa: E402
from fm1c.piece import Piece, Channel, Note, encode, decode  # noqa: E402

FIRST, N = 138, 37
SAW_LEAD = 3


def lead_piece(name, n):
    """n long notes on the lead, one every 2 s (4 beats at 120 BPM), each held 1.98 s: a slow swell is heard too"""
    notes = [Note(k * 384, 60 + (k % 4) * 2, 380, 110) for k in range(n)]
    return encode(Piece(name, 1200, n * 384, [Channel("lead", notes)]))


def test_73_6_every_new_sound_reached_in_its_category_shown_whole_and_heard(tmp_path):
    cs = cats(tmp_path)
    m = members(cs)
    assert len(cs) == FIRST + N and [n for _, n in cs[FIRST:]] == list(sounds.NAMES[FIRST:])
    lines, t = push(100, lead_piece("sw6", N + 2))
    steps, turns, here, mem = [f"{t + 50} btn {BTN['PLAY']}"], [], SAW_LEAD, {}
    for k, sid in enumerate(range(FIRST, FIRST + N)):
        c, ms = cs[sid][0], 50 + 2000 * (k + 1) - 250             # (just before the lead's next note)
        steps += [f"{t + ms + 20 * j} enc {ENC[e]} {d}" for j, (e, d) in enumerate(browse(cs, mem, here, sid))]
        turns.append((ms, f"{c} {m[c].index(sid) + 1}/{len(m[c])}", cs[sid][1]))
        here = sid
    log, wav = run_host(script(tmp_path, "sw6", lines + steps, t + 50 + 2000 * (N + 1) + 200))
    f = wav_frames(wav)
    for ms, card, name in turns:
        got = shown(log, t + ms, t + ms + 100)
        assert got and got[-1] == (card, name), (card, name, got)
        assert (UI.strip(0), name) in at(log, t + ms, t + ms + 600), f"the strip shows {name}"
        x = f[int((t + ms + 550) / 1000 * 44100) * 2:int((t + ms + 2150) / 1000 * 44100) * 2]
        assert max(abs(v) for v in x) > 250, f"{name} heard"   # (DARK STRS swells over 4.9 s: ~450 by then)
    assert not [x for y, x in at(log, t) if x.endswith("..")], "every name whole"
    assert "ERROR" not in log


def test_73_7_an_old_piece_keeps_its_sounds_by_id_through_save_and_reboot(tmp_path, host_bin):  # noqa: F811
    old = [3, 5, 0, 117, 72, 87, 128, 137]                     # (v25 ids: SAW LEAD, SQR BASS, STD KIT, GLASS PAD ...)
    roles = ["lead", "bass", "drums", "pad", "chords", "counter", "arp", "fx"]
    notes = [Note(i * 96, 55 + i % 5, 80, 100) for i in range(16)]
    data = encode(Piece("old", 1200, 4 * 384, [Channel(r, notes, sound=s) for r, s in zip(roles, old)]))
    flash = str(tmp_path / "flash.bin")
    lines, t = push(100, data)
    steps = [(50, f"btn {BTN['PLAY']}"), (150, f"btn {BTN['PLAY']}"), (400, f"btn {BTN['SAVE']}")]
    log, _ = run_host(script(tmp_path, "sw7", lines + [f"{t + ms} {w}" for ms, w in steps], t + 700), env={"HOST_FLASH": flash})
    v25 = sounds.NAMES[:FIRST]
    s = at(log, t + 50, t + 399)
    for ch, sid in enumerate(old):
        assert (UI.strip(ch), v25[sid]) in s, (ch, v25[sid])
    assert "SAVED" in foot(log, t + 400)
    log2, _ = run_host(script(tmp_path, "sw7b", [f"100 btn {BTN['PLAY']}"], 500), env={"HOST_FLASH": flash})
    back = at(log2, 100)
    assert all((UI.strip(ch), v25[sid]) in back for ch, sid in enumerate(old)), "the same sounds after a power cycle"
    fl = tmp_path / "xflash.bin"
    shutil.copy(flash, fl)
    port = f"exec:{host_bin} {fl}"
    pid = fm1c("list", "--port", port).stdout.split()[0].lstrip("#")
    assert fm1c("pull", pid, "-o", tmp_path / "back.f1p", "--port", port).returncode == 0
    raw = (tmp_path / "back.f1p").read_bytes()
    assert raw == data and [c.sound for c in decode(raw).channels] == old, "the piece byte for byte, its ids as they were"


def test_73_8_hostile_ids_past_the_catalog_play_the_default_a_drums_part_never_lands_on_a_new_sound(tmp_path):
    cs = cats(tmp_path)
    kits = {n for c, n in cs if c == "DRUMS"}
    new = {n for _, n in cs[FIRST:]}
    notes = [Note(i * 96, 40 + i % 5, 80, 100) for i in range(16)]
    chans = [Channel("lead", notes, sound=FIRST + N), Channel("bass", notes, sound=191), Channel("drums", notes, sound=150),
             Channel("pad", notes, sound=254)]
    lines, t = push(100, encode(Piece("bad", 1200, 4 * 384, chans)))
    steps = [(50, f"btn {BTN['PLAY']}"), (100, f"enc {ENC['KNOB1']} 2"), (200, f"enc {ENC['PRESETS']} 1")]
    for k in range(20):
        steps += [(300 + 60 * k, f"enc {ENC['PRESETS']} {(-1) ** k * (k * 13 % 61 + 1)}")]
    steps += [(1600, f"enc {ENC['ALGORITHM']} 5")]
    log, _ = run_host(script(tmp_path, "sw8", lines + [f"{t + ms} {w}" for ms, w in steps], t + 2000))
    s = at(log, t + 50, t + 99)
    assert (UI.strip(0), "SAW LEAD") in s and (UI.strip(1), "SQR BASS") in s and (UI.strip(3), "SOFT PAD") in s, \
        "175, 191, 254: not sounds, the role's default"
    assert shown(log, t + 200, t + 260) == [("DRUMS 1/35", "STD KIT")], "the drums part on a SWEET sound (150): PRESETS -> the kits"
    got = shown(log, t + 200)
    assert got and all(c.startswith("DRUMS ") and n in kits and n not in new for c, n in got), got
    assert "ERROR" not in log


def test_73_9_provenance_one_row_per_ported_sound_credits_licence_only():
    text = (APP / "firmware/SWEET-PROVENANCE.md").read_text()
    rows = [r for r in re.findall(r"^\| (Skiff|JIANT|original) \|(.*)$", text, re.M)]
    ours = [c.strip() for _, rest in rows for c in [rest.split("|")[3]]]
    assert sorted(ours) == sorted(sounds.NAMES[FIRST:]) and len(rows) == N
    assert sum(1 for s, _ in rows if s == "Skiff") == 24 and sum(1 for s, _ in rows if s == "JIANT") == 3
    assert sum(1 for s, _ in rows if s == "original") == 10
    for s, rest in rows:
        assert ("original (fm1-composer)" in rest) == (s == "original"), rest
    src = (APP / "firmware/src/sweet.c").read_text()
    assert all(f'"{n}"' in src for n in sounds.NAMES[FIRST:])
    lic = (APP.parent / "LICENSING.md").read_text()
    assert "Skiff by illuminus5" in lic and "Juan Ignacio Antonucci" in lic and "SWEET-PROVENANCE.md" in lic
    readme = (APP.parent / "README.md").read_text()
    assert "Skiff" in readme and "JIANT" in readme
