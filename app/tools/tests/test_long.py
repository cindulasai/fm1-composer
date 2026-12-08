"""US-47: a piece longer than 32 KB is received straight into the FM-1's flash (no 32 KB RAM copy), checked there and
kept as one LIBRARY entry: fm1c push / list / pull against COMPOSER's own transfer code and library (tests/xfer_host),
then LIBRARY in host mode on the same flash. (The frame-by-frame and power-cut cases: tests/xfer_test.c, lib_test.c.)
US-48: it plays, streamed from flash (play only): every note, sections, mutes / solos / tempo / macros; edits refused;
a live send or a set's next piece takes over from it. (Frame for frame and STREAM LATE: tests/player_test.c.)
US-49: fm1c convert and Studio's fit make such a piece whole (no 32 KB cut), and fm1c push checks the FM-1's free space.
US-63: a long piece fits whenever the free space adds up: the FM-1 tidies its library first (TIDYING LIBRARY).
US-64: deleting a long piece while it plays stops it first (STOPPED: <name> DELETED), then deletes it (decision 92)."""
import re
import struct, sys, zlib
from midifix import make_midi
from conftest import APP, UI, lib_card, lib_rows, run_host, screen_raw
from test_cli import fm1c
from test_engine import engine_fit, fm1c_fit, studio_cli  # noqa: F401  (studio_cli: the fixture)
from test_link import host_bin, port  # noqa: F401  (the fixtures)
from test_ui import push, script

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import LONG_MAX, MAX_TICKS, Channel, Note, Piece, Section, decode, encode  # noqa: E402

ROLES = ("lead", "counter", "chords", "pad", "bass", "drums", "percussion", "arp")


def long_piece(name="long", per=2550):
    """8 channels of `per` notes: 2550 -> 20,400 notes, 122,580 bytes (LIBRARY: 120 KB)"""
    chans = [Channel(r, [Note(i * 150, 36 + (i * 7 + k) % 60, 120, 90) for i in range(per)]) for k, r in enumerate(ROLES)]
    return encode(Piece(name, 1200, MAX_TICKS, chans), LONG_MAX)


def ids(port):
    return [int(l.split()[0][1:]) for l in fm1c("list", "--port", port).stdout.splitlines() if l.startswith("#")]


def test_47_2_push_then_pull_byte_for_byte_and_list_shows_its_size(tmp_path, port):
    data = long_piece()
    assert len(data) == 122580 and sum(len(c.notes) for c in decode(data, LONG_MAX).channels) == 20400
    f = tmp_path / "long.f1p"
    f.write_bytes(data)
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 0 and "pushed 1, verified 1" in r.stdout and "122580 bytes" in r.stdout, r.stdout + r.stderr
    r = fm1c("list", "--port", port)                                 # 47.1: fm1c list shows it with its size
    lines = r.stdout.splitlines()
    assert r.returncode == 0 and lines[0].split()[1] == "long" and lines[0].endswith("119.7 KB"), r.stdout
    assert lines[1].startswith("1 piece, ") and f"{(73 - 30) * 4} KB free" in lines[1], r.stdout   # one entry, 30 sectors
    out = tmp_path / "back.f1p"
    r = fm1c("pull", ids(port)[0], "-o", out, "--port", port)
    assert r.returncode == 0 and out.read_bytes() == data, r.stderr


def test_47_2_library_lists_it_120k_and_it_opens(tmp_path, port):
    flash = tmp_path / "flash.bin"
    f = tmp_path / "long.f1p"
    f.write_bytes(long_piece())
    assert fm1c("push", f, "--port", port).returncode == 0
    log, _ = run_host(script(tmp_path, "long1", ["1600 btn 12"], 2400), env={"HOST_FLASH": str(flash)})
    assert lib_rows(log)[0] == (True, "long"), lib_rows(log)
    card = lib_card(log, 0, 1599)                                                   # (US-68: its size on the card,
    assert card["kb"] == "120 KB" and card["tags"] == ["LONG"], card                # LONG beside its name)
    foot = [t for ms, y, x, c, t in screen_raw(log) if ms >= 1600 and y == UI.FOOT]
    assert foot and foot[-1] in ("PLAYING", "long \xb7 PLAY ONLY"), foot          # (US-48: it plays, streamed; US-110: named)


def test_47_3_longer_than_the_free_space_is_library_full_and_nothing_kept(tmp_path, port):
    files = []
    for n in ("one", "two", "three"):
        files.append(tmp_path / f"{n}.f1p")
        files[-1].write_bytes(long_piece(n))
    r = fm1c("push", *files, "--port", port)                          # 30 sectors each: the third finds 13
    assert r.returncode == 1 and "pushed 2, verified 2, refused 1" in r.stdout, r.stdout + r.stderr
    assert "three: not sent" in r.stderr, r.stderr                  # (US-49: checked against the free space first)
    lst = fm1c("list", "--port", port).stdout
    assert "three" not in lst and "2 pieces, 52 KB free" in lst, lst
    small = tmp_path / "small.f1p"                                   # what fits still goes in
    small.write_bytes(long_piece("small", 900))                       # 43,380 bytes: 11 sectors
    assert fm1c("push", small, "--port", port).returncode == 0
    assert "3 pieces, 8 KB free" in fm1c("list", "--port", port).stdout


