"""US-87: EVOLVE (decision 112). The playing piece grows forever from itself: one change at a phrase boundary (a part's
notes, a part's sound, or a chapter), personalities on KNOB4, STOP gives the song back as it was. evolve.c itself:
tests/evolve_test.c (87.1-87.8, run here); host mode: NEW SONG's SEQ (LOOP, SONG, EVOLVE), SEQ held in the PLAYER.
US-88 (decision 115): the screen shows the thinking (the header, the move card, NEXT IN, the part lit, OLD -> NEW), SAVE
keeps the moment as a new piece (<song> EVO n), a leaner engine that moves exactly as US-87's (88.2)."""
import os, re, shutil, subprocess, sys
from conftest import APP, UI, run_host, screen, screen_raw, wav_frames, knobs
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_gen import gen_host, make_c  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_song import case_of, foot, chips, BTN, ENC

KNOB4 = 5
# TECHNO at 240 BPM (a bar a second), 4 bars: GROW moves every 8 bars, the first after 4
SONG = [(0, f"btn {BTN['SAVE']}"), (100, f"enc {ENC['STYLE']} 3"), (150, f"enc {ENC['KNOB2']} 120"),
        (200, f"enc {ENC['KNOB3']} 4")]
EVOLVE = SONG + [(300, f"btn {BTN['PLAY']}")]
LOOP = SONG + [(250, f"btn {BTN['SEQ']}"), (300, f"btn {BTN['PLAY']}")]
MOVE = re.compile(r"^ *(\d+) ms  EVOLVE (\d+) (\d+) (\d+) (.*?) \| (\w+) \| tick (\d+)$", re.M)


def moves(log):
    return [(int(ms), int(n), int(k), int(ch), lab, chap, int(t)) for ms, n, k, ch, lab, chap, t in MOVE.findall(log)]


def head(log, a, b=10 ** 9):
    """(US-88) the header's words right of the chip (EVOLVE's personality, its chapter)"""
    return [t for ms, y, x, c, t in screen_raw(log) if a <= ms <= b and y in (4, 6) and x > 60 and x < 220]


def cards(log, a=0, b=10 ** 9):
    """(US-88) each drawing of the move card / NEXT IN in [a, b]: [(ms, its lines joined by a space)]"""
    got = {}
    for ms, y, x, c, t in screen_raw(log):
        if a <= ms <= b and x >= 16 and y < 22 and t != "EVOLVE":   # (US-109: EVOLVE's line, its chip aside; the parts below)
            got.setdefault(ms, []).append(t)
    return [(ms, " ".join(v)) for ms, v in sorted(got.items())]


def hush(name, a_ms, b_ms, win=0.25):
    """the longest run of quiet windows (peak < 40) between a_ms and b_ms, in seconds"""
    w = wav_frames(APP / f"build/host/{name}.wav")
    n, run_, worst = int(win * 44100) * 2, 0, 0
    for o in range(int(a_ms / 1000 * 44100) * 2, int(b_ms / 1000 * 44100) * 2 - n, n):
        run_ = run_ + 1 if max(abs(v) for v in w[o:o + n]) < 40 else 0
        worst = max(worst, run_)
    return worst * win


def test_87_1_to_8_the_engine_gates(tmp_path):
    """evolve_test.c: 20 songs (all 18 styles) x 10,000 moves (87.1-87.4), re-orchestration (87.5), hostile pieces
    (87.6), the profile table (87.7), the personalities (87.8)"""
    exe = APP / "build/unit/evolve_test"
    exe.parent.mkdir(parents=True, exist_ok=True)
    san = subprocess.run(["sh", "tests/sanflags.sh"], cwd=APP, capture_output=True, text=True).stdout.split()
    subprocess.run(["cc", "-O1", "-g", "-Wall", "-Werror", "-Wno-unused-function", *san, "-Ifirmware/src", "-Ifirmware/gen",
                    "-Ifirmware/hal", "-Iengines", "-o", str(exe), "tests/evolve_test.c", "-lm"], cwd=APP, check=True)
    r = subprocess.run([str(exe)], cwd=APP, capture_output=True, text=True, timeout=1200)
    assert r.returncode == 0 and r.stdout.rstrip().endswith("OK: 0 failures"), r.stdout[-3000:]
    assert len(re.findall(r"^song +\d+ ", r.stdout, re.M)) == 20


