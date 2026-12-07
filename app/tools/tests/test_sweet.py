"""US-73: the SWEET pack, 37 more sounds (firmware/src/sweet.c: Skiff, JIANT, originals) at ids 138..174 (host mode).
The rows, their uniqueness, categories and renders: tests/sweet_test.c (73.1-73.5). Here: the PLAYER reaches and plays
each one (73.6), an old piece keeps its sounds (73.7), hostile ids and a drums part (73.8), the provenance (73.9).
US-75, SWEET pack 2 (ids 175..186: SAMPLE VIBES, FLUTE; the GRAIN engine's pads): reached and heard (75.9), hostile ids and
a drums part on a GRAIN sound (75.10), eight GRAIN parts at once (75.11), the provenance and credits (75.12); the rows,
pool, cost and renders: tests/sweet_test.c 75.1-75.7.
US-80, the singing voices (ids 187..191, eng_sing.c): reached in VOICES and heard (80.10), the words table made from
assets/sing by the generator and nothing else (80.11), the provenance and credits (80.12); the engine, rows, words,
cost and renders: tests/sweet_test.c 80.1-80.8; the palettes: tests/feel_test.c 80.9."""
import re, shutil, sys
from conftest import APP, UI, run_host, fx_steps, fx_sounds
from test_ui import push, script, at
from test_link import host_bin  # noqa: F401  (the fixture: xfer.c + lib.c on this computer)
from test_cli import fm1c
from test_browse import BTN, ENC, cats, members, browse, shown, foot
from conftest import wav_frames

sys.path.insert(0, str(APP / "tools"))
from fm1c import sounds  # noqa: E402
from fm1c.piece import Piece, Channel, Note, encode, decode  # noqa: E402

FIRST, N = 138, 37
FIRST2, N2 = 175, 12                                            # (US-75) SWEET pack 2
FIRST3, N3 = 187, 5                                             # (US-80) the singing voices
SAW_LEAD = 3


def lead_piece(name, n):
    """n long notes on the lead, one every 2 s (4 beats at 120 BPM), each held 1.98 s: a slow swell is heard too"""
    notes = [Note(k * 384, 60 + (k % 4) * 2, 380, 110) for k in range(n)]
    return encode(Piece(name, 1200, n * 384, [Channel("lead", notes)]))


def test_73_6_every_new_sound_reached_in_its_category_shown_whole_and_heard(tmp_path):
    cs = cats(tmp_path)
    m = members(cs)
    assert len(cs) >= FIRST + N and [n for _, n in cs[FIRST:FIRST + N]] == list(sounds.NAMES[FIRST:FIRST + N])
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
        assert (211, name) in at(log, t + ms, t + ms + 600), f"the card shows {name}"   # (US-109: the sound on the card)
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
    log, _ = run_host(script(tmp_path, "sw7", lines + [f"{t + ms} {w}" for ms, w in steps] + fx_steps(t + 600, 8), t + 1500),
                      env={"HOST_FLASH": flash})
    v25 = sounds.NAMES[:FIRST]
    assert fx_sounds(log, t + 600, 8) == [v25[sid] for sid in old], fx_sounds(log, t + 600, 8)   # (US-109: read on FX)
    assert "SAVED" in foot(log, t + 400)
    log2, _ = run_host(script(tmp_path, "sw7b", [f"100 btn {BTN['PLAY']}"] + fx_steps(400, 8), 1300), env={"HOST_FLASH": flash})
    assert fx_sounds(log2, 400, 8) == [v25[sid] for sid in old], "the same sounds after a power cycle"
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
    chans = [Channel("lead", notes, sound=204), Channel("bass", notes, sound=230), Channel("drums", notes, sound=150),
             Channel("pad", notes, sound=254)]
    lines, t = push(100, encode(Piece("bad", 1200, 4 * 384, chans)))
    steps = [(50, f"btn {BTN['PLAY']}"), (100, f"enc {ENC['KNOB1']} 2"), (200, f"enc {ENC['PRESETS']} 1")]
    for k in range(20):
        steps += [(300 + 60 * k, f"enc {ENC['ALGORITHM']} {(-1) ** k * (k * 13 % 61 + 1)}")]
    steps += [(1600, f"enc {ENC['PRESETS']} 5")]
    log, _ = run_host(script(tmp_path, "sw8", lines + [f"{t + ms} {w}" for ms, w in steps], t + 2000))
    fx, _ = run_host(script(tmp_path, "sw8fx", lines + [f"{t + 50} btn {BTN['PLAY']}"] + fx_steps(t + 200, 4), t + 700))
    got = fx_sounds(fx, t + 200, 4)                            # (US-109: each part's sound, read on FX)
    assert got[0] == "SAW LEAD" and got[1] == "SQR BASS" and got[3] == "SOFT PAD", \
        ("204, 230, 254: not sounds, the role's default (US-75: 175 is VIBES now; US-80: 187..191 sing; US-93: 192..203 drones)", got)
    assert shown(log, t + 200, t + 260) == [("DRUMS 1/35", "STD KIT")], "the drums part on a SWEET sound (150): PRESETS -> the kits"
    got = shown(log, t + 200)
    assert got and all(c.startswith("DRUMS ") and n in kits and n not in new for c, n in got), got
    assert "ERROR" not in log