def test_47_3_a_long_piece_while_playing_is_refused_nothing_kept(tmp_path, port, monkeypatch):
    f = tmp_path / "long.f1p"
    f.write_bytes(long_piece())
    monkeypatch.setenv("XFER_PLAYING", "1")
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 1 and "stop playback first" in r.stderr, r.stdout + r.stderr
    monkeypatch.delenv("XFER_PLAYING")
    assert "0 pieces, 292 KB free" in fm1c("list", "--port", port).stdout


def test_47_3_too_long_for_any_library_is_refused_before_sending(tmp_path, port):
    f = tmp_path / "huge.f1p"
    f.write_bytes(b"F1P1" + bytes(LONG_MAX))
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 2 and "is more than" in r.stderr and "Traceback" not in r.stderr, r.stderr


# ---- US-48: playing a long piece, streamed from flash ----
TRACE = '-DPL_TRACE(c,p,v)=printf("%u ms  ON %u %u %u\\n",(unsigned)fm1_ms,(unsigned)(c),(unsigned)(p),(unsigned)(v))'
BTN = {"OCT_DOWN": 0, "OCT_UP": 1, "SEL": 3, "LFO": 5, "EDIT": 6, "HOME": 8, "SAVE": 9, "ARP": 10, "SEQ": 11,
       "PLAY": 12, "REC": 13}
KNOB2, KNOB3 = 3, 4
STEP, TICK_MS = 6, 60000 / (300 * 96)            # a note every 6 ticks at 300 BPM


def pitch(i, k):
    return 36 + (i * 7 + k) % 60