def test_87_9_new_song_seq_evolve_grows_at_phrase_lines_stop_gives_the_song_back(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "evo9", EVOLVE + [(40300, f"btn {BTN['PLAY']}"), (40500, f"btn {BTN['SAVE']}")], 40800, flash=flash)
    assert "EVOLVE" in [t for y, t in at(log, t0, t0 + 299) if UI.NS_LEN - 4 <= y <= UI.NS_LEN + 4]   # (US-90: the first time)
    assert "EVOLVE" in chips(log, t0 + 400, t0 + 40000) and "LOOP" not in chips(log, t0 + 400, t0 + 40000)
    assert {v for l, v in knobs(log, t0 + 400, t0 + 40000) if l == "STYLE"} & {"GROW", "AUTO"}   # (US-109: KNOB4; AUTO starts as GROW)
    mv = moves(log)
    assert len(mv) >= 4, mv                                                        # the first after 4 bars, then every 8
    assert all(1536 - 24 <= t % 1536 for *_, t in mv), mv                          # its last 16th before the phrase line
    assert len({(k, ch) for _, _, k, ch, *_ in mv}) == len(mv)                     # never the same move again
    assert mv[0][4] in [c for _, c in cards(log, mv[0][0], mv[0][0] + 1000)], mv[0]   # said as it happens (US-88: the card)
    assert hush("evo9", t0 + 400, t0 + 40200) <= 0.5                              # it never goes quiet
    assert "EVOLVE END after" in log
    (full, raw), = pulled(tmp_path, host_bin, flash).items()                       # saved: the song as composed
    c, said = make_c(gen_host, tmp_path, case_of(log, t0, full, "fm1"), full)
    assert c == raw, said


def test_87_10_player_seq_held_evolves_short_seq_still_loops_a_section_knob4_personality(tmp_path):
    steps = LOOP + [(2000, f"btndown {BTN['SEQ']}"), (2700, f"btnup {BTN['SEQ']}"),
                    (3000, f"enc {KNOB4} 2"), (5000, f"btn {BTN['SEQ']}"),
                    (20000, f"btndown {BTN['SEQ']}"), (20700, f"btnup {BTN['SEQ']}")]
    log, t0 = run(tmp_path, "evo10", steps, 22000)
    assert "LOOP" in chips(log, t0 + 400, t0 + 1999)
    st = [int(m) - t0 for m in re.findall(r"^ *(\d+) ms  EVOLVE START", log, re.M)]
    assert len(st) == 1 and 2600 <= st[0] <= 2650, st                               # at 0.6 s held, not when let go
    assert "SAVE KEEPS \u00b7 HOLD SEQ STOPS" in foot(log, t0 + 2600, t0 + 2700)   # (US-88: what to press)
    assert not [t for t in foot(log, t0 + 2000, t0 + 2999) if t.startswith("SECTION LOOP") or t == "NO SECTIONS"]
    assert "EVOLVE" in chips(log, t0 + 2700, t0 + 19000)
    assert "EVOLVE: DREAM" in foot(log, t0 + 3000, t0 + 3100)                     # AUTO, GROW, DREAM
    assert [v for l, v in knobs(log, t0 + 3000, t0 + 19000) if l == "STYLE" and v.startswith("DREAM")], knobs(log, t0 + 3000)
    assert [t for t in foot(log, t0 + 5000, t0 + 5100) if t.startswith("SECTION LOOP") or t == "NO SECTIONS"]
    assert moves(log) and "EVOLVE START DREAM" not in log                          # (it started as AUTO's GROW)
    assert "EVOLVE OFF: SONG AS IT WAS" in foot(log, t0 + 20550, t0 + 20800)
    assert "EVOLVE END after" in log and "LOOP" in chips(log, t0 + 20800, t0 + 22000)
    kb = [t for y, t in at(log, t0 + 3000, t0 + 19000)]
    assert "DREAM" in kb                                                           # KNOB4's bar: the personality


