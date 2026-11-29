"""US-47: a piece longer than 32 KB is received straight into the FM-1's flash (no 32 KB RAM copy), checked there and
kept as one LIBRARY entry: fm1c push / list / pull against COMPOSER's own transfer code and library (tests/xfer_host),
then LIBRARY in host mode on the same flash. (The frame-by-frame and power-cut cases: tests/xfer_test.c, lib_test.c.)"""
import sys
from conftest import APP, UI, lib_rows, run_host, screen_raw
from test_cli import fm1c
from test_link import host_bin, port  # noqa: F401  (the fixtures)
from test_ui import script

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import LONG_MAX, MAX_TICKS, Channel, Note, Piece, decode, encode  # noqa: E402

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


def test_47_2_library_lists_it_120k_and_opening_it_refuses_cleanly(tmp_path, port):
    flash = tmp_path / "flash.bin"
    f = tmp_path / "long.f1p"
    f.write_bytes(long_piece())
    assert fm1c("push", f, "--port", port).returncode == 0
    log, _ = run_host(script(tmp_path, "long1", ["1600 btn 12"], 2400), env={"HOST_FLASH": str(flash)})
    assert lib_rows(log)[0] == (True, "long"), lib_rows(log)
    sizes = [t for ms, y, x, c, t in screen_raw(log) if y == UI.lib(0) + 2 and x >= 180]
    assert "120 KB" in sizes, sizes
    foot = [t for ms, y, x, c, t in screen_raw(log) if ms >= 1600 and y == UI.FOOT]
    assert foot and foot[-1] == "TOO LONG TO PLAY YET", foot                      # (US-48 plays it); no crash
    assert lib_rows(log)[0] == (True, "long")                                     # still LIBRARY


def test_47_3_longer_than_the_free_space_is_library_full_and_nothing_kept(tmp_path, port):
    files = []
    for n in ("one", "two", "three"):
        files.append(tmp_path / f"{n}.f1p")
        files[-1].write_bytes(long_piece(n))
    r = fm1c("push", *files, "--port", port)                          # 30 sectors each: the third finds 13
    assert r.returncode == 1 and "pushed 2, verified 2, refused 1" in r.stdout, r.stdout + r.stderr
    assert "three: refused — library full" in r.stderr, r.stderr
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
