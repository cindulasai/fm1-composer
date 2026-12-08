"""US-11: the EDIT screen through host mode: pieces pushed over SysEx, then buttons, encoders and note keys from a
script; asserted on the screen text, the piano roll's pixels (screenshots), the sound, and the saved piece read back
with the real fm1c."""
import shutil, struct, sys
from conftest import APP, UI, knob_bars, run_host, screen, screen_full, wav_frames
from test_ui import push, script, at, rms, shot, catalog
from test_link import host_bin  # noqa: F401  (the fixture: xfer.c + lib.c on this computer)
from test_cli import fm1c

sys.path.insert(0, str(APP / "tools"))
from fm1c.piece import Piece, Channel, Note, encode, decode  # noqa: E402

BTN = {"OCT-": 0, "OCT+": 1, "FX": 2, "EDIT": 6, "HOME": 8, "SAVE": 9, "PLAY": 12}
ENC = {"SELECT": 0, "ALGORITHM": 1, "KNOB1": 2, "KNOB2": 3, "KNOB3": 4, "PRESETS": 6}   # (US-98)
TWO = [Note(0, 60, 24, 100), Note(96, 64, 48, 90)]


def song(notes=TWO, name="song", bars=4, extra=()):
    return encode(Piece(name, 1200, bars * 384, [Channel("lead", list(notes)), *extra]))


def cell(img, col, pitch, low=53):
    """the colour in the middle of the roll's cell (step col, pitch)"""
    return img.getpixel((24 + col * 13 + 6, 26 + (low + 26 - pitch) * 6 + 3))


def info(log, a=0, b=1 << 30):
    """the cursor's note as each knob bar in [a, b] shows it: "C4  LEN 1/16  VEL 100" (NOTE, LENGTH, VEL)"""
    return [f"{k[3][1]}  LEN {k[1][1]}  VEL {k[2][1]}" for k in knob_bars(log, a, b)]


def amber(px):                          # (US-55: a lead's notes, its role's orange)
    return px[0] > 200 and 130 < px[1] < 200 and px[2] < 60


def run(tmp_path, pieces, steps, end, name=None, env=None):
    """push pieces, open the first listed (newest), stop it, EDIT; then steps [(ms after, what)]: (log, wav), t0"""
    lines, t = [], 100
    for p in pieces:
        l, t = push(t, p)
        lines += l
    lines += [f"{t + 50} btn {BTN['PLAY']}", f"{t + 150} btn {BTN['PLAY']}", f"{t + 250} btn {BTN['EDIT']}"]
    t0 = t + 300
    lines += [f"{t0 + ms} {what}" for ms, what in steps]
    return run_host(script(tmp_path, name or tmp_path.name, lines, t0 + end), env=env), t0


def key(ms, k, hold=60):
    return [(ms, f"keys {1 << k}"), (ms + hold, "keys 0")]


def test_11_1_edit_shows_the_channel_as_a_piano_roll(tmp_path):
    edge = Note(336, 67, 49, 90)                                        # ends on the page's last tick + 1
    (log, _), t0 = run(tmp_path, [song(TWO + [edge])], [(50, "shot")], 100)
    assert (4, "1 LEAD") in at(log, t0 - 50) and (UI.RIGHT, "BAR 1  1/16") in at(log, t0 - 50)
    img = shot(tmp_path.name, t0 + 50)
    assert amber(cell(img, 14, 67)) and amber(cell(img, 15, 67))
    assert img.getpixel((24 + 16 * 13 + 2, 26 + (79 - 67) * 6 + 3)) == (0, 0, 0)      # nothing past step 16 (C_BG)
    assert img.getpixel((24 + 3 * 13 + 6, 26 + (79 - 61) * 6 + 3)) == (24, 24, 32)    # C#4: a black-key row (C_CARD)
    assert img.getpixel((24 + 3 * 13 + 6, 26 + (79 - 62) * 6 + 3)) == (0, 0, 0)       # D4: white
    assert img.getpixel((10, 26 + (79 - 60) * 6 + 3)) == (82, 93, 106) and img.getpixel((10, 26 + (79 - 62) * 6 + 3)) == (0, 0, 0)
    assert amber(cell(img, 0, 60)) and amber(cell(img, 4, 64)) and amber(cell(img, 5, 64))   # 1/8 = 2 steps
    assert not amber(cell(img, 1, 60)) and not amber(cell(img, 6, 64)) and not amber(cell(img, 0, 61))
    assert "C4  LEN 1/16  VEL 100" in info(log, t0 - 50)