def test_73_9_provenance_one_row_per_ported_sound_credits_licence_only():
    text = (APP / "firmware/SWEET-PROVENANCE.md").read_text().split("\n## SWEET pack 2")[0]   # (US-75's: 75.12)
    rows = [r for r in re.findall(r"^\| (Skiff|JIANT|original) \|(.*)$", text, re.M)]
    ours = [c.strip() for _, rest in rows for c in [rest.split("|")[3]]]
    assert sorted(ours) == sorted(sounds.NAMES[FIRST:FIRST + N]) and len(rows) == N
    assert sum(1 for s, _ in rows if s == "Skiff") == 24 and sum(1 for s, _ in rows if s == "JIANT") == 3
    assert sum(1 for s, _ in rows if s == "original") == 10
    for s, rest in rows:
        assert ("original (fm1-composer)" in rest) == (s == "original"), rest
    src = (APP / "firmware/src/sweet.c").read_text()
    assert all(f'"{n}"' in src for n in sounds.NAMES[FIRST:FIRST + N])
    lic = (APP.parent / "LICENSING.md").read_text()
    assert "Skiff by illuminus5" in lic and "Juan Ignacio Antonucci" in lic and "SWEET-PROVENANCE.md" in lic
    readme = (APP.parent / "README.md").read_text()
    assert "Skiff" in readme and "JIANT" in readme


# ---- US-75: SWEET pack 2 ----
def test_75_9_every_new_sound_reached_in_its_category_shown_whole_and_heard(tmp_path):
    cs = cats(tmp_path)
    m = members(cs)
    assert len(cs) == len(sounds.NAMES) and [n for _, n in cs[FIRST2:FIRST2 + N2]] == list(sounds.NAMES[FIRST2:FIRST2 + N2])
    assert [c for c, _ in cs[FIRST2:FIRST2 + N2]] == ["BELLS", "LEADS"] + ["PADS"] * 10
    lines, t = push(100, lead_piece("sw9", N2 + 2))
    steps, turns, here, mem = [f"{t + 50} btn {BTN['PLAY']}"], [], SAW_LEAD, {}
    for k, sid in enumerate(range(FIRST2, FIRST2 + N2)):
        c, ms = cs[sid][0], 50 + 2000 * (k + 1) - 250
        steps += [f"{t + ms + 20 * j} enc {ENC[e]} {d}" for j, (e, d) in enumerate(browse(cs, mem, here, sid))]
        turns.append((ms, f"{c} {m[c].index(sid) + 1}/{len(m[c])}", cs[sid][1]))
        here = sid
    log, wav = run_host(script(tmp_path, "sw9", lines + steps, t + 50 + 2000 * (N2 + 1) + 200))
    f = wav_frames(wav)
    for ms, card, name in turns:
        got = shown(log, t + ms, t + ms + 100)
        assert got and got[-1] == (card, name), (card, name, got)
        assert (211, name) in at(log, t + ms, t + ms + 600), f"the card shows {name}"   # (US-109: the sound on the card)
        x = f[int((t + ms + 550) / 1000 * 44100) * 2:int((t + ms + 2150) / 1000 * 44100) * 2]
        assert max(abs(v) for v in x) > 250, f"{name} heard"
    assert not [x for y, x in at(log, t) if x.endswith("..")], "every name whole"
    assert "ERROR" not in log


