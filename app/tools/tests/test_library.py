"""US-68: LIBRARY, browse and pick songs at a glance (host mode). Each row: the name, LONG (streamed, US-47) or MADE
HERE (composed on the FM-1, US-66: its name is NEW SONG's "STYLE seed") beside it. Under four rows a card shows the
picked piece: its parts, bars, BPM and length (m:ss) read from its header in flash, where it is (N/M) and its size; the
foot shows the free space as a bar and in KB.
SELECT still moves one by one; ALGORITHM moves a page (four), clamped at the first and the last. (Decision 95.)"""
import re, struct, sys, zlib
from conftest import APP, UI, lib_card, lib_rows, run_host, screen_raw, LEFT
from test_ui import push, script
from test_link import host_bin, port  # noqa: F401  (the fixtures)
from test_cli import fm1c
from test_long import long_piece
from test_look import text_w

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Channel, Note, Piece, clean_name, encode  # noqa: E402

BTN = {"FX": 2, "HOME": 8, "SAVE": 9, "PLAY": 12}
ENC = {"SELECT": 0, "ALGORITHM": 1, "KNOB4": 5}
ROLES = ("lead", "bass", "drums", "pad", "chords", "counter", "arp", "fx")
LIB_AT, LIB_SECT, SECTOR = 0x97000, 73, 4096
SUB, LIFT = (186, 191, 202), (40, 43, 52)   # (US-103: SUB brighter)


def tune(name, nch=1, bars=1, tempo_x10=1200):
    chans = [Channel(ROLES[c], [Note(b * 384, 48 + c, 96, 100) for b in range(bars)]) for c in range(nch)]
    return encode(Piece(name, tempo_x10, bars * 384, chans, [], None))