def test_11_2_keys_add_and_remove_notes_cursor_grid_octave(tmp_path):
    steps = [*key(100, 9), (300, "shot"), *key(400, 9), (600, "shot"),
             (700, f"enc {ENC['SELECT']} 2"), *key(800, 9), (1000, "shot"),
             (1100, f"enc {ENC['KNOB1']} 1"), (1200, f"btn {BTN['OCT+']}"), (1300, f"enc {ENC['SELECT']} -1"),
             *key(1400, 0), (1600, "shot")]
    (log, wav), t0 = run(tmp_path, [song()], steps, 1700)
    a, b, c, d = (shot(tmp_path.name, t0 + ms) for ms in (300, 600, 1000, 1600))
    assert amber(cell(a, 0, 62)) and not amber(cell(b, 0, 62))         # the D4 key: added, then removed
    assert amber(cell(b, 0, 60))                                        # the note already there stays
    assert amber(cell(c, 2, 62)) and not amber(cell(c, 0, 62))          # two steps on
    f = wav_frames(wav)
    s = (t0 + 100) / 1000
    assert rms(f, s, s + 0.05) > 300 and rms(f, s - 0.1, s - 0.02) < 50  # the new note is heard as it goes in
    assert (UI.RIGHT, "BAR 1  1/8") in at(log, t0 + 1100, t0 + 1199)
    assert amber(cell(d, 0, 65, low=65))                                # an octave up: F3 key = F4, at step 0 of 1/8
    assert "C4  LEN 1/16  VEL 100" in info(log, t0 + 1400)          # (the step's first note, C4 before F4)


def test_11_3_length_velocity_and_undo(tmp_path):
    steps = [(100, f"enc {ENC['SELECT']} 4"), (200, f"enc {ENC['KNOB2']} 1"), (300, f"enc {ENC['KNOB3']} -2"),
             (400, f"btn {BTN['FX']}"), (500, f"btn {BTN['FX']}"), (600, f"btn {BTN['FX']}")]
    (log, _), t0 = run(tmp_path, [song()], steps, 700)
    assert "E4  LEN 1/8  VEL 90" in info(log, t0 + 100, t0 + 199)
    assert "E4  LEN 72T  VEL 90" in info(log, t0 + 200, t0 + 299)
    assert "E4  LEN 72T  VEL 82" in info(log, t0 + 300, t0 + 399)
    assert "E4  LEN 72T  VEL 90" in info(log, t0 + 400, t0 + 499) and (UI.FOOT, "UNDONE") in at(log, t0 + 400, t0 + 499)
    assert "E4  LEN 1/8  VEL 90" in info(log, t0 + 500, t0 + 599)
    assert (UI.FOOT, "NOTHING TO UNDO") in at(log, t0 + 600)
    assert (4, "1 LEAD *") in at(log, t0 + 200)                    # unsaved edits are marked


