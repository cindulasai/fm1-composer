"""US-52: delete a piece from LIBRARY on the FM-1 (host mode). FX on the selected piece asks in the footer
(`DELETE name? FX = YES`), FX again deletes it from flash (`DELETED name`); any other input cancels and does nothing
else. The setlist and the open piece let go of it. (The power cut mid-delete: lib_test.c, test_52_4.)"""
from conftest import run_host, screen_full
from test_ui import script
from test_link import host_bin  # noqa: F401  (the fixture)
from test_new_song import fm1c
from test_setlist import lib, foot, BTN as SBTN

BTN = {**SBTN, "FX": 2, "SAVE": 9}
SELECT = 0
FX = f"btn {BTN['FX']}"


def rows(log, b=10 ** 9):
    """the LIBRARY list as last drawn by ms b: [(selected, name)]"""
    lines = [(ms, y, txt) for ms, y, x, _, txt in screen_full(log) if ms <= b and x == 4 and 28 <= y < 220 and (y - 28) % 20 == 0]
    if not lines:
        return []
    last = max(ms for ms, _, _ in lines)
    return [(t.startswith("> "), t[2:]) for ms, _, t in lines if ms == last]


def count(log, b=10 ** 9):
    """the header's piece count as last drawn by ms b ('' when empty)"""
    h = [txt for ms, y, x, _, txt in screen_full(log) if ms <= b and y == 4 and x == 128]
    return h[-1] if h else None


def names(log, b=10 ** 9):
    return [n for _, n in rows(log, b)]


def selected(log, b=10 ** 9):
    return [n for s, n in rows(log, b) if s]


def reboot(tmp_path, name, flash, lines=(), end=600):
    return run_host(script(tmp_path, name, list(lines), end), env={"HOST_FLASH": str(flash)})[0]


def test_52_1_fx_then_fx_deletes_and_it_stays_deleted(tmp_path):
    flash = tmp_path / "f.bin"
    (log, _), t0 = lib(tmp_path, "del1", [(0, FX), (300, FX)], 800, flash=flash)
    f = foot(log, t0, t0 + 299)
    assert f[-1] == "DELETE high? FX = YES", f
    assert count(log, t0 + 299) == "3 PIECES" and names(log, t0 + 299) == ["high", "mid", "low"]
    assert foot(log, t0 + 300)[-1] == "DELETED high"
    assert count(log) == "2 PIECES" and names(log) == ["mid", "low"] and selected(log) == ["mid"], rows(log)
    log = reboot(tmp_path, "del1b", flash)
    assert count(log) == "2 PIECES" and names(log) == ["mid", "low"]


def test_52_1_deleting_the_last_row_selects_the_one_before(tmp_path):
    (log, _), t0 = lib(tmp_path, "del2", [(0, f"enc {SELECT} 2"), (100, FX), (200, FX)], 600)
    assert foot(log, t0 + 100, t0 + 199)[-1] == "DELETE low? FX = YES"
    assert names(log) == ["high", "mid"] and selected(log) == ["mid"], rows(log)


def test_52_1_usb_delete_still_works(tmp_path, host_bin):
    flash = tmp_path / "f.bin"
    lib(tmp_path, "usb1", [], 300, flash=flash)
    port = f"exec:{host_bin} {flash}"
    lst = [l for l in fm1c("list", "--port", port).stdout.splitlines() if l.startswith("#")]
    mid = next(l.split()[0].lstrip("#") for l in lst if " mid " in l + " ")
    assert fm1c("delete", mid, "--port", port).returncode == 0
    after = [l for l in fm1c("list", "--port", port).stdout.splitlines() if l.startswith("#")]
    assert len(after) == len(lst) - 1 and not any(" mid " in l + " " for l in after)


def _cancel(tmp_path, name, what, end=900):
    flash = tmp_path / "f.bin"
    (log, _), t0 = lib(tmp_path, name, [(0, FX), (200, what)], end, flash=flash)
    assert foot(log, t0, t0 + 199)[-1] == "DELETE high? FX = YES"
    return log, t0, flash


def test_52_2_play_cancels_and_opens_nothing(tmp_path):
    log, t0, flash = _cancel(tmp_path, "can1", f"btn {BTN['PLAY']}")
    after = foot(log, t0 + 200)
    assert after[-1].endswith("KB FREE"), after
    assert "PLAYING" not in [t for ms, y, x, _, t in screen_full(log) if ms >= t0 + 200]
    assert count(reboot(tmp_path, "can1b", flash)) == "3 PIECES"


def test_52_2_select_cancels_and_does_not_move(tmp_path):
    log, t0, _ = _cancel(tmp_path, "can2", f"enc {SELECT} 1")
    assert foot(log, t0 + 200)[-1].endswith("KB FREE")
    assert selected(log) == ["high"] and count(log) == "3 PIECES", rows(log)


def test_52_2_arp_cancels_and_adds_nothing(tmp_path):
    log, t0, _ = _cancel(tmp_path, "can3", f"btn {BTN['ARP']}")
    after = foot(log, t0 + 200)
    assert after[-1].endswith("KB FREE") and not any(x.startswith("SET") for x in after), after


