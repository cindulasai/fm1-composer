"""US-104 (the user, 2026-12-06: "when I compose one music and save it it doesnt save properly.. you need to ensure
that it works very very reliably"). A song composed on the FM-1 plays at once, in a loop; SAVE pressed then only said
`SAVES WHEN STOPPED`: a power cut lost it, and HOME asked `UNSAVED \xC2\xB7 HOME AGAIN: DROP IT`. Now SAVE keeps it at
once, playing or not, on every screen; it plays on. Each case ends in a power cycle (HOST_FLASH) and a USB pull."""
from conftest import UI
from test_ui import at
from test_link import host_bin  # noqa: F401  (a fixture)
from test_new_song import run, pulled
from test_again import TECHNO, foot
from test_surprise import title, loud

BTN = {"FX": 2, "EDIT": 6, "HOME": 8, "SAVE": 9, "LFO": 5, "PLAY": 12}


def kept(tmp_path, host_bin, flash):  # noqa: F811
    return pulled(tmp_path, host_bin, flash)


def test_104_1_save_while_playing_kept_at_once_survives_a_power_cut(tmp_path, host_bin):  # noqa: F811
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "save104a", TECHNO + [(1500, f"btn {BTN['SAVE']}")], 3000, flash=flash)
    assert "SAVED" in foot(log, t0 + 1500, t0 + 1600), foot(log, t0 + 1400, t0 + 3000)
    assert "SAVES WHEN STOPPED" not in foot(log, t0, t0 + 3000)
    assert loud("save104a", t0 + 1700, t0 + 2900) > 1000, "it plays on through the save"
    name = title(log, t0 + 300, t0 + 1400)[-1].rstrip(".")
    got = kept(tmp_path, host_bin, flash)                       # (the run's end: a power cut, the flash as it was)
    assert len(got) == 1 and next(iter(got)).startswith(name), (list(got), name)


def test_104_2_save_while_playing_then_home_no_question_nothing_lost(tmp_path, host_bin):  # noqa: F811
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "save104b", TECHNO + [(1500, f"btn {BTN['SAVE']}"), (1900, f"btn {BTN['HOME']}")], 2600, flash=flash)
    assert not [t for t in foot(log, t0 + 1500, t0 + 2600) if t.startswith("UNSAVED")]
    assert (UI.RIGHT, "1 PIECE") in at(log, t0 + 1900, t0 + 2600), "HOME went to the library, the song in it"
    assert len(kept(tmp_path, host_bin, flash)) == 1


def test_104_3_save_while_playing_on_fx_and_on_edit(tmp_path, host_bin):  # noqa: F811
    for screen in ("FX", "EDIT"):
        flash = tmp_path / f"{screen}.bin"
        log, t0 = run(tmp_path, f"save104c{screen}", TECHNO + [(1200, f"btn {BTN[screen]}"), (1500, f"btn {BTN['SAVE']}")], 2600,
                      flash=flash)
        assert "SAVED" in foot(log, t0 + 1500, t0 + 1600), (screen, foot(log, t0 + 1200, t0 + 2600))
        (tmp_path / screen).mkdir()
        assert len(kept(tmp_path / screen, host_bin, flash)) == 1, screen


def test_104_4_saved_twice_while_playing_still_one_piece_heard_throughout(tmp_path, host_bin):  # noqa: F811
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "save104d", TECHNO + [(1500, f"btn {BTN['SAVE']}"), (2000, f"btn {BTN['SAVE']}")], 3000, flash=flash)
    assert loud("save104d", t0 + 600, t0 + 1450) > 1000 and loud("save104d", t0 + 1550, t0 + 1950) > 1000
    assert loud("save104d", t0 + 2050, t0 + 2900) > 1000
    assert len(kept(tmp_path, host_bin, flash)) == 1


def test_104_5_library_full_while_playing_says_so_plays_on_and_home_still_asks(tmp_path, host_bin):  # noqa: F811
    from test_evolve import seed, Note
    from test_edit_ui import song           # (9 pieces of 32 KB and SEED fill the library, as test_88_6)
    big = [song([Note(i * 24, 60 + i % 12, 10, 90) for i in range(5322)], f"big{k}", bars=999) for k in range(9)]
    flash = tmp_path / "f.bin"
    log, t0 = run(tmp_path, "save104e", TECHNO + [(1500, f"btn {BTN['SAVE']}"), (2200, f"btn {BTN['HOME']}")], 2800,
                  pieces=[*big, seed()], flash=flash)
    assert [t for t in foot(log, t0 + 1500, t0 + 1700) if t.startswith("LIBRARY FULL")], foot(log, t0 + 1400, t0 + 1800)
    assert loud("save104e", t0 + 1700, t0 + 2150) > 1000, "it plays on"
    assert "UNSAVED \xC2\xB7 HOME AGAIN: DROP IT" in foot(log, t0 + 2200, t0 + 2800), "not kept, so not dropped without a word"
    assert len(kept(tmp_path, host_bin, flash)) == 10, "nothing written"


def test_104_7_the_users_steps_add_a_part_record_fx_save_home_save_play(tmp_path, host_bin):  # noqa: F811
    """the user's own steps (2026-12-06): a part added, notes recorded into it, its FX turned (VOLUME, BASS), SAVE,
    HOME, SAVE, PLAY: one piece, the original replaced, the new part's notes and FX all there after a power cycle"""
    from test_channels import run as ch_run, three, add_keys
    from conftest import run_host
    from test_ui import script
    from fm1c.piece import decode
    flash = tmp_path / "f.bin"
    rec = [(250, "btn 13")] + [(3000 + i * 250, f"keys {0x10 if i % 2 == 0 else 0}") for i in range(8)] + [(5200, "btn 13")]
    t = 5500
    steps = [*add_keys(0)] + rec + [(t, f"btn {BTN['FX']}"), (t + 100, "enc 2 -30"), (t + 200, "enc 4 6"),
                                    (t + 400, f"btn {BTN['SAVE']}"), (t + 600, f"btn {BTN['HOME']}"),
                                    (t + 800, f"btn {BTN['SAVE']}"), (t + 1000, f"btn {BTN['PLAY']}")]
    (log, _), t0 = ch_run(tmp_path, "save104g", three(), steps, t + 2000, flash=flash, play=True)
    assert "SAVED" in foot(log, t0 + t + 400, t0 + t + 500)               # kept at once, on FX, playing
    assert not [x for x in foot(log, t0 + t + 400, t0 + t + 2000) if x.startswith("UNSAVED")]
    got = kept(tmp_path, host_bin, flash)
    assert list(got) == ["three"], list(got)                               # the original replaced, not a second copy
    p = decode(got["three"])
    assert [c.role for c in p.channels] == ["lead", "bass", "pad", "drums"]
    assert len(p.channels[3].notes) >= 2 and p.channels[3].vol == 70, p.channels[3]   # its notes, its VOLUME
    back, _ = run_host(script(tmp_path, "save104g2", ["1500 btn 12", "1800 btn 2", "1900 enc 0 3"], 2600), env={"HOST_FLASH": str(flash)})
    cells = {x: txt for ms, y, x, c, txt in __import__("conftest").screen_raw(back) if ms >= 1900 and y == UI.FX_VAL}
    assert cells.get(2) == "70" and cells.get(122) == "+6", cells          # after a power cycle: VOLUME 70, BASS +6