def test_11_4_save_replaces_the_piece_and_keeps_the_choices(tmp_path, host_bin):
    names = catalog(tmp_path)
    flash = str(tmp_path / "flash.bin")
    steps = [(50, f"btn {BTN['HOME']}"), (100, f"enc {ENC['ALGORITHM']} 1"), *key(130, 0), (200, f"btn {BTN['EDIT']}"),
             *key(300, 9), (500, f"btn {BTN['SAVE']}")]
    (log, _), t0 = run(tmp_path, [song()], steps, 900, name="esave1", env={"HOST_FLASH": flash})
    assert (UI.FOOT, "SAVED") in at(log, t0 + 500)
    turned = [txt for ms, y, x, c, txt in screen_full(log) if t0 + 100 <= ms < t0 + 200 and y == 211 and txt][-1]   # (US-109:
    (fx, _), f0 = run(tmp_path, [song()], [(50, f"btn {BTN['HOME']}"), (100, "btn 2")], 400, name="esave1fx")      # the card; the first sound on FX)
    first = [txt for ms, y, x, c, txt in screen_full(fx) if ms >= f0 + 100 and y == UI.FX_SOUND and txt][-1]
    from test_browse import cats, members
    cs = cats(tmp_path)
    same = members(cs)[cs[names.index(first)][0]]                       # (US-72: PRESETS walks the sound's category)
    assert turned == names[same[(same.index(names.index(first)) + 1) % len(same)]]
    (log2, _) = run_host(script(tmp_path, "esave2", ["1300 btn 12", "1500 btn 2"], 1800), env={"HOST_FLASH": flash})   # (FX: the sound)   # (after the start screen)
    assert (UI.RIGHT, "1 SONG") in at(log2, 0, 1299) and (UI.lib(0), "> song") in at(log2, 0, 1299)
    assert [txt for ms, y, x, c, txt in screen_full(log2) if ms >= 1500 and y == UI.FX_SOUND and txt][-1] == turned
    lead = [y for ms, y, _, _, txt in screen_full(log2) if 1300 <= ms < 1500 and txt == "LEAD" and y < UI.PROGRESS_Y]
    assert lead and any(1300 <= ms < 1500 and abs(y - lead[0]) <= 4 and txt == "MUTED"
               for ms, y, _, _, txt in screen_full(log2))  # mute kept (its lane says MUTED)
    fl = tmp_path / "xflash.bin"
    shutil.copy(flash, fl)
    port = f"exec:{host_bin} {fl}"
    lst = fm1c("list", "--port", port).stdout
    assert "song" in lst and "1 piece" in lst, lst
    pid = lst.split()[0].lstrip("#")
    r = fm1c("pull", pid, "-o", tmp_path / "back.f1p", "--port", port)
    assert r.returncode == 0, r.stderr
    assert decode((tmp_path / "back.f1p").read_bytes()).channels[0].notes == sorted(TWO + [Note(0, 62, 24, 100)])