def test_52_2_a_key_cancels_then_one_fx_only_asks(tmp_path):
    flash = tmp_path / "f.bin"
    (log, _), t0 = lib(tmp_path, "can4", [(0, FX), (200, "keys 1"), (260, "keys 0"), (400, FX)], 900, flash=flash)
    assert foot(log, t0 + 200, t0 + 399)[-1].endswith("KB FREE")
    assert foot(log, t0 + 400)[-1] == "DELETE high? FX = YES"
    assert count(log) == "3 PIECES"
    assert count(reboot(tmp_path, "can4b", flash)) == "3 PIECES"


def test_52_3_a_deleted_piece_leaves_the_setlist(tmp_path):
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['ARP']}"), (50, f"enc {SELECT} 1"), (100, f"btn {BTN['ARP']}"),     # set: high, mid
             (200, f"enc {SELECT} -1"), (300, FX), (400, FX)]                                    # delete high
    (log, _), t0 = lib(tmp_path, "set1", steps, 800, flash=flash)
    assert foot(log, t0 + 400)[-1] == "DELETED high"
    log = reboot(tmp_path, "set1b", flash, [f"200 btn {BTN['SEQ']}"], 1500)
    f = foot(log, 200)
    assert "SET 1/1 mid" in f and not any("high" in x for x in f), f


def test_52_3_a_set_of_only_that_piece_becomes_empty(tmp_path):
    (log, _), t0 = lib(tmp_path, "set2", [(0, f"btn {BTN['ARP']}"), (100, FX), (200, FX), (300, f"btn {BTN['SEQ']}")], 800)
    f = foot(log, t0 + 200)
    assert f[0] == "DELETED high" and "SET IS EMPTY" in f, f


def test_52_3_the_open_piece_deleted_nothing_points_at_it(tmp_path):
    flash = tmp_path / "f.bin"
    steps = [(0, f"btn {BTN['PLAY']}"), (300, f"btn {BTN['HOME']}"), (500, FX), (600, FX),
             (800, f"btn {BTN['PLAY']}"), (1000, f"btn {BTN['SAVE']}"), (1200, f"btn {BTN['PLAY']}")]
    (log, _), t0 = lib(tmp_path, "open1", steps, 1600, flash=flash)
    assert foot(log, t0 + 600, t0 + 799)[-1] == "DELETED high"
    title = [t for ms, y, x, _, t in screen_full(log) if t0 + 800 <= ms < t0 + 1000 and y == 4 and x == 8]
    assert "mid" in title, title
    log = reboot(tmp_path, "open1b", flash)
    assert count(log) == "2 PIECES" and names(log) == ["mid", "low"]


def test_52_4_fx_on_an_empty_library(tmp_path):
    flash = tmp_path / "f.bin"
    log = reboot(tmp_path, "emp1", flash, ["200 " + FX, "300 " + FX, "400 " + FX], 700)
    f = [t for ms, y, x, _, t in screen_full(log) if ms >= 200 and y == 220]
    assert f and all(x == "LIBRARY IS EMPTY" for x in f), f
    assert "flash erase" not in log and "LIBRARY EMPTY" in log


def test_52_4_deleting_the_only_piece(tmp_path):
    flash = tmp_path / "f.bin"
    (log, _), t0 = lib(tmp_path, "only1", [(0, FX), (100, FX), (300, FX)], 700, names=("low",), flash=flash)
    f = foot(log, t0)
    assert f[:2] == ["DELETE low? FX = YES", "DELETED low"] and f[-1] == "LIBRARY IS EMPTY", f
    assert "LIBRARY EMPTY" in [t for ms, y, x, _, t in screen_full(log) if ms >= t0 + 100]
    log = reboot(tmp_path, "only1b", flash)
    assert "LIBRARY EMPTY" in log and not names(log)


def test_52_4_fx_three_times_deletes_one_then_asks(tmp_path):
    (log, _), t0 = lib(tmp_path, "three", [(0, FX), (100, FX), (200, FX)], 600)
    f = foot(log, t0)
    assert f[-2:] == ["DELETED high", "DELETE mid? FX = YES"], f
    assert count(log) == "2 PIECES" and names(log) == ["mid", "low"]


def test_52_4_long_names_keep_the_question_on_the_footer(tmp_path):
    import sys
    from conftest import APP
    sys.path.insert(0, str(APP / "tools"))
    from fm1c.piece import Channel, Note, Piece, encode
    from test_ui import push
    long = "A VERY LONG NAME OF A PIECE"[:24]
    l, t = push(100, encode(Piece(long, 1200, 384, [Channel("lead", [Note(0, 69, 90, 100)])], [], None)))
    log, _ = run_host(script(tmp_path, "long1", l + [f"{t + 50} {FX}"], t + 400))
    f = [x for ms, y, xx, _, x in screen_full(log) if ms >= t + 50 and y == 220]
    assert f[-1].endswith("? FX = YES") and f[-1].startswith("DELETE A VERY") and len(f[-1]) <= 30, f