def test_75_10_hostile_ids_past_187_the_default_a_drums_part_on_grain_walks_the_kits_old_ids_kept(tmp_path):
    cs = cats(tmp_path)
    kits = {n for c, n in cs if c == "DRUMS"}
    new = {n for _, n in cs[FIRST2:]}
    notes = [Note(i * 96, 40 + i % 5, 80, 100) for i in range(16)]
    chans = [Channel("lead", notes, sound=204), Channel("bass", notes, sound=255), Channel("drums", notes, sound=180),
             Channel("pad", notes, sound=254), Channel("chords", notes, sound=174), Channel("counter", notes, sound=137),
             Channel("arp", notes, sound=160)]
    lines, t = push(100, encode(Piece("bad2", 1200, 4 * 384, chans)))
    steps = [(50, f"btn {BTN['PLAY']}"), (100, f"enc {ENC['KNOB1']} 2"), (200, f"enc {ENC['PRESETS']} 1")]
    for k in range(20):
        steps += [(300 + 60 * k, f"enc {ENC['ALGORITHM']} {(-1) ** k * (k * 17 % 61 + 1)}")]
    steps += [(1600, f"enc {ENC['PRESETS']} 5")]
    log, _ = run_host(script(tmp_path, "sw10", lines + [f"{t + ms} {w}" for ms, w in steps], t + 2000))
    fx, _ = run_host(script(tmp_path, "sw10fx", lines + [f"{t + 50} btn {BTN['PLAY']}"] + fx_steps(t + 200, 7), t + 1000))
    got = fx_sounds(fx, t + 200, 7)                            # (US-109: each part's sound, read on FX)
    assert got[0] == "SAW LEAD" and got[1] == "SQR BASS" and got[3] == "SOFT PAD", \
        ("204, 255, 254: not sounds, the role's default (US-80: 187..191 sing; US-93: 192..203 drones)", got)
    for ch, sid in ((4, 174), (5, 137), (6, 160)):              # v27's ids: v27's names
        assert got[ch] == sounds.NAMES[sid], (ch, sounds.NAMES[sid], got)
    assert shown(log, t + 200, t + 260) == [("DRUMS 1/35", "STD KIT")], "a drums part on GRAIN (180): PRESETS -> the kits"
    got = shown(log, t + 200)
    assert got and all(c.startswith("DRUMS ") and n in kits and n not in new for c, n in got), got
    assert "ERROR" not in log


def test_75_11_eight_parts_on_grain_at_once_all_play_none_falls_silent(tmp_path):
    grain = list(range(FIRST2 + 2, FIRST2 + N2))[:8]           # CLOUD PAD .. HORN CLOUD
    roles = ["pad", "lead", "chords", "counter", "arp", "drone", "bass", "fx"]
    notes = [Note(k * 384, 48 + (k * 5) % 12, 370, 100) for k in range(8)]
    data = encode(Piece("grain8", 1200, 8 * 384, [Channel(r, notes, sound=s) for r, s in zip(roles, grain)]))
    lines, t = push(100, data)
    log, wav = run_host(script(tmp_path, "sw11", lines + [f"{t + 50} btn {BTN['PLAY']}"], t + 4300))
    fx, _ = run_host(script(tmp_path, "sw11fx", lines + [f"{t + 50} btn {BTN['PLAY']}"] + fx_steps(t + 200, 8), t + 1100))
    assert fx_sounds(fx, t + 200, 8) == [sounds.NAMES[sid] for sid in grain], fx_sounds(fx, t + 200, 8)   # (US-109: on FX)
    f = wav_frames(wav)
    for k in range(3):                                         # each 2 s of it heard, never pinned at full scale
        x = f[int((t + 600 + 1000 * k) / 1000 * 44100) * 2:int((t + 1600 + 1000 * k) / 1000 * 44100) * 2]
        assert 300 < max(abs(v) for v in x) < 32767, k
    assert "ERROR" not in log


