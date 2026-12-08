"""Hotfix 2.0.2 (the user, 2026-12-08: "I ended up lib is full message but when I am trying to delete it is not
deleting and finally firmware got stuck"; "whenever user is pressing the save button it should keep saving on existing
song only but not to create another song in the library"; "keep some buffer space so that delete happens smoothly";
"do not make the user to feel like it is going to make the fm1 device brick"). SAVE saves over the song (one entry,
however often); HOLD SAVE keeps a copy; nothing changed: nothing written; a new song leaves 3 sectors free; the FULL
line says how to delete; SAFE MODE's words; each release starts with an empty library."""
import re
from conftest import APP
from test_evolve import EVOLVE, LOOP, BTN, seed
from test_new_song import run
from test_again import foot

SAVE = f"btn {BTN['SAVE']}"
S = BTN["SAVE"]


def puts(log):
    return re.findall(r"^LIB PUT (\d+)", log, re.M)


def test_202_1_save_many_times_one_song_in_the_library(tmp_path):
    """EVOLVE moving, SAVE eight times over 8 s: the library holds one song, its name the song's, never an EVO copy"""
    steps = EVOLVE + [(1500 + 1000 * i, SAVE) for i in range(8)] + [(9800, "btn 8"), (10100, "btn 8")]
    log, t0 = run(tmp_path, "hf1", steps, 10600)
    heads = [t for ms, y, x, c, t in __import__("conftest").screen_raw(log) if ms > t0 + 9800 and t.endswith(("SONG", "SONGS"))]
    assert heads and heads[-1].strip() == "1 SONG", heads[-3:]
    assert not re.search(r"EVOLVE SAVE", log) and "EVO 1" not in log
    said = foot(log, t0 + 1500, t0 + 9700)
    assert said.count("SAVED") >= 1, said


def test_202_2_save_with_nothing_changed_writes_nothing(tmp_path):
    log, t0 = run(tmp_path, "hf2", LOOP + [(1500, SAVE), (1900, SAVE), (2300, SAVE)], 2600)
    assert len(puts(log)) == 1, puts(log)
    said = foot(log, t0 + 1500, t0 + 2600)
    assert "SAVED" in said and said.count("SAVED") + said.count("ALREADY SAVED") >= 2, said


def test_202_3_hold_save_keeps_a_copy(tmp_path):
    steps = LOOP + [(1500, SAVE), (2000, f"btndown {S}"), (3200, f"btnup {S}"), (3500, f"btndown {S}"), (4700, f"btnup {S}")]
    log, t0 = run(tmp_path, "hf3", steps, 5000)
    assert len(puts(log)) == 2, puts(log)                       # (the song, one copy: the second hold, same moment)
    said = foot(log, t0 + 2000, t0 + 5000)
    assert any(t.startswith("COPY: ") and " COPY 1" in t for t in said) and "COPY ALREADY KEPT" in said, said


def test_202_4_a_new_song_leaves_three_sectors_free(tmp_path):
    """69 one-sector songs pushed: 4 free, a composed song is kept (LIBRARY NOW FULL); 70: 3 free, it is not, and the
    footer says how to delete"""
    for n, ok in ((69, True), (70, False)):
        log, t0 = run(tmp_path, f"hf4_{n}", LOOP + [(1500, SAVE)], 1900, pieces=[seed(f"S{k}") for k in range(n)])
        said = foot(log, t0 + 1500, t0 + 1900)
        assert ("SAVED: LIBRARY NOW FULL" in said) if ok else ("LIBRARY FULL: HOME, FX DELETES" in said and not puts(log)[n:]), said


def test_202_5_safe_mode_says_the_songs_are_safe():
    src = (APP / "firmware/src/recovery.c").read_text()
    for words in ("SAFE MODE", "YOUR SONGS ARE SAFE", "SWITCH OFF AND ON", "OPEN THE INSTALLER"):
        assert f'"{words}"' in src or f' {words}"' in src, words
    assert "USB RESCUE" not in src


def test_202_6_each_release_its_own_epoch():
    src = (APP / "tools/build.py").read_text()
    assert "-DDATA_EPOCH=" in src
    assert "DATA_EPOCH" in (APP / "firmware/src/lib.c").read_text() and "^ DATA_EPOCH" in (APP / "firmware/src/store.h").read_text()