def test_87_11_hold_seq_toggled_50_times_while_playing_nothing_breaks_the_song_comes_back(tmp_path, host_bin, gen_host):  # noqa: F811
    flash = tmp_path / "f.bin"
    steps, t = list(LOOP), 1000
    for _ in range(50):
        steps += [(t, f"btndown {BTN['SEQ']}"), (t + 650, f"btnup {BTN['SEQ']}")]
        t += 800
    steps += [(t + 6000, f"btn {BTN['PLAY']}"), (t + 6200, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "evo11", steps, t + 6500, flash=flash)
    assert log.count("EVOLVE START") == 25 and log.count("EVOLVE END after") == 25
    assert hush("evo11", t0 + 400, t0 + t + 5900) <= 0.5
    (full, raw), = pulled(tmp_path, host_bin, flash).items()
    c, said = make_c(gen_host, tmp_path, case_of(log, t0, full, "fm1"), full)
    assert c == raw, said


# ---- US-88: EVOLVE shows its thinking; SAVE keeps a moment as a new song; a leaner engine ----
sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, decode, encode  # noqa: E402

FIX = APP / "tools/tests/fixtures/evolve87"
BASE = "9b2d721"                                   # main before US-87: EVOLVE's flash is composer.c's growth from it
PERS = ["auto6", "cinema", "dream", "grow", "jazz", "minimal", "remix"]


def seed(name="SEED", tempo_x10=2400):
    """a 4-bar song EVOLVE can grow (C major, 240 BPM: a bar a second): drums, bass, chords, a lead with a motif"""
    q = 96
    lead = [Note(i * q, p, q - 8, 100) for i, p in enumerate([72, 74, 76, 77, 79, 77, 76, 74, 72, 76, 79, 84, 79, 76, 74, 72])]
    chords = [Note(b * 4 * q, p, 4 * q - 8, 80) for b, ch in enumerate([(60, 64, 67), (60, 65, 69), (59, 62, 67), (60, 64, 67)]) for p in ch]
    bass = [Note(i * q, [36, 41, 43, 36][i // 4], q - 10, 100) for i in range(16)]
    drums = [Note(i * q // 2, 42, 20, 70) for i in range(32)] + [Note(b * q, 36 if b % 2 == 0 else 38, 40, 110) for b in range(16)]
    return encode(Piece(name, tempo_x10, 16 * q, [Channel("drums", sorted(drums)), Channel("bass", bass), Channel("chords", chords),
                                                  Channel("lead", lead)]))


def evo_run(tmp_path, name, steps, end, pieces, flash=None):
    """pieces pushed, the newest opened and played by PLAY in LIBRARY, SEQ held 0.6 s at 500 ms (EVOLVE), then steps"""
    return run(tmp_path, name, [(0, f"btn {BTN['PLAY']}"), (500, f"btndown {BTN['SEQ']}"), (1200, f"btnup {BTN['SEQ']}"), *steps],
               end, pieces=pieces, flash=flash)


def test_88_1_evolves_flash_thumb2_os_is_within_30_kb(tmp_path):
    """EVOLVE's whole flash (US-87's engine and hooks + US-88's screen and SAVE): composer.c as clang builds it for
    Thumb-2 at -Os (host mode, as US-87 measured), less the same at main before US-87; text, tables, strings, unwind"""
    clang, size = shutil.which("clang"), next((p for p in ("/opt/homebrew/opt/llvm@20/bin/llvm-size", shutil.which("llvm-size") or "")
                                                if p and os.path.exists(p)), None)
    sdk = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True, text=True).stdout.strip() if shutil.which("xcrun") else ""
    if not (clang and size and sdk and shutil.which("git")):
        import pytest
        pytest.skip("needs clang (Thumb-2), llvm-size, the macOS SDK headers and git")
    base = tmp_path / "base"
    base.mkdir()
    arc = subprocess.run(["git", "archive", BASE, "app/firmware", "app/engines", "app/tests"], cwd=APP.parent, capture_output=True)
    if arc.returncode:
        import pytest
        pytest.skip("no git history here (main before US-87)")
    subprocess.run(["tar", "-x", "-C", str(base)], input=arc.stdout, check=True)
    shutil.copy(APP / "firmware/gen/ui_font.h", base / "app/firmware/gen/ui_font.h")   # (US-103: the fonts are not EVOLVE)
    fonts = re.findall(r"static const felucca_font_t (UI_\w+) =", (APP / "firmware/gen/ui_font.h").read_text())
    with open(base / "app/firmware/src/composer.c", "a") as f:   # (US-109: every font kept in the base too, used or not)
        f.write("\n__attribute__((used)) static const void *const KEEP_FONTS[] = {%s};\n" % ", ".join("&" + n for n in fonts))

    def flash(app):
        o = tmp_path / f"{app.parent.name}.o"
        subprocess.run([clang, "--target=thumbv7em-none-eabi", "-mthumb", "-Os", "-DDINGHY_HOST", "-DAPP_VER=\"dev\"", "-w", "-isystem",
                        f"{sdk}/usr/include", "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "-Iengines", "-c",
                        "firmware/src/composer.c", "-o", str(o)], cwd=app, check=True)
        out = subprocess.run([size, "-A", str(o)], capture_output=True, text=True, check=True).stdout
        return sum(int(m[1]) for m in re.finditer(r"^\.(?:text|rodata|data|ARM\.exidx)\S*\s+(\d+)", out, re.M))
    grew = flash(APP) - flash(base / "app")
    print(f"88.1 EVOLVE flash (Thumb-2 -Os): {grew} B")
    assert 0 < grew <= 41000, grew                               # (decision 116: 28.5 KB with the narration; then US-85's help pages and US-91's
                                                                 # SONG page, 33.9 KB, and US-93's drones; US-109's lanes, lights and fitted
                                                                 # text, 40.0 KB (decision 136): what grew since; >100 KB stays free)


def test_88_2_the_us87_demo_runs_move_exactly_as_they_did(tmp_path):
    """the 7 US-87 demo runs (scratchpad/evolve: AUTO 6 min, each personality 2 min, the same POP song) give the same
    move log line for line on the leaner engine (88.2's digest over 31,500 moves: evolve_test.c, test_87_1_to_8)"""
    run_host(FIX / "grow.txt")                                    # (builds build/host/composer once)
    procs = {n: subprocess.Popen([str(APP / "build/host/composer"), str(APP / f"build/host/evo88_{n}"), str(FIX / f"{n}.txt")],
                                 cwd=APP, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True) for n in PERS}
    for n, p in procs.items():
        log = p.communicate(timeout=1800)[0]                       # (7 runs at once: ~2 min on a Mac, >10 on a 2-core CI runner)
        got = [ln for ln in log.splitlines() if "EVOLVE" in ln and "SCREEN" not in ln]
        assert got == (FIX / f"{n}.moves.txt").read_text().splitlines(), n


def part_of(lab, kind):
    return "A NEW CHAPTER" if kind == 26 else "MELODY" if kind == 8 else None


def test_88_3_each_move_said_on_a_card_within_a_bar_then_next_in_n_bars_names_the_part(tmp_path):
    """POP composed and evolving (NEW SONG SEQ x2): each move's words on the card (two large lines, joined: the label)
    from its bar line, within a bar; the card goes after 4 s for NEXT IN n BARS and the part next; in the bar before a
    move, NEXT IN 1 BAR names the part that move changes; the header: the chip EVOLVE, the personality, the chapter"""
    log, t0 = run(tmp_path, "evo88c", EVOLVE, 30000)
    mv = moves(log)
    assert len(mv) >= 3, mv
    cs = cards(log, t0)
    for ms, n, k, ch, lab, chap, t in mv:
        said = [(m, c) for m, c in cs if ms <= m <= ms + 1000]                  # (240 BPM: a bar is a second)
        assert said and said[0][1] == lab, (lab, said[:3])
        gone = [c for m, c in cs if ms + 3900 <= m <= ms + 5000]
        assert ms > t0 + 25000 or gone and re.fullmatch(r".+ IN \d+ BARS?", gone[-1]), (lab, gone[:2])   # (US-109: one line)
        before = [c for m, c in cs if ms - 1000 <= m < ms and c.endswith(" IN 1 BAR")]
        if n > 1:
            part = before[-1][:-len(" IN 1 BAR")] if before else None
            assert part and (part == part_of(lab, k) or part in lab), (lab, before[-2:])
    bars = [int(m_[1]) for m, c in cs if (m_ := re.fullmatch(r".+ IN (\d+) BARS?", c))]
    assert max(bars) <= 8 and min(bars) == 1, bars                              # (GROW: every 8 bars)
    from conftest import knobs                 # (US-109: no header words; the chip EVOLVE, the personality on KNOB4)
    assert "EVOLVE" in chips(log, t0 + 400) and {v for l, v in knobs(log, t0 + 400) if l == "STYLE"} & {"GROW", "AUTO"}, knobs(log, t0 + 400)
    assert "SAVE KEEPS · HOLD SEQ STOPS" in foot(log, t0 + 300) and not [t for t in foot(log, t0 + 300) if t.startswith("EVOLVING")]


def test_88_4_a_sound_move_shows_old_to_new_on_its_row_and_the_part_is_lit(tmp_path):
    """US-87's CINEMA demo (POP, KNOB4 x5), its first `<NEW> TAKES THE LEAD` (88.5 moved it: SCAT EN at 109 s): the
    LEAD row says <old> (white) -> <NEW> (amber) from the move for 4 s, then its role and <NEW>; the row lit in the
    lead's colour a moment, then calm"""
    from PIL import Image
    first = next(ln for ln in (FIX / "cinema.moves.txt").read_text().splitlines() if " 25 " in ln and "TAKES THE LEAD" in ln)
    at = int(first.split()[0])
    sc = [ln for ln in (FIX / "cinema.txt").read_text().splitlines() if not ln.endswith(" end")]
    p = tmp_path / "evo88s.txt"
    p.write_text("\n".join(sc + [f"{at + 300} shot", f"{at + 2400} shot", f"{at + 6500} end"]) + "\n")
    log = run_host(p)[0]
    snd = [m for m in moves(log) if m[2] == 25 and m[4].endswith("TAKES THE LEAD")]
    assert snd and snd[0][0] == at, (at, moves(log)[-3:])
    ms, n, k, ch, lab, *_ = snd[0]
    new_snd = lab[:-len(" TAKES THE LEAD")]
    y = UI.strip(ch, evolve=True)                # (US-109: the rows right under EVOLVE's line; the move says OLD -> NEW)
    row = [(x, c, t) for m, yy, x, c, t in screen_raw(log) if yy in (y, y + 1) and ms <= m <= ms + 1000]
    old = next((t for x, c, t in row if x == 28 and c == UI.TXT), None)
    assert old and old != new_snd and any(c == UI.ACC and t == new_snd and x > 60 for x, c, t in row), (old, new_snd, row[:6])
    later = [(m, x, t) for m, yy, x, c, t in screen_raw(log) if yy in (y, y + 2) and ms + 3900 <= m <= ms + 6000]
    last = [(x, t) for m, x, t in later if m == later[-1][0]] if later else []
    assert (30, "LEAD") in last, later[:4]       # (then its role again; the sound on the card and FX)
    top, h = UI.row(ch, evolve=True)             # (US-109: the row's background at its right end, past the lane)
    lit, calm = (Image.open(APP / f"build/host/evo88s-{t}.ppm").convert("RGB").getpixel((233, top + 2)) for t in (at + 300, at + 2400))
    assert lit[0] > 90 and lit[0] > 2 * lit[2] and calm[0] < 60, (lit, calm)   # (the lead's orange, then not)


def pulled_after(tmp_path, name, steps, end, pieces):
    from test_link import host_bin as _hb  # noqa: F401
    flash = tmp_path / f"{name}.bin"
    log, t0 = evo_run(tmp_path, name, steps, end, pieces, flash=flash)
    return log, t0, flash


SAVE_LINE = re.compile(r"^ *(\d+) ms  EVOLVE SAVE (-?\d+) (.*) (\d+) ([0-9A-F]{8})$", re.M)


def test_88_5_save_while_evolving_keeps_the_moment_as_a_new_song_the_song_untouched(tmp_path, host_bin):  # noqa: F811
    """SEED pushed, played, SEQ held: EVOLVE; after a move, SAVE: `SEED EVO 1` (the footer SAVED SEED EVO 1), SAVE
    again `SEED EVO 2`: each the evolved notes as they played (its bytes' CRC as logged: play_buf with the new name),
    not the song's; SEED byte for byte as pushed; EVOLVE goes on (a move after the saves); a piece named EVO n counts
    on from its song (SEED EVO 2 evolving, SAVE: SEED EVO 3); a 24-letter name is cut so EVO n fits"""
    s = seed()
    steps = [(9000, f"btn {BTN['SAVE']}"), (10000, f"btn {BTN['SAVE']}"), (17000, f"btn {BTN['PLAY']}")]
    log, t0, flash = pulled_after(tmp_path, "evo88v", steps, 17500, [s])
    mv = moves(log)
    assert mv and mv[0][0] < t0 + 9000 and any(m[0] > t0 + 10000 for m in mv), mv
    sv = SAVE_LINE.findall(log)
    assert [x[2] for x in sv] == ["SEED EVO 1", "SEED EVO 2"] and all(int(x[1]) >= 0 for x in sv), sv
    assert "SAVED SEED EVO 1" in foot(log, t0 + 9000, t0 + 9900) and "SAVED SEED EVO 2" in foot(log, t0 + 10000, t0 + 10900)
    got = pulled(tmp_path, host_bin, flash)
    assert got["SEED"] == s                                                       # the song untouched
    for _, _, name, ln, crc in sv:
        b = got[name]
        assert len(b) == int(ln) and b[-4:] == int(crc, 16).to_bytes(4, "little"), name   # as it played, named
        e, o = decode(b), decode(s)
        assert [c.notes for c in e.channels] != [c.notes for c in o.channels], name       # evolved
        assert e.name == name and all(c.sound != 255 for c in e.channels)              # the sounds as heard
    log2, t2, _ = pulled_after(tmp_path, "evo88w", [(9000, f"btn {BTN['SAVE']}")], 9500, [s, got["SEED EVO 2"]])
    assert [x[2] for x in SAVE_LINE.findall(log2)] == ["SEED EVO 1"]               # (a new library: EVO 1 is free)
    log3, t3, _ = pulled_after(tmp_path, "evo88x", [(9000, f"btn {BTN['SAVE']}")], 9500,
                               [s, got["SEED EVO 1"], got["SEED EVO 2"]])
    assert [x[2] for x in SAVE_LINE.findall(log3)] == ["SEED EVO 3"]               # (its song's next number)
    log4, t4, _ = pulled_after(tmp_path, "evo88y", [(9000, f"btn {BTN['SAVE']}")], 9500, [seed("ABCDEFGHIJKLMNOPQRSTUVWX")])
    assert [x[2] for x in SAVE_LINE.findall(log4)] == ["ABCDEFGHIJKLMNOPQR EVO 1"]


def test_88_6_library_full_says_so_and_writes_nothing(tmp_path, host_bin):  # noqa: F811
    """9 pieces of 32 KB and SEED fill the library; SEED evolving, SAVE: `LIBRARY FULL: DELETE A SONG`, nothing written
    (every piece byte for byte as pushed, no EVO piece), EVOLVE goes on"""
    from test_edit_ui import song
    big = [song([Note(i * 24, 60 + i % 12, 10, 90) for i in range(5322)], f"big{k}", bars=999) for k in range(9)]
    s = seed()
    log, t0, flash = pulled_after(tmp_path, "evo88f", [(9000, f"btn {BTN['SAVE']}")], 17000, [*big, s])
    assert "LIBRARY FULL: DELETE A SONG" in foot(log, t0 + 9000, t0 + 9900)
    assert [x[1] for x in SAVE_LINE.findall(log)] == ["-1"]
    assert any(m[0] > t0 + 9000 for m in moves(log))
    got = pulled(tmp_path, host_bin, flash)
    assert sorted(got) == sorted([f"big{k}" for k in range(9)] + ["SEED"])
    for p in [*big, s]:
        assert got[decode(p).name] == p


def test_88_7_save_without_evolve_is_as_before(tmp_path, host_bin):  # noqa: F811
    """SEED playing, EVOLVE off: SAVE says SAVED at once (US-104; not edited: the choices only); stopped: SAVED; no
    EVO piece"""
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['PLAY']}"), (2000, f"btn {BTN['SAVE']}"), (3000, f"btn {BTN['PLAY']}"), (3500, f"btn {BTN['SAVE']}")]
    log, t0 = run(tmp_path, "evo88n", steps, 4000, pieces=[seed()], flash=flash)
    assert "SAVED" in foot(log, t0 + 2000, t0 + 2900) and "SAVED" in foot(log, t0 + 3500, t0 + 3900)
    assert "EVOLVE SAVE" not in log
    assert sorted(pulled(tmp_path, host_bin, flash)) == ["SEED"]


# ---- US-90 (decision 117): EVOLVE, the flagship, is what a new FM-1 composes first ----
def test_90_1_a_new_fm1_save_play_evolves_with_no_other_press(tmp_path):
    """a blank flash: SAVE opens NEW SONG on POP with EVOLVE beside the length; PLAY (the
    only other press) composes and evolves: the chip EVOLVE, moves at the phrase lines, never quiet"""
    log, t0 = run(tmp_path, "evo90a", [(0, f"btn {BTN['SAVE']}"), (300, f"btn {BTN['PLAY']}")], 25000, flash=tmp_path / "f.bin")
    assert "EVOLVE" in [t for y, t in at(log, t0, t0 + 299) if UI.NS_LEN - 4 <= y <= UI.NS_LEN + 4]
    assert (UI.NS_STYLE, "POP") in at(log, t0, t0 + 299)
    assert "EVOLVE START" in log and "EVOLVE" in chips(log, t0 + 400, t0 + 25000)
    assert len(moves(log)) >= 1, "a move within 25 s at 116 BPM (the first after 4 bars)"
    assert hush("evo90a", t0 + 1500, t0 + 24000) <= 0.5


def test_90_2_loop_chosen_once_is_kept_through_a_power_cycle_upgraders_keep_theirs(tmp_path):
    """SEQ once (LOOP) and PLAY: it loops, no EVOLVE; off and on: NEW SONG opens on LOOP (a device that composed
    before keeps what it last used: only a device that never composed starts on EVOLVE)"""
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "evo90b", [(0, f"btn {BTN['SAVE']}"), (100, f"btn {BTN['SEQ']}"), (300, f"btn {BTN['PLAY']}")], 3000, flash=flash)
    assert "LOOP" in chips(log, t0 + 400) and "EVOLVE START" not in log
    log, t0 = run(tmp_path, "evo90c", [(0, f"btn {BTN['SAVE']}")], 200, flash=flash)
    assert [t for y, t in at(log, t0, t0 + 199) if t in ("LOOP", "SONG", "EVOLVE") and UI.NS_LEN - 4 <= y <= UI.NS_LEN + 4][-1] == "LOOP"