def test_75_12_provenance_a_row_per_sound_attribution_lines_credits_readme_count():
    text = (APP / "firmware/SWEET-PROVENANCE.md").read_text()
    assert "\n## SWEET pack 2" in text
    two = text.split("\n## SWEET pack 2")[1].split("\n## The singing voices")[0]   # (US-80's: 80.12)
    rows = re.findall(r"^\| (Skiff|SLOOP|original) \|(.*)$", two, re.M)
    ours = [rest.split("|")[3].strip() for _, rest in rows]
    assert sorted(ours) == sorted(sounds.NAMES[FIRST2:FIRST2 + N2]) and len(rows) == N2
    by = {}
    for src, rest in rows:
        by[src] = by.get(src, 0) + 1
        assert ("original (fm1-composer)" in rest) == (src == "original"), rest
    assert by == {"Skiff": 4, "SLOOP": 6, "original": 2}, by          # (SLOOP: 4 GRAIN rows, the 2 CC0 sets)
    assert "eng_grain.c" in two and "bac9c05" in two and "392c1df" in two
    src = (APP / "firmware/src/sweet.c").read_text() + (APP / "engines/felucca_samples.h").read_text()
    assert all(f'"{n}"' in src for n in sounds.NAMES[FIRST2:FIRST2 + N2])
    attr = (APP / "assets/samples-cc0/ATTRIBUTION.txt").read_text()
    for d in ("VIBES", "FLUTE"):
        files = sorted((APP / "assets/samples-cc0" / d).glob("*.wav"))
        assert len(files) == 3
        for p in files:
            assert re.search(rf"^{d}/{re.escape(p.name)}  <-  sgossner/(VCSL|VSCO-2-CE)", attr, re.M), p.name
    head = (APP / "engines/eng_grain.c").read_text().splitlines()[:3]
    assert head[0] == "/* SPDX-License-Identifier: GPL-3.0-only" and "Leo Kuroshita" in head[1] and "COMPOSER (US-75)" in head[2]
    lic = (APP.parent / "LICENSING.md").read_text()
    assert "eng_grain.c" in lic and "Skiff by illuminus5" in lic and "VIBES" in lic and "FLUTE" in lic
    readme = (APP.parent / "README.md").read_text()
    assert re.search(rf"\b{len(sounds.NAMES)}\s+sounds", readme) and "GRAIN" in readme and not re.search(r"\b175\s+sounds", readme)


def test_80_10_every_singer_reached_in_voices_shown_whole_and_heard(tmp_path):
    cs = cats(tmp_path)
    m = members(cs)
    assert len(cs) == FIRST3 + N3 + 12 == len(sounds.NAMES) == 204 and sounds.SING_FIRST == FIRST3
    assert [n for _, n in cs[FIRST3:FIRST3 + N3]] == list(sounds.NAMES[FIRST3:FIRST3 + N3]) == ["SINGER EN", "SCAT EN", "UTA JA", "WORD CHOIR", "OOH AH"]
    assert [c for c, _ in cs[FIRST3:FIRST3 + N3]] == ["VOICES"] * N3
    lines, t = push(100, lead_piece("sg10", N3 + 2))
    steps, turns, here, mem = [f"{t + 50} btn {BTN['PLAY']}"], [], SAW_LEAD, {}
    for k, sid in enumerate(range(FIRST3, FIRST3 + N3)):
        c, ms = cs[sid][0], 50 + 2000 * (k + 1) - 250
        steps += [f"{t + ms + 20 * j} enc {ENC[e]} {d}" for j, (e, d) in enumerate(browse(cs, mem, here, sid))]
        turns.append((ms, f"{c} {m[c].index(sid) + 1}/{len(m[c])}", cs[sid][1]))
        here = sid
    log, wav = run_host(script(tmp_path, "sg10", lines + steps, t + 50 + 2000 * (N3 + 1) + 200))
    f = wav_frames(wav)
    for ms, card, name in turns:
        got = shown(log, t + ms, t + ms + 100)
        assert got and got[-1] == (card, name), (card, name, got)
        assert card.endswith(f"/{len(m['VOICES'])}") and len(m["VOICES"]) == 20
        assert (211, name) in at(log, t + ms, t + ms + 600), f"the card shows {name}"   # (US-109: the sound on the card)
        x = f[int((t + ms + 550) / 1000 * 44100) * 2:int((t + ms + 2150) / 1000 * 44100) * 2]
        assert max(abs(v) for v in x) > 250, f"{name} heard"
    assert not [x for y, x in at(log, t) if x.endswith("..")], "every name whole"
    assert "ERROR" not in log