def want(nch, bars, tempo_x10, ticks=None):
    """the card a piece should show, worked out here from what was pushed (not read back from the firmware)"""
    ticks = ticks or bars * 384
    secs = (ticks * 25 + 2 * tempo_x10) // (4 * tempo_x10)
    bpm = f"{tempo_x10 // 10}.{tempo_x10 % 10}" if tempo_x10 % 10 else f"{tempo_x10 // 10}"
    return {"PARTS": str(nch), "BARS": str(-(-ticks // 384)), "BPM": bpm, "LENGTH": f"{secs // 60}:{secs % 60:02}"}


def figures(card):
    return {k: card.get(k) for k in ("PARTS", "BARS", "BPM", "LENGTH")}


def entry(name, data, seq, hcrc_ok=True, dcrc_ok=True):
    """one library entry as lib.c writes it: a 64-byte header (name raw bytes), then the data, whole sectors"""
    nm = name if isinstance(name, bytes) else name.encode()
    body = struct.pack("<IIII", seq, seq, len(data), zlib.crc32(data) ^ (0 if dcrc_ok else 1)) + nm[:24].ljust(24, b"\0")
    hdr = struct.pack("<II", 0x3142494C, zlib.crc32(body) ^ (0 if hcrc_ok else 1)) + body + b"\xff" * 16
    out = hdr + data
    return out + b"\xff" * (-len(out) % SECTOR)


def flash_with(path, entries):
    """a HOST_FLASH file whose library holds these entries (from sector 0), the rest erased"""
    img = b"".join(entries)
    assert len(img) <= LIB_SECT * SECTOR
    path.write_bytes(img + b"\xff" * (LIB_SECT * SECTOR - len(img)))
    return path


def full_flash(path, n=LIB_SECT):
    """n one-sector pieces: q01 (oldest) .. qNN (newest, listed first)"""
    return flash_with(path, [entry(f"q{k:02}", tune(f"q{k:02}", 1 + k % 8, 1 + k % 5, 600 + 10 * k), k) for k in range(1, n + 1)])


def run(tmp_path, name, lines, end, flash=None, env=None):
    e = dict(env or {})
    if flash:
        e["HOST_FLASH"] = str(flash)
    return run_host(script(tmp_path, name, lines, end), env=e)[0]


def foot(log, t0=0, t1=1 << 30):
    return [t for ms, y, x, c, t in screen_raw(log) if t0 <= ms <= t1 and y == UI.FOOT]


def count(log, t0=0, t1=1 << 30):
    h = [t for ms, y, x, c, t in screen_raw(log) if t0 <= ms <= t1 and y == UI.RIGHT and x > 100]
    return h[-1] if h else None


def picked(log, t0=0, t1=1 << 30):
    return [n for on, n in lib_rows(log, t0, t1) if on]


def bar_px(name, ms, kb_free):
    """the free-space bar's first and last pixels (used is lit) as the screen showed them at ms"""
    from PIL import Image
    im = Image.open(APP / f"build/host/{name}-{ms}.ppm").convert("RGB")
    x = 8                                                            # (US-69: left, REC's meaning at the right)
    return im.getpixel((x + 3, 232)), im.getpixel((x + 37, 232))


def near(px, rgb, tol=10):
    return all(abs(a - b) <= tol for a, b in zip(px, rgb))


def test_68_1_the_picked_pieces_parts_bars_bpm_and_length_match_what_was_pushed(tmp_path, port):
    flash = tmp_path / "flash.bin"                                    # (the port fixture's flash)
    f = tmp_path / "long.f1p"
    f.write_bytes(long_piece())                                      # 8 parts, 999 bars, 120 BPM: 33:18, LONG
    assert fm1c("push", f, "--port", port).returncode == 0
    lines, t = push(1300, tune("alpha", 3, 8, 975))                  # 3 parts, 8 bars, 97.5 BPM: 0:20
    l, t = push(t, tune("beta", 8, 33, 1400))                        # 8 parts, 33 bars, 140 BPM: 0:57
    lines += l
    s = t + 100
    lines += [f"{s + 300} enc {ENC['SELECT']} 1", f"{s + 600} enc {ENC['SELECT']} 1",
              f"{s + 900} btn {BTN['SAVE']}", f"{s + 950} btn 11", f"{s + 1000} enc {ENC['SELECT']} 3", f"{s + 1100} btn {BTN['PLAY']}",   # TECHNO,
              f"{s + 2000} btn {BTN['SAVE']}", f"{s + 2100} btn {BTN['PLAY']}", f"{s + 2300} btn {BTN['HOME']}"]      # composed, kept
    log = run(tmp_path, "c1", lines, s + 2600, flash=flash)
    beta, alpha, lng = lib_card(log, 0, s + 299), lib_card(log, s + 300, s + 599), lib_card(log, s + 600, s + 899)
    assert picked(log, 0, s + 299) == ["beta"] and figures(beta) == want(8, 33, 1400) and beta["tags"] == [], beta
    assert picked(log, s + 300, s + 599) == ["alpha"] and figures(alpha) == want(3, 8, 975) and alpha["tags"] == [], alpha
    assert figures(alpha) == {"PARTS": "3", "BARS": "8", "BPM": "97.5", "LENGTH": "0:20"}            # (by hand, too)
    assert picked(log, s + 600, s + 899) == ["long"] and figures(lng) == want(8, 999, 1200) and lng["tags"] == ["LONG"], lng
    assert lng["LENGTH"] == "33:18" and (beta["pos"], alpha["pos"], lng["pos"]) == ("1/3", "2/3", "3/3")
    assert lng["kb"] == "120 KB" and alpha["kb"] == f"{-(-len(tune('alpha', 3, 8, 975)) // 1024)} KB", (lng, alpha)
    made = lib_card(log, s + 2300)                                   # composed here, saved: newest, picked
    name = picked(log, s + 2300)[0]
    assert re.fullmatch(r"TECHNO [1-9]?\d{0,3}", name) and made["tags"] == ["MADE HERE"] and made["pos"] == "1/4", (name, made)
    img = flash.read_bytes()                                          # its figures: what its header in flash says
    for k in range(LIB_SECT):
        h = img[k * SECTOR:k * SECTOR + 64 + 48]
        if h[:4] == b"LIB1" and h[48:52] == b"\xff" * 4 and h[24:48].rstrip(b"\0") == name.encode():
            p = h[64:]
            nch, tempo, ticks = p[5], struct.unpack_from("<H", p, 8)[0], struct.unpack_from("<I", p, 12)[0]
            assert figures(made) == want(nch, 0, tempo, ticks) and made["PARTS"] == "4" and made["BPM"] == "130", made
            break
    else:
        raise AssertionError("the composed piece is not in flash")


def test_68_2_position_and_free_space_after_push_delete_and_with_0_1_and_a_full_library(tmp_path):
    log = run(tmp_path, "p0", ["1400 shot"], 1500)                   # 0: no card, all 292 KB free, the bar unlit
    assert lib_card(log) == {} and foot(log)[-1] == "292 KB FREE" and count(log) is None
    first, last = bar_px("p0", 1400, 292)
    assert near(first, LIFT) and near(last, LIFT), (first, last)
    lines, t = push(100, tune("one"))                                 # 1: 1/1, one sector used, no page hint
    log = run(tmp_path, "p1", lines, t + 300)
    c = lib_card(log)
    assert c["pos"] == "1/1" and c["hint"] == "" and foot(log)[-1] == "288 KB FREE" and count(log) == "1 PIECE", c
    lines, t = [], 100
    for n in ("low", "mid", "high"):
        l, t = push(t, tune(n))
        lines += l
    lines += [f"{t + 100} enc {ENC['SELECT']} 2", f"{t + 200} btn {BTN['FX']}", f"{t + 300} btn {BTN['FX']}"]
    l, t2 = push(t + 500, tune("late"))
    lines += l + [f"{t2 + 100} enc {ENC['SELECT']} 1"]               # (a move clears DELETED low: the free space again)
    log = run(tmp_path, "p3", lines, t2 + 300)
    assert lib_card(log, 0, t + 99)["pos"] == "1/3" and foot(log, 0, t + 99)[-1] == "280 KB FREE"
    assert lib_card(log, t + 100, t + 199)["pos"] == "3/3" and lib_card(log, t + 100, t + 199)["hint"] == "ALGORITHM PAGE"
    assert lib_card(log, t + 300, t + 499)["pos"] == "2/2" and picked(log, t + 300, t + 499) == ["mid"]     # deleted low
    assert foot(log, t + 300, t + 499)[0] == "DELETED low"
    assert lib_card(log, t + 500, t2 + 99)["pos"] == "2/3" and picked(log, t + 500, t2 + 99) == ["high"]             # late: newest, the pick's
    assert count(log) == "3 PIECES" and lib_card(log, t2 + 100)["pos"] == "3/3"                     # index kept
    assert foot(log, t2 + 100)[-1] == "280 KB FREE", foot(log, t2 + 100)
    flash = full_flash(tmp_path / "full.bin")                         # full: 73 pieces, nothing free, the bar all lit
    log = run(tmp_path, "pf", ["1400 shot", f"1500 enc {ENC['SELECT']} 72", "1700 shot"], 1800, flash=flash)
    assert count(log) == "73 PIECES" and lib_card(log, 0, 1499)["pos"] == "1/73" and foot(log)[-1] == "0 KB FREE"
    assert lib_card(log, 1500)["pos"] == "73/73" and picked(log, 1500) == ["q01"]
    first, last = bar_px("pf", 1400, 0)
    assert near(first, SUB) and near(last, SUB), (first, last)


def test_68_3_algorithm_moves_a_page_clamped_and_select_still_moves_one(tmp_path):
    lines, t = [], 100
    for k in range(1, 11):                                            # newest first: p10 .. p01
        l, t = push(t, tune(f"p{k:02}"))
        lines += l
    moves = [("ALGORITHM", 1), ("ALGORITHM", 1), ("ALGORITHM", 1), ("ALGORITHM", 1), ("ALGORITHM", -1), ("ALGORITHM", -2),
             ("SELECT", 1), ("SELECT", -1), ("SELECT", -1), ("ALGORITHM", 1), ("SELECT", 1)]
    lines += [f"{t + 100 * (i + 1)} enc {ENC[e]} {d}" for i, (e, d) in enumerate(moves)]
    end = t + 100 * (len(moves) + 1)
    lines.append(f"{end} btn {BTN['PLAY']}")
    log = run(tmp_path, "f1", lines, end + 300)
    got = []
    for i in range(len(moves) + 1):
        a, b = (t + 100 * i if i else 0), t + 100 * i + 99
        rows = lib_rows(log, a, b)
        got.append((lib_card(log, a, b)["pos"], [n for _, n in rows], picked(log, a, b)))
    p = [f"p{k:02}" for k in range(10, 0, -1)]
    assert got == [("1/10", p[0:4], ["p10"]),
                   ("5/10", p[4:8], ["p06"]),     # a page: the rows move with it, the pick on its row
                   ("9/10", p[6:10], ["p02"]),    # the last page: rows clamped, the pick lands where the card says
                   ("10/10", p[6:10], ["p01"]),   # clamped at the last
                   ("10/10", p[6:10], ["p01"]),   # (no wrap)
                   ("6/10", p[2:6], ["p05"]),     # back a page
                   ("1/10", p[0:4], ["p10"]),     # two back: clamped at the first
                   ("2/10", p[0:4], ["p09"]),     # SELECT: one by one, as before
                   ("1/10", p[0:4], ["p10"]),
                   ("1/10", p[0:4], ["p10"]),     # (SELECT clamps, as before)
                   ("5/10", p[4:8], ["p06"]),
                   ("6/10", p[4:8], ["p05"])], got
    assert lib_card(log, 0, t + 99)["hint"] == "ALGORITHM PAGE"                                     # its meaning on screen
    assert [txt for ms, y, x, c, txt in screen_raw(log) if ms >= end and y == UI.TITLE and not LEFT.fullmatch(txt)][-1] == "p05"   # PLAY opens it
    lines, t = [], 100                                                 # fewer than a page: to the last, to the first
    for n in ("a", "b", "c"):
        l, t = push(t, tune(n))
        lines += l
    lines += [f"{t + 100} enc {ENC['ALGORITHM']} 1", f"{t + 200} enc {ENC['ALGORITHM']} -1"]
    log = run(tmp_path, "f2", lines, t + 300)
    assert [lib_card(log, a, b)["pos"] for a, b in ((0, t + 99), (t + 100, t + 199), (t + 200, t + 299))] == ["1/3", "3/3", "1/3"]


def test_68_3_a_move_redraws_within_the_frame_budget(tmp_path):
    """a full library, 60 moves: each LIBRARY redraw (the rows, the card with its header read from flash) timed on this
    computer (HOST_UI_TIME; the host build has the address sanitizer on, so slower than plain -O1), well inside one audio
    half-buffer, 256 frames at 44.1 kHz = 5805 us: the main loop's pace (decision 95)"""
    flash = full_flash(tmp_path / "full.bin")
    lines = [f"{1400 + 20 * i} enc {ENC['SELECT' if i % 3 else 'ALGORITHM']} {1 if i < 30 else -1}" for i in range(60)]
    log = run(tmp_path, "perf", lines, 2700, flash=flash, env={"HOST_UI_TIME": "1"})
    us = [int(m[2]) for m in re.finditer(r"^ *(\d+) ms  UI LIBRARY (\d+) us$", log, re.M) if int(m[1]) >= 1400]
    assert len(us) >= 50, len(us)
    us.sort()
    print(f"LIBRARY move redraw: median {us[len(us) // 2]} us, max {us[-1]} us over {len(us)} moves (budget 5805 us)")
    assert us[-1] < 5805, us[-5:]


def test_68_4_odd_names_a_corrupt_entry_and_max_pieces_never_crash(tmp_path):
    odd = "~`^|\\{}[]<>!@#$%&*()_+=?"                                # 24 printable odd characters, no NUL
    data = [tune("good1", 2, 4, 900), tune(clean_name("x" * 64), 1, 1, 1200), b"not a piece at all" * 10]
    flash = flash_with(tmp_path / "odd.bin", [
        entry("good1", data[0], 1),
        entry(odd, tune("odd", 1, 2, 1200), 2),
        entry(b"ab\x01cd", tune("ab", 1, 1, 1200), 3),                 # a control character: the name ends there
        entry(b"\x01\x02\x7f", tune("ctl", 1, 1, 1200), 4),            # nothing printable: untitled
        entry("garbage", data[2], 5),                                  # a whole entry whose data is not a piece
        entry("tiny", b"F1P1", 6),                                     # shorter than a piece header
        entry("badhdr", tune("badhdr"), 7, hcrc_ok=False),             # header CRC wrong: not listed
        entry("baddata", tune("baddata"), 8, dcrc_ok=False),           # data CRC wrong: not listed
        entry(clean_name("x" * 64), data[1], 9),                       # fm1c cuts a 64-character name to 24
    ])
    lines = [f"{1500 + 100 * i} enc {ENC['SELECT']} 1" for i in range(6)] + \
            [f"2200 btn {BTN['PLAY']}", f"2500 btn {BTN['PLAY']}", f"2700 btn {BTN['HOME']}",   # good1 opens, plays, stops
             f"3000 enc {ENC['SELECT']} -4", f"3100 btn {BTN['PLAY']}", f"3300 btn {BTN['FX']}"]  # garbage: PLAY, FX
    log = run(tmp_path, "odd", lines, 3600, flash=flash)
    win = [((1400 + 100 * i) if i else 0, 1499 + 100 * i) for i in range(7)]
    names = [[n for _, n in lib_rows(log, a, b)] for a, b in win]
    seen = [picked(log, a, b)[0] for a, b in win]
    assert seen[0] == "x" * 24 or (seen[0].startswith("x" * 10) and seen[0].endswith("..")), seen
    assert seen[1:3] == ["tiny", "garbage"] and seen[3:5] == ["untitled", "ab"], seen
    assert seen[5].endswith("..") or seen[5] == odd, seen                                  # the odd one, cut to its box
    assert seen[6] == "good1" and count(log) == "7 PIECES", (seen, count(log))            # the two bad ones left out
    assert not any("bad" in n for rows in names for n in rows)
    cards = [lib_card(log, a, b) for a, b in win]
    assert figures(cards[0]) == want(1, 1, 1200) and figures(cards[6]) == want(2, 4, 900), cards
    assert cards[1]["unreadable"] and cards[2]["unreadable"] and cards[1]["pos"] == "2/7", cards[1:3]
    assert figures(cards[3]) == want(1, 1, 1200) and figures(cards[5]) == want(1, 2, 1200)
    assert "PLAYING" in foot(log, 2200, 2499), foot(log, 2200, 2499)                                 # good1 opens and plays
    assert picked(log, 3000, 3099) == ["garbage"] and lib_card(log, 3000, 3099)["unreadable"]
    chips = [t for ms, y, x, c, t in screen_raw(log) if ms >= 3100 and y in (UI.CHIP, UI.PCHIP) and x == 13]
    assert "PLAY" not in chips and foot(log, 3100, 3299) and foot(log, 3300)[-1] == "DELETE garbage? FX = YES", (chips, foot(log, 3100))
    full = full_flash(tmp_path / "full.bin")                          # max pieces: all the way and back, fast and slow
    lines = [f"{1400 + 10 * i} enc {ENC['ALGORITHM']} 1" for i in range(25)] + \
            [f"{1700 + 10 * i} enc {ENC['SELECT']} -1" for i in range(80)] + \
            [f"2600 enc {ENC['ALGORITHM']} 100", f"2700 enc {ENC['ALGORITHM']} -100"]
    log = run(tmp_path, "max", lines, 2900, flash=full)
    assert lib_card(log, 1400, 1699)["pos"] == "73/73" and picked(log, 1400, 1699) == ["q01"]
    assert lib_card(log, 1700, 2599)["pos"] == "1/73" and picked(log, 1700, 2599) == ["q73"]
    assert lib_card(log, 2600, 2699)["pos"] == "73/73" and lib_card(log, 2700)["pos"] == "1/73"
    assert figures(lib_card(log, 2700)) == want(1 + 73 % 8, 1 + 73 % 5, 600 + 730)