def dense(name="dense", per=2550):
    """8 channels of `per` notes, one every 6 ticks, 300 BPM, sections A B C D, a silent bar at the end: 2550 ->
    20,400 notes, 122 KB, 32 s"""
    n = per * STEP + 384
    chans = [Channel(r, [Note(i * STEP, pitch(i, k), 3, 90) for i in range(per)]) for k, r in enumerate(ROLES)]
    secs = [Section(q * (n // 4) // 384 * 384, nm) for q, nm in enumerate("ABCD")]
    return encode(Piece(name, 3000, n, chans, secs), LONG_MAX)


def ons(log):
    """[(ms, channel, pitch, velocity)] of each note-on (TRACE)"""
    return [tuple(map(int, m)) for m in re.findall(r"^ *(\d+) ms  ON (\d+) (\d+) (\d+)$", log, re.M)]


def foot(log, a=0, b=1 << 30):
    return [t for ms, y, x, c, t in screen_raw(log) if a <= ms <= b and y == UI.FOOT]


def played(tmp_path, name, data, steps, end, flash=None):
    """data pushed, opened from LIBRARY and playing from t0; steps [(ms after t0, what)]: (log, t0)"""
    lines, t = push(100, data)
    t0 = t + 50
    lines += [f"{t0} btn {BTN['PLAY']}"] + [f"{t0 + ms} {w}" for ms, w in steps]
    log, _ = run_host(script(tmp_path, name, lines, int(t0 + end)), TRACE, env={"HOST_FLASH": str(flash)} if flash else None)
    return log, t0


def test_48_2_the_120k_piece_plays_to_its_end_every_note_play_only_shown(tmp_path):
    data = dense()
    assert len(data) > 120000
    log, t0 = played(tmp_path, "long48a", data, [], 2550 * STEP * TICK_MS + 500)   # (the silent bar: before it loops)
    on = ons(log)
    for k in range(8):
        ps = [p for ms, c, p, v in on if c == k]
        assert ps == [pitch(i, k) for i in range(2550)], (k, len(ps))             # every note, in order, none twice
    first = min(ms for ms, *_ in on)
    last = max(ms for ms, *_ in on)
    assert t0 <= first <= t0 + 20 and abs(last - first - 2549 * STEP * TICK_MS) < 15, (first, last)   # on time
    assert [f for f in foot(log) if f.endswith(" \xb7 PLAY ONLY")], foot(log)[:6]   # (US-110: with its name, on the footer)
    assert not [f for f in foot(log) if f.startswith("STREAM LATE")], foot(log)
    from conftest import playing_section
    pos = {t for ms, t in playing_section(log, t0)}                               # (US-109: the amber pill)
    assert set("ABCD") <= pos, ("it plays through its sections", pos)


def test_48_2_sections_launch_mutes_solos_tempo_and_macros_work(tmp_path):
    sect = dense()
    steps = [(1000, "keys 4"), (1040, "keys 0"),                                      # mute channel 2
             (2000, "keys 4"), (2040, "keys 0"),                                      # back on
             (2500, f"btndown {BTN['SEL']}"), (2520, "keys 16"), (2560, "keys 0"), (2580, f"btnup {BTN['SEL']}"),   # solo 3
             (3500, f"btndown {BTN['SEL']}"), (3520, "keys 16"), (3560, "keys 0"), (3580, f"btnup {BTN['SEL']}"),
             (4000, f"enc {KNOB2} -100"),                                             # 300 -> 200 BPM
             (5000, f"btndown {BTN['SEL']}"), (5020, f"enc {KNOB3} 50"), (5040, f"btnup {BTN['SEL']}"),   # ENERGY +50
             (6000, f"keys {1 << 16}"), (6040, "keys 0")]                            # launch D
    log, t0 = played(tmp_path, "long48b", sect, steps, 8000)
    on = ons(log)
    chans = lambda a, b: {c for ms, c, p, v in on if t0 + a <= ms <= t0 + b}
    assert 1 not in chans(1060, 1990) and 1 in chans(2060, 2400), "a mute silences its channel, then it plays again"
    assert chans(2600, 3490) == {2} and chans(3600, 3990) == set(range(8)), "a solo: only it"
    def gap(a, b):                                                                    # ms between channel 1's notes
        ms = [o[0] for o in on if o[1] == 0 and t0 + a <= o[0] <= t0 + b]
        return [y - x for x, y in zip(ms, ms[1:])]
    before, after = gap(3600, 3990), gap(4100, 4900)
    mean = lambda g: sum(g) / len(g)                                                  # (host mode stamps whole ms)
    assert 12 <= mean(before) <= 13 and 18 <= mean(after) <= 19.5, (before, after)   # 12.5 ms -> 18.75 ms a note
    assert {v for ms, c, p, v in on if t0 + 3600 <= ms <= t0 + 4900} == {90}
    assert {v for ms, c, p, v in on if t0 + 5100 <= ms <= t0 + 5900} == {127}, "ENERGY +50: 90 -> 127"
    from conftest import playing_section
    pos = playing_section(log, t0 + 6000)                                         # (US-109: the amber pill)
    d = [ms for ms, t in pos if t == "D"]
    assert d and d[0] <= t0 + 6000 + 1200 + 50, pos[:5]                               # at the next bar line (200 BPM)
    di = 3 * ((2550 * STEP + 384) // 4 // 384 * 384) // STEP                         # D's first note
    nxt = [p for ms, c, p, v in on if c == 0 and ms >= d[0] - 15][:3]
    assert pitch(di, 0) in nxt, (nxt, pitch(di, 0))


def test_48_3_edits_on_a_long_piece_are_refused_nothing_changed(tmp_path, port):
    data = dense()
    f = tmp_path / "dense.f1p"
    f.write_bytes(data)
    assert fm1c("push", f, "--port", port).returncode == 0
    flash = tmp_path / "flash.bin"
    tries = [(200, f"btn {BTN['PLAY']}"),                                             # stopped, then each edit
             (400, f"btn {BTN['EDIT']}"), (600, f"btn {BTN['LFO']}"), (800, f"btn {BTN['REC']}"),
             (1000, f"btndown {BTN['SEL']}"), (1020, f"btn {BTN['OCT_UP']}"), (1060, f"btnup {BTN['SEL']}"),
             (1200, f"btndown {BTN['SEL']}"), (1220, f"btn {BTN['OCT_DOWN']}"), (1260, f"btnup {BTN['SEL']}"),
             (1400, f"enc {KNOB3} 1"),
             (1600, f"btn {BTN['PLAY']}"), (1800, f"btn {BTN['EDIT']}"),                # and while playing
             (2000, f"btn {BTN['PLAY']}"), (2200, f"btn {BTN['SAVE']}"), (2400, f"btn {BTN['HOME']}")]
    log, _ = run_host(script(tmp_path, "long48c", ["100 btn 12"] + [f"{100 + ms} {w}" for ms, w in tries], 2800),
                      env={"HOST_FLASH": str(flash)})
    for ms, _ in tries[1:4] + [tries[5], tries[8], tries[10], tries[12]]:
        fs = foot(log, 100 + ms, 100 + ms + 150)
        assert fs and fs[-1] == "TOO LONG TO EDIT: PLAY ONLY", (ms, fs)
    chips = {t for ms, y, x, c, t in screen_raw(log) if y in (UI.CHIP, UI.PCHIP) and ms > 300}
    assert not chips & {"EDIT", "STEPS", "IN", "REC"}, chips                         # never left the PLAYER
    assert "UNSAVED \xb7 HOME AGAIN: DROP IT" not in foot(log) and lib_rows(log, 2500)[0] == (True, "dense")
    out = tmp_path / "back.f1p"
    assert fm1c("pull", ids(port)[0], "-o", out, "--port", port).returncode == 0 and out.read_bytes() == data
    assert "1 piece, " in fm1c("list", "--port", port).stdout                       # nothing added or changed


def test_48_3_a_live_send_of_a_short_piece_onto_a_long_one(tmp_path):
    from test_live_send import beta
    short = beta()
    lines, t = push(100, dense())
    t0 = t + 50
    more, _ = push(t0 + 1000, short)
    lines += [f"{t0} btn {BTN['PLAY']}"] + more + [f"{t0 + 3500} btn {BTN['EDIT']}"]
    log, _ = run_host(script(tmp_path, "long48d", lines, t0 + 4000), TRACE)
    live = [ms for ms, y, x, c, txt in screen_raw(log) if y == UI.FOOT and txt == "LIVE: beta"]
    assert live and live[0] < t0 + 2000 + 900, live                                  # at the long piece's next bar
    on = ons(log)
    assert {c for ms, c, p, v in on if live[0] + 50 <= ms <= t0 + 3400} == {0, 1, 2}, "beta's 3 channels play"
    assert not any(f.endswith("PLAY ONLY") for f in foot(log, live[0] + 1)), foot(log, live[0])   # (US-110: the footer)
    chips = [t for ms, y, x, c, t in screen_raw(log) if y in (UI.CHIP, UI.PCHIP) and ms >= t0 + 3500]
    assert "EDIT" in chips, "the short piece edits again"


def test_48_3_a_set_plays_a_long_piece_then_a_short_one(tmp_path):
    from test_setlist import tune
    lines, t = push(100, tune("mid"))
    more, t = push(t, dense("longset", 700))                                          # 33.8 KB, 8.75 s
    lines += more
    t0 = t + 50                                                                       # LIBRARY: longset, mid
    steps = [(0, f"btn {BTN['ARP']}"), (50, "enc 0 1"), (100, f"btn {BTN['ARP']}"), (200, f"btn {BTN['SEQ']}")]
    lines += [f"{t0 + ms} {w}" for ms, w in steps]
    log, _ = run_host(script(tmp_path, "long48e", lines, int(t0 + 200 + 700 * STEP * TICK_MS + 800 + 2500)), TRACE)
    fs = foot(log, t0 + 200)
    assert "SET 1/2 longset" in fs and "SET 2/2 mid" in fs and fs[-1] == "SET DONE", fs
    on = ons(log)
    assert [p for ms, c, p, v in on if v == 100] == [69] * 4, "then mid plays its 4 notes"



# ---- US-58: a set plays a long piece as its next song ----
SET_ADD = lambda n: [(k * 50, f"btn {BTN['ARP']}" if k % 2 == 0 else "enc 0 -1") for k in range(2 * n - 1)]


def set_run(tmp_path, name, pieces, secs, flash=None, extra=()):
    """pieces pushed in this order (LIBRARY newest first), added to a set oldest first, SEQ: (log, t0 at SEQ)"""
    lines, t = [], 100
    for p in pieces:
        more, t = push(t, p)
        lines += more
    t0 = t + 50
    steps = [(0, f"enc 0 {len(pieces) - 1}")] + [(50 + ms, w) for ms, w in SET_ADD(len(pieces))]
    seq = 50 + 50 * (2 * len(pieces) - 1) + 50
    lines += [f"{t0 + ms} {w}" for ms, w in steps] + [f"{t0 + seq} btn {BTN['SEQ']}"] + [f"{t0 + seq + ms} {w}" for ms, w in extra]
    log, _ = run_host(script(tmp_path, name, lines, int(t0 + seq + secs * 1000)), TRACE, env={"HOST_FLASH": str(flash)} if flash else None)
    return log, t0 + seq


def long_notes(on, a, b):
    """each channel's pitches (velocity 90: the long pieces) heard from a to b ms"""
    return [[p for ms, c, p, v in on if c == k and v == 90 and a <= ms <= b] for k in range(8)]


LONG_MS = (700 * STEP + 384) * TICK_MS                                               # dense(.., 700): 9.55 s
NEXT_MS = (700 * STEP + 384) // 384 * 384 * TICK_MS                                  # its last bar line: the switch


def test_58_1_a_set_short_long_short_plays_all_three_in_order(tmp_path):
    from test_setlist import tune
    log, t0 = set_run(tmp_path, "set58a", [tune("low"), dense("longset", 700), tune("mid")], 2 + LONG_MS / 1000 + 2 + 1.5)
    fs = foot(log, t0)
    assert "SET 1/3 low" in fs and "SET 2/3 longset" in fs and "SET 3/3 mid" in fs and fs[-1] == "SET DONE", fs
    assert not [f for f in fs if f.startswith(("SKIPPED", "STREAM LATE"))], fs
    on = ons(log)
    low = [ms for ms, c, p, v in on if v == 100 and p == 57]
    mid = [ms for ms, c, p, v in on if v == 100 and p == 69]
    assert len(low) == 4 and len(mid) == 4, (low, mid)
    first = min(ms for ms, c, p, v in on if v == 90)
    assert abs(first - (low[0] + 2000)) <= 15, (first, low[0])                      # at low's end: no gap, nothing lost
    for k, ps in enumerate(long_notes(on, first, mid[0])):
        assert ps == [pitch(i, k) for i in range(700)], (k, len(ps))                # every note, in order, none twice
    assert abs(mid[0] - (first + NEXT_MS)) <= 30, (mid[0], first)                   # then mid, at its last bar line


def test_58_2_two_long_pieces_back_to_back_play_both(tmp_path):
    log, t0 = set_run(tmp_path, "set58b", [dense("longa", 700), dense("longb", 700)], 2 * LONG_MS / 1000 + 1.5)
    fs = foot(log, t0)
    assert "SET 1/2 longa" in fs and "SET 2/2 longb" in fs and fs[-1] == "SET DONE", fs
    assert not [f for f in fs if f.startswith(("SKIPPED", "STREAM LATE"))], fs
    on = ons(log)
    first = min(ms for ms, *_ in on)
    for k, ps in enumerate(long_notes(on, first, first + 2 * LONG_MS + 500)):
        assert ps == [pitch(i, k) for i in range(700)] * 2, (k, len(ps))            # both, every note, in order
    b0 = [ms for ms, c, p, v in on if c == 0][700]                                  # the second's first note
    assert abs(b0 - (first + NEXT_MS)) <= 30, (b0, first)                           # the second at the first's last bar line


def test_58_2_a_long_next_piece_corrupted_or_deleted_before_its_turn_is_passed_over(tmp_path):
    from fm1c import link
    from test_setlist import tune, unreadable
    flash = tmp_path / "f.bin"
    set_run(tmp_path, "set58c", [tune("low"), dense("longbad", 700), tune("mid")], 0.1, flash)
    unreadable(flash, "longbad")
    log, _ = run_host(script(tmp_path, "set58d", ["200 btn " + str(BTN["SEQ"])], 5500), TRACE, env={"HOST_FLASH": str(flash)})
    fs = foot(log, 200)
    assert "SET 1/3 low" in fs and "SKIPPED longbad" in fs and "SET 3/3 mid" in fs and fs[-1] == "SET DONE", fs
    assert [p for ms, c, p, v in ons(log)] == [57] * 4 + [69] * 4, "low, then mid: nothing of the bad one"
    flash = tmp_path / "g.bin"                                                       # deleted while low plays its bar 1
    set_run(tmp_path, "set58e", [tune("low", 2), dense("longgone", 700), tune("mid")], 0.1, flash)
    gone = link.frame(6, struct.pack("<I", 1)).hex()                                 # (ids from 0: low, longgone, mid)
    log, _ = run_host(script(tmp_path, "set58f", ["200 btn " + str(BTN["SEQ"]), f"700 sysex {gone}"], 7500), TRACE,
                      env={"HOST_FLASH": str(flash)})
    fs = foot(log, 200)
    assert "SET 1/3 low" in fs and "SET 3/3 mid" in fs and fs[-1] == "SET DONE", fs
    assert [p for ms, c, p, v in ons(log)] == [57] * 8 + [69] * 4, "low, then mid"


def ten_minutes(tmp_path):
    """a 10-minute, 8-part arrangement: 300 bars at 120 BPM, every part on every 8th (19,200 notes, ~115 KB)"""
    parts = [(f"{r} – inst.{r}", 9 if r == "drums" else k, [(240 * i, 36 + k * 6 + i % 5, 200, 90) for i in range(2400)])
             for k, r in enumerate(("lead", "counter", "chords", "pad", "bass", "drums", "arp", "drone"))]
    return make_midi(tmp_path / "ten.mid", parts)


def test_49_1_convert_a_10_minute_8_part_arrangement_whole(tmp_path):
    out = tmp_path / "ten.f1p"
    r = fm1c("convert", ten_minutes(tmp_path), "-o", out)
    assert r.returncode == 0, r.stderr
    data = out.read_bytes()
    p = decode(data, LONG_MAX)
    assert len(data) > 32768 and len(p.channels) == 8 and p.len_ticks == 300 * 384, r.stdout
    assert sum(len(c.notes) for c in p.channels) == 19200, r.stdout               # no notes cut
    assert "cut to" not in r.stdout and "32 KB" not in r.stdout, r.stdout


def test_49_1_studio_fits_it_whole_as_fm1c_does(studio_cli, tmp_path):   # noqa: F811
    mid = ten_minutes(tmp_path)
    want, got = fm1c_fit(mid, "ten", 6), engine_fit(studio_cli, mid, "ten", 6, tmp_path)
    assert want and got == want and len(got[0]) > 32768 and "8 channels, 19200 notes" in got[1] and "cut to" not in got[1], got


def test_49_2_over_the_free_space_names_both_sizes_and_nothing_is_sent(tmp_path, port):
    files = []
    for n in ("one", "two"):
        files.append(tmp_path / f"{n}.f1p")
        files[-1].write_bytes(long_piece(n))
    assert fm1c("push", *files, "--port", port).returncode == 0                   # 60 sectors of 73: 52 KB free
    assert "2 pieces, 52 KB free" in fm1c("list", "--port", port).stdout
    f = tmp_path / "three.f1p"
    f.write_bytes(long_piece("three"))
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 1 and "pushed 0, verified 0, refused 1" in r.stdout, r.stdout + r.stderr
    assert "three: not sent — 122580 bytes (119.7 KB) is more than the 52 KB free" in r.stderr, r.stderr
    edge = tmp_path / "edge.f1p"                       # 52 KB of piece + its 64-byte header: 14 sectors, one too many
    edge.write_bytes(long_piece("edge", 1105))
    assert 13 * 4096 - 64 < len(edge.read_bytes()) <= 13 * 4096
    r = fm1c("push", edge, "--port", port)
    assert r.returncode == 1 and "edge: not sent" in r.stderr, r.stdout + r.stderr
    assert "2 pieces, 52 KB free" in fm1c("list", "--port", port).stdout          # nothing kept


def test_49_2_over_999_bars_is_refused_as_before(tmp_path, port):
    b = bytearray(long_piece("bars"))
    struct.pack_into("<I", b, 12, MAX_TICKS + 384)                                # 1000 bars
    struct.pack_into("<I", b, len(b) - 4, zlib.crc32(b[:-4]) & 0xFFFFFFFF)
    f = tmp_path / "bars.f1p"
    f.write_bytes(bytes(b))
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 2 and "bad header" in r.stderr and "Traceback" not in r.stderr, r.stderr
    assert "0 pieces, 292 KB free" in fm1c("list", "--port", port).stdout


# ---- US-63: a long piece fits whenever the free space adds up ----
def fragment(port):
    """24 small pieces (1 sector each) with a 2-sector one after each, those deleted: 49 sectors free (196 KB), no run
    longer than 2: {id: bytes} of the small ones"""
    from fm1c import link
    p = link.ExecPort(port[len("exec:"):])
    lk, small = link.Link(p, timeout=5), {}
    try:
        for i in range(24):
            data = long_piece(f"s{i}", 10 + i)
            assert len(data) <= 4096 - 64 and 4096 - 64 < len(long_piece(f"m{i}", 120)) <= 2 * 4096 - 64
            how, pid = lk.put(data)
            small[pid] = data
            how, mid = lk.put(long_piece(f"m{i}", 120))
            lk.delete(mid)
        info = lk.info()
        assert info["free"] == 49 * 4096 and info["room"] == 49 * 4096 - 64 and info["version"] == 2, info
    finally:
        p.close()
    return small


def all_back(port, small):
    from fm1c import link
    p = link.ExecPort(port[len("exec:"):])
    try:
        lk = link.Link(p, timeout=5)
        return all(lk.get(pid, len(d)) == d for pid, d in small.items()) and len(lk.list()) >= len(small)
    finally:
        p.close()


def test_63_3_fragmented_then_a_long_push_tidies_and_is_stored(tmp_path, port):
    small = fragment(port)
    data = long_piece()                                               # 30 sectors: only after tidying
    f = tmp_path / "long.f1p"
    f.write_bytes(data)
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 0 and "pushed 1, verified 1" in r.stdout, r.stdout + r.stderr
    lines = fm1c("list", "--port", port).stdout.splitlines()
    assert lines[0].split()[1] == "long" and lines[-1].startswith("25 pieces, ") and f"{19 * 4} KB free" in lines[-1], lines
    assert [l.split()[1] for l in lines[1:25]] == [f"s{i}" for i in reversed(range(24))], "LIBRARY's order kept"
    out = tmp_path / "back.f1p"
    assert fm1c("pull", ids(port)[0], "-o", out, "--port", port).returncode == 0 and out.read_bytes() == data
    assert all_back(port, small), "every small piece byte for byte, its id kept"
    log, _ = run_host(script(tmp_path, "tidy63a", [], 1600), env={"HOST_FLASH": str(tmp_path / "flash.bin")})
    assert lib_rows(log)[0] == (True, "long"), lib_rows(log)                  # LIBRARY shows it


def test_63_3_library_says_tidying_while_it_moves_pieces(tmp_path, port):
    small = fragment(port)
    lines, t = push(1500, long_piece())
    log, _ = run_host(script(tmp_path, "tidy63b", lines, t + 600), env={"HOST_FLASH": str(tmp_path / "flash.bin")})
    fs = [t for ms, y, _, _, t in screen_raw(log) if ms >= 1500 and y == UI.LIB_STATUS]
    assert "TIDYING LIBRARY" in fs and fs[-1] == "", fs                         # blank when tidying finishes
    assert lib_rows(log, 1500)[0] == (True, "long"), lib_rows(log, 1500)
    assert all_back(port, small) and "25 pieces, " in fm1c("list", "--port", port).stdout


def test_63_3_while_playing_a_push_that_needs_tidying_is_refused_nothing_changed(tmp_path, port, monkeypatch):
    fragment(port)
    flash = tmp_path / "flash.bin"
    before = flash.read_bytes()
    f = tmp_path / "long.f1p"
    f.write_bytes(long_piece())
    monkeypatch.setenv("XFER_PLAYING", "1")
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 1 and "stop playback first" in r.stderr, r.stdout + r.stderr
    assert flash.read_bytes() == before, "nothing moved, nothing written"


def test_63_3_gaps_too_small_to_gather_are_refused_before_sending_and_say_why(tmp_path, port):
    from fm1c import link
    p = link.ExecPort(port[len("exec:"):])
    try:                                                              # 2-sector pieces, 1-sector gaps between
        lk = link.Link(p, timeout=5)
        for i in range(24):
            lk.put(long_piece(f"m{i}", 120))
            lk.delete(lk.put(long_piece(f"s{i}", 10))[1])
        info = lk.info()
    finally:
        p.close()
    assert info["free"] == 25 * 4096 and info["room"] == 2 * 4096 - 64, info      # (the last gap and the free sector)
    f = tmp_path / "long.f1p"
    f.write_bytes(long_piece("long", 900))                            # 43 KB: under the 100 KB free, over the room
    r = fm1c("push", f, "--port", port)
    assert r.returncode == 1 and "pushed 0, verified 0, refused 1" in r.stdout, r.stdout + r.stderr
    assert "long: not sent" in r.stderr and "100 KB free, but in gaps too small to gather" in r.stderr \
        and "biggest piece it takes is 7.9 KB" in r.stderr, r.stderr
    assert "24 pieces, 100 KB free" in fm1c("list", "--port", port).stdout


def test_63_4_precheck_names_both_sizes_and_sends_nothing(tmp_path, monkeypatch, capsys):
    from fm1c import cli, link
    from test_link import Fake
    f = tmp_path / "long.f1p"
    f.write_bytes(long_piece())                                       # 122,580 bytes: 30 sectors
    def run(ver, free, room):
        info = link.frame(0x41, bytes([ver, 0]) + struct.pack("<II", free, room) + bytes([0]))
        fake = Fake(lambda c, k: info if c == 1 else None)
        fake.close = lambda: None
        monkeypatch.setattr(cli.linkmod, "open_port", lambda name: fake)
        rc = cli.main(["push", str(f), "--port", "x", "--timeout", "0.05"])
        return rc, fake.sent, capsys.readouterr()
    rc, sent, out = run(2, 29 * 4096, 29 * 4096 - 64)                 # over the free space: as before (US-49)
    assert rc == 1 and 3 not in sent and "122580 bytes (119.7 KB) is more than the 116 KB free" in out.err, (sent, out)
    rc, sent, out = run(2, 49 * 4096, 20 * 4096 - 64)                 # under it, over what can be gathered
    assert rc == 1 and 3 not in sent and "196 KB free, but in gaps too small to gather" in out.err, (sent, out)
    rc, sent, out = run(1, 49 * 4096, 32768)                          # an FM-1 before US-63 (room: up to 32 KB): sent
    assert 3 in sent, (sent, out)


# ---- US-64: deleting a long piece while it plays (decision 92) ----
def delete_frame(pid):
    from fm1c import link
    return f"sysex {link.frame(6, struct.pack('<I', pid)).hex()}"


def after(on, t):
    """note-ons later than the audio block after t ms (host mode stamps whole ms)"""
    return [o for o in on if o[0] > t + 1]


def test_64_1_fm1c_delete_of_the_playing_long_piece_stops_it_then_deletes_it(tmp_path, host_bin):
    flash = tmp_path / "f.bin"
    log, t0 = played(tmp_path, "del64a", dense(), [(2000, delete_frame(0)), (2600, f"btn {BTN['PLAY']}"),
                                                   (3000, f"btn {BTN['HOME']}")], 3500, flash)
    on = ons(log)
    assert [o for o in on if t0 + 1500 <= o[0] <= t0 + 2000], "it was playing"
    assert not after(on, t0 + 2000), after(on, t0 + 2000)[:5]                    # nothing after the stop; PLAY: nothing
    fs = foot(log, t0 + 2000, t0 + 2599)
    assert fs and fs[-1] == "STOPPED: dense DELETED", fs
    assert foot(log, t0 + 2600, t0 + 2999)[-1] == "DELETED: OPEN ANOTHER", foot(log, t0 + 2600)   # PLAY: says why not
    assert lib_rows(log, t0 + 3000) == [], lib_rows(log, t0 + 3000)               # LIBRARY: gone
    assert "0 pieces, 292 KB free" in fm1c("list", "--port", f"exec:{host_bin} {flash}").stdout


def test_64_1_a_sets_long_next_piece_deleted_once_armed_is_passed_over(tmp_path):
    from test_setlist import tune
    log, t0 = set_run(tmp_path, "del64b", [tune("low", 2), dense("longgone", 700), tune("mid")], 7.5,
                      extra=[(3000, delete_frame(1))])                            # low's bar 2: longgone armed
    fs = foot(log, t0)
    assert "SET 1/3 low" in fs and "SET 3/3 mid" in fs and fs[-1] == "SET DONE", fs
    assert [p for ms, c, p, v in ons(log)] == [57] * 8 + [69] * 4, "low, then mid: nothing of the deleted one"


def test_64_2_library_delete_of_the_long_piece_just_playing(tmp_path):
    from test_setlist import tune
    lines, t = push(100, tune("low"))
    more, t = push(t, dense())
    t0 = t + 50                                                                   # LIBRARY: dense (picked), low
    steps = [(0, "PLAY"), (1500, "HOME"), (1800, "FX"), (2100, "FX"), (2400, "PLAY")]
    btn = {**BTN, "FX": 2}
    lines += more + [f"{t0 + ms} btn {btn[w]}" for ms, w in steps]
    log, _ = run_host(script(tmp_path, "del64c", lines, t0 + 3500), TRACE)
    on = ons(log)
    assert [o for o in on if o[3] == 90 and t0 + 1000 <= o[0] <= t0 + 1500], "dense was playing"
    assert not [o for o in after(on, t0 + 1500) if o[0] < t0 + 2400], "HOME stopped it: nothing until PLAY"
    assert {(p, v) for ms, c, p, v in after(on, t0 + 2400)} == {(57, 100)}, "then low only: nothing of dense"
    fs = [t for ms, y, x, c, t in screen_raw(log) if t0 + 1500 <= ms <= t0 + 2399 and y == UI.LIB_STATUS and x == 4]   # (v2.0.0: its message row)
    assert "DELETE dense? FX = YES" in fs and fs[-1] == "DELETED dense", fs
    assert lib_rows(log, t0 + 2100, t0 + 2399) == [(True, "low")], lib_rows(log, t0 + 2100, t0 + 2399)


def test_64_3_delete_then_a_new_long_push_reusing_its_sectors_never_plays_as_the_old(tmp_path, host_bin):
    flash = tmp_path / "f.bin"
    chans = [Channel(r, [Note(i * STEP, 40 + (i + k) % 30, 3, 66) for i in range(3700)]) for k, r in enumerate(ROLES)]
    fresh = encode(Piece("fresh", 3000, 3700 * STEP + 384, chans), LONG_MAX)       # velocity 66: any note of it shows
    assert len(fresh) > 43 * 4096                                                 # (more than the 43 sectors dense left)
    lines, t = push(2100, fresh)
    steps = [(2000, delete_frame(0))] + [(int(l.split()[0]), " ".join(l.split()[1:])) for l in lines] + \
            [(t + 100, f"btn {BTN['PLAY']}"), (t + 600, f"btn {BTN['HOME']}")]
    log, t0 = played(tmp_path, "del64d", dense(), steps, t + 1200, flash)
    on = ons(log)
    assert not after(on, t0 + 2000) and not [o for o in on if o[3] == 66], after(on, t0 + 2000)[:5]
    assert "STOPPED: dense DELETED" in foot(log, t0 + 2000), foot(log, t0 + 2000)
    assert lib_rows(log, t0 + t + 600) == [(True, "fresh")], lib_rows(log, t0 + t + 600)
    b, heads, i = flash.read_bytes(), {}, 0
    while (i := b.find(b"LIB1", i)) >= 0:                                         # {name: (first sector, end, dead)}
        ln, dead = struct.unpack_from("<I", b, i + 16)[0], struct.unpack_from("<I", b, i + 48)[0]
        heads[b[i + 24:i + 48].rstrip(b"\0").decode()] = (i // 4096, (i + 64 + ln + 4095) // 4096, dead != 0xFFFFFFFF)
        i += 4
    assert heads["dense"][2] and not heads["fresh"][2], heads                     # the old one dead, the new one live
    assert heads["fresh"][0] < heads["dense"][1], heads                           # in sectors that were the old one's
    port = f"exec:{host_bin} {flash}"
    out = tmp_path / "back.f1p"
    assert fm1c("pull", ids(port)[0], "-o", out, "--port", port).returncode == 0 and out.read_bytes() == fresh