def test_80_11_the_words_table_is_the_generators_from_assets_sing_and_refuses_a_word_not_there(tmp_path):
    import subprocess
    out = tmp_path / "sing_words.h"
    gen = APP / "tools/gen_sing_words.py"
    subprocess.run([sys.executable, "-I", str(gen), str(out)], check=True)
    assert out.read_text() == (APP / "engines/sing_words.h").read_text()            # in sync, byte for byte
    h = out.read_text()
    assert len(h.encode()) < 10 * 1024 and "#define SING_NLYR 5u" in h and "#define SING_EN_N 27u" in h
    words = [ln.split()[0] for ln in (APP / "assets/sing/en_words.txt").read_text().splitlines() if ln and not ln.startswith("#")]
    assert len(words) == 27 and words == sorted(words)
    # a lyric word not in the dictionary, or a dictionary word no lyric sings: refused (a copy of the tool beside other assets)
    for bad_lyr, bad_dict in (("LOVE EN: oh my love zyzzyva", None), (None, "zebra  Z IY1 B R AX0")):
        root = tmp_path / ("b" + str(bool(bad_lyr)))
        (root / "tools").mkdir(parents=True)
        shutil.copytree(APP / "assets/sing", root / "assets/sing")
        shutil.copy(gen, root / "tools/gen_sing_words.py")
        if bad_lyr:
            (root / "assets/sing/lyrics.txt").write_text(bad_lyr + "\n")
        else:
            with open(root / "assets/sing/en_words.txt", "a") as fh:
                fh.write(bad_dict + "\n")
        r = subprocess.run([sys.executable, "-I", str(root / "tools/gen_sing_words.py"), str(root / "x.h")], capture_output=True, text=True)
        assert r.returncode != 0 and "AssertionError" in r.stderr and not (root / "x.h").exists(), r.stderr[-300:]


def test_80_12_provenance_credits_cmu_licence_readme_count():
    text = (APP / "firmware/SWEET-PROVENANCE.md").read_text()
    assert "\n## The singing voices" in text
    sing = text.split("\n## The singing voices")[1].split("\n## DRONES")[0]
    rows = re.findall(r"^\| (JIANT|original) \|(.*)$", sing, re.M)
    ours = [rest.split("|")[3].strip() for _, rest in rows]
    assert ours == list(sounds.NAMES[FIRST3:FIRST3 + N3]) and [s for s, _ in rows] == ["JIANT"] * 4 + ["original"]
    assert all(("original (fm1-composer)" in rest) == (src == "original") for src, rest in rows)
    assert "99faf54" in sing and "sing.c" in sing and "eng_sing.c" in sing and "CMU" in sing
    head = (APP / "engines/eng_sing.c").read_text().splitlines()[:6]
    assert "SPDX-License-Identifier: GPL-3.0-only" in head[0] and any("Antonucci" in h for h in head) and any("Kuroshita" in h for h in head)
    gen = (APP / "tools/gen_sing_words.py").read_text().splitlines()[:4]
    assert "GPL-3.0-only" in gen[1] and "Antonucci" in gen[3]
    cmu = (APP / "assets/sing/CMUdict-LICENSE.txt").read_text()
    assert "Carnegie Mellon University" in cmu and "Redistribution and use in source and binary forms" in cmu
    assert "Carnegie Mellon University" in (APP / "assets/sing/en_words.txt").read_text()
    lic = (APP.parent / "LICENSING.md").read_text()
    assert "eng_sing.c" in lic and "BSD-2-Clause" in lic and "CMUdict-LICENSE.txt" in lic and "Juan Ignacio Antonucci" in lic
    readme = (APP.parent / "README.md").read_text()
    assert re.search(rf"\b{len(sounds.NAMES)}\s+sounds", readme) and "sing" in readme and not re.search(r"\b187\s+sounds", readme)
    assert "204 sounds" in (APP / "README.md").read_text() and "eng_sing.c" in (APP / "README.md").read_text()