def test_11_6_edits_while_playing_unsaved_and_full(tmp_path):
    steps = [(50, f"btn {BTN['PLAY']}"), *key(150, 9), (230, f"enc {ENC['KNOB2']} 2"), (260, f"enc {ENC['KNOB3']} -3"),
             (300, f"btn {BTN['PLAY']}"), (400, "shot"),
             *key(500, 9), (700, f"btn {BTN['HOME']}"), (800, f"btn {BTN['HOME']}"), (900, f"btn {BTN['HOME']}"),
             (1000, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['PLAY']}"), (1200, f"btn {BTN['EDIT']}"), (1300, "shot")]
    (log, _), t0 = run(tmp_path, [song()], steps, 1400)
    assert (UI.FOOT, "PLAYING FROM THIS BAR") in at(log, t0 + 50, t0 + 149)
    assert (UI.FOOT, "STOP TO EDIT") in at(log, t0 + 150, t0 + 299)
    assert not amber(cell(shot(tmp_path.name, t0 + 400), 0, 62))       # nothing changed while playing
    assert (UI.FOOT, "STOP TO EDIT") in at(log, t0 + 230, t0 + 299) and "C4  LEN 1/16  VEL 100" in info(log, t0 + 300, t0 + 499)
    assert (UI.FOOT, "UNSAVED \xb7 HOME AGAIN: DROP IT") in at(log, t0 + 800, t0 + 899)
    assert (UI.CHIP, "LIBRARY") in at(log, t0 + 900, t0 + 999)               # the second HOME leaves
    assert not amber(cell(shot(tmp_path.name, t0 + 1300), 0, 62))      # and the edit is gone


def test_11_6_piece_full_and_library_full(tmp_path, host_bin):
    full = song([Note(i, 60 + i % 12, 10, 90) for i in range((32768 - 68) // 6)], "full", bars=999)
    assert len(full) == 32768
    (log, _), t0 = run(tmp_path, [full], key(100, 0), 300, name="efull")      # (F3: not in that step yet)
    assert (UI.FOOT, "PIECE FULL") in at(log, t0 + 100)
    big = [song([Note(i * 24, 60 + i % 12, 10, 90) for i in range(5322)], f"big{k}", bars=999) for k in range(9)]
    assert (len(big[0]) + 64 + 4095) // 4096 == 8 and len(big[0]) + 6 + 64 <= 8 * 4096   # 8 sectors each, edited too: 9 fill 72 of 73
    steps = [*key(100, 9), (300, f"btn {BTN['SAVE']}"), (400, f"btn {BTN['HOME']}"), (500, f"btn {BTN['HOME']}"),
             (600, f"btn {BTN['HOME']}")]
    flash = tmp_path / "full.bin"
    (log, _), t0 = run(tmp_path, big, steps, 700, name="elibfull", env={"HOST_FLASH": str(flash)})
    assert (UI.FOOT, "LIBRARY FULL: HOME, FX DELETES") in at(log, t0 + 300, t0 + 399)
    assert (UI.RIGHT, "9 SONGS") in at(log, t0 + 500) and (UI.lib(0), "> big8") in at(log, t0 + 500)
    port = f"exec:{host_bin} {flash}"
    pid = [ln.split()[0].lstrip("#") for ln in fm1c("list", "--port", port).stdout.splitlines() if "big8" in ln][0]
    assert fm1c("pull", pid, "-o", tmp_path / "b8.f1p", "--port", port).returncode == 0
    assert (tmp_path / "b8.f1p").read_bytes() == big[8]                 # the old piece, byte for byte


def test_11_3_undo_puts_the_cursor_on_the_grid(tmp_path):
    steps = [(100, f"enc {ENC['KNOB1']} -1"), (200, f"enc {ENC['SELECT']} 1"), *key(300, 0),   # 1/32, tick 12: F3
             (500, f"enc {ENC['KNOB1']} 3"), (600, f"enc {ENC['SELECT']} 1"), (700, f"btn {BTN['FX']}")]
    (log, _), t0 = run(tmp_path, [song()], steps, 800)
    assert (UI.RIGHT, "BAR 1  1/32") in at(log, t0 + 100, t0 + 199)
    assert "F3  LEN 1/16  VEL 100" in info(log, t0 + 300, t0 + 499)
    assert "E4  LEN 1/8  VEL 90" in info(log, t0 + 600, t0 + 699)                   # 1/4: tick 96
    assert "C4  LEN 1/16  VEL 100" in info(log, t0 + 700), "undone at tick 12: the cursor on its 1/4 step, tick 0"


def test_11_3_one_knob_turn_on_a_chord_is_one_undo(tmp_path):
    chord = [Note(0, 60, 24, 100), Note(0, 64, 24, 100), Note(0, 67, 24, 100)]
    steps = [(100, f"enc {ENC['KNOB2']} 1"), (200, f"btn {BTN['FX']}"), (300, f"btn {BTN['FX']}")]
    (log, _), t0 = run(tmp_path, [song(chord)], steps, 400)
    assert "C4  LEN 1/8  VEL 100" in info(log, t0 + 100, t0 + 199)
    assert "C4  LEN 1/16  VEL 100" in info(log, t0 + 200, t0 + 299)       # all three back with one FX
    assert (UI.FOOT, "NOTHING TO UNDO") in at(log, t0 + 300)


def test_11_1_edit_while_playing_opens_at_the_bar_playing(tmp_path):
    lines, t = push(100, song(bars=4))
    lines += [f"{t + 50} btn {BTN['PLAY']}", f"{t + 50 + 5500} btn {BTN['EDIT']}"]   # 5.5 s at 120 BPM: tick ~1056, bar 3
    log, _ = run_host(script(tmp_path, "eplay", lines, t + 5800))
    assert (UI.RIGHT, "BAR 3  1/16") in at(log, t + 5550) and (UI.FOOT, "STOP TO EDIT") in at(log, t + 5550)


def test_11_2_oct_down_moves_the_keys_down(tmp_path):
    steps = [(100, f"btn {BTN['OCT-']}"), *key(200, 0), (400, "shot")]
    (log, _), t0 = run(tmp_path, [song()], steps, 500)
    img = shot(tmp_path.name, t0 + 400)
    assert amber(cell(img, 0, 41, low=41))                              # F3 key an octave down: F2
    assert (UI.FOOT, "OCTAVE -1") in at(log, t0 + 100, t0 + 199)
    assert "F2  LEN 1/16  VEL 100" in info(log, t0 + 200)
