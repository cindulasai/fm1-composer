"""US-60: UNISON (four detuned voices on one note) and the note priority LAST / LOW / HIGH of MONO, LEGATO and UNISON,
in the voice-mode nibble's spare values (4 to 10; 11 to 15 read as POLY). The voice pool itself is
tests/player_test.c's 60.1, 60.2 and 60.4; here: the piece bytes (both writers and the C reader), WAVs rendered by the
firmware's own code, the FM-1's screen, fm1c pull, and the real firmware's timing in fm1-emu."""
import os, random, re, struct
import pytest
from conftest import UI, run_host
from test_piece import cdump, rand_piece  # noqa: F401  (the C reader fixture)
from test_ui import push, script, at
from test_link import host_bin  # noqa: F401  (the fixture: xfer.c + lib.c on this computer)
from test_cli import fm1c
from test_voices import BTN, ENC, recrc, render  # noqa: F401  (render: the fixture)
from fm1c.piece import (AUTO, LEGATO_HI, LEGATO_LO, MODES, MONO, MONO_HI, MONO_LO, POLY, UNISON, UNISON_HI, UNISON_LO,
                        BAD_TABLE, Channel, Note, Piece, PieceError, decode, dump, encode)


# ---- 60.3: the screen, SAVE, a reboot, fm1c pull ----
def test_60_3_the_screen_sets_unison_and_priority_saved_reboot_kept_pulled(tmp_path, host_bin):
    """PLAYER, KEYS off: KNOB3 past LEGATO turns to UNISON, and MONO / LEGATO / UNISON each to LO and HI; SAVE; after a
    reboot the same; fm1c pull gives the modes back"""
    flash = str(tmp_path / "flash.bin")
    d = encode(Piece("unison", 1200, 384, [Channel("lead", [Note(0, 60, 48, 100)], mode=AUTO),
                                            Channel("bass", [Note(0, 36, 48, 100)], mode=AUTO)]))
    lines, t = push(100, d)
    lines += [f"{t + 50} btn {BTN['PLAY']}", f"{t + 150} btn {BTN['PLAY']}",
              f"{t + 250} enc {ENC['KNOB3']} 8", f"{t + 350} enc {ENC['KNOB3']} 1",
              f"{t + 450} enc {ENC['KNOB1']} 1", f"{t + 500} enc {ENC['KNOB3']} 4", f"{t + 600} btn {BTN['SAVE']}"]
    log, _ = run_host(script(tmp_path, "uni1", lines, t + 700), env={"HOST_FLASH": flash})
    assert (UI.FOOT, "VOICE 1 UNISON GLIDE 0") in at(log, t + 250, t + 340), "AUTO + 8: UNISON"
    assert (UI.FOOT, "VOICE 1 UNI LO GLIDE 0") in at(log, t + 350, t + 440)
    assert (UI.FOOT, "VOICE 2 MONO HI GLIDE 0") in at(log, t + 500, t + 590), "AUTO + 4: MONO HI"
    assert (UI.FOOT, "SAVED") in at(log, t + 600)
    log2, _ = run_host(script(tmp_path, "uni2", ["100 btn 12", "200 btn 12", f"300 enc {ENC['KNOB3']} 1",
                                                 f"400 enc {ENC['KNOB3']} -1", f"500 enc {ENC['KNOB1']} 1",
                                                 f"550 enc {ENC['KNOB3']} -1", f"650 enc {ENC['KNOB3']} 1"], 800),
                       env={"HOST_FLASH": flash})
    assert (UI.FOOT, "VOICE 1 UNI HI GLIDE 0") in at(log2, 300, 390) and (UI.FOOT, "VOICE 1 UNI LO GLIDE 0") in at(log2, 400, 490)
    assert (UI.FOOT, "VOICE 2 MONO HI GLIDE 0") in at(log2, 650), "after the reboot: as saved"
    port = f"exec:{host_bin} {flash}"
    pid = fm1c("list", "--port", port).stdout.split()[0].lstrip("#")
    assert fm1c("pull", pid, "-o", tmp_path / "b.f1p", "--port", port).returncode == 0
    back = decode((tmp_path / "b.f1p").read_bytes())
    assert [c.mode for c in back.channels] == [UNISON_LO, MONO_HI]
    assert [c.notes for c in back.channels] == [c.notes for c in decode(d).channels]


def test_60_3_every_mode_round_trips_in_both_readers(tmp_path, cdump):
    """each of the 11 modes, on every channel slot: fm1c encodes it in the nibble, decodes it back, the C reader agrees"""
    want = [POLY, AUTO, MONO, 3, UNISON, MONO_LO, MONO_HI, LEGATO_LO, LEGATO_HI, UNISON_LO, UNISON_HI]
    assert want == list(range(MODES))
    paths, pieces = [], []
    for k in range(MODES):
        modes = [(k + i) % MODES for i in range(8)]
        p = Piece(f"m{k}", 1200, 384, [Channel("lead", [Note(0, 60 + i, 24, 100)], mode=m, glide=i) for i, m in enumerate(modes)])
        b = encode(p)
        assert struct.unpack_from("<I", b, 44)[0] == sum(m << 4 * i for i, m in enumerate(modes))
        assert [c.mode for c in decode(b).channels] == modes and encode(decode(b)) == b
        f = tmp_path / f"{k}.f1p"
        f.write_bytes(b)
        paths.append(f); pieces.append(p)
    assert cdump(*paths) == [dump(p) for p in pieces]


def test_60_3_unison_sounds_wider_than_mono(render):
    """the same line on SAW LEAD: UNISON (four detuned voices) renders other samples than MONO, as loud, and silent
    after the end"""
    sid = render.ids["SAW LEAD"]
    notes = [Note(s * 48, 48 + (s * 5) % 12, 40, 100) for s in range(8)]
    mono = render(encode(Piece("m", 1200, 384, [Channel("lead", notes, sound=sid, mode=MONO)])), 4, "mono")
    uni = render(encode(Piece("u", 1200, 384, [Channel("lead", notes, sound=sid, mode=UNISON)])), 4, "uni")
    peak = lambda f: max(abs(v) for v in f[:int(2.0 * 44100) * 2])
    assert uni != mono and peak(uni) > 1000 and peak(uni) > peak(mono) // 3
    assert max(abs(v) for v in uni[int(3.5 * 44100) * 2:]) < 40, "no voice held after the end (2 s)"


# ---- 60.4: hostile ----
def test_60_4_unknown_modes_read_poly_old_pieces_keep_their_bytes(tmp_path, cdump, render):
    """a nibble of 11 to 15 reads POLY in both readers and renders as POLY; fm1c refuses to write one; pieces without
    modes (what v8 wrote) keep their bytes and read every channel POLY"""
    sk = render.ids["SINE KEY"]
    notes = [Note(0, 69, 192, 100), Note(96, 76, 288, 100)]
    poly = encode(Piece("x", 1200, 768, [Channel("bass", notes, sound=sk), Channel("lead", [], mode=UNISON_HI, glide=9)]))
    ref = render(poly, 2, "poly")
    for v in range(MODES, 16):
        bad = bytearray(poly)
        bad[44] = (bad[44] & 0xF0) | v
        bad = recrc(bad)
        q = decode(bad)
        assert q.channels[0].mode == POLY and q.channels[1].mode == UNISON_HI
        f = tmp_path / f"c{v}.f1p"
        f.write_bytes(bad)
        assert cdump(f)[0] == dump(q) == dump(decode(poly))
        assert render(bad, 2, f"corrupt{v}") == ref, f"nibble {v} renders as POLY"
    for m in (MODES, 15, -1):
        with pytest.raises(PieceError) as e:
            encode(Piece("x", 1200, 384, [Channel("lead", mode=m)]))
        assert e.value.code == BAD_TABLE
    rng = random.Random(604)
    for _ in range(100):
        b = encode(rand_piece(rng))
        q = decode(b)
        assert all(c.mode == POLY for c in q.channels) and encode(q) == b


# ---- 60.4: the real firmware in fm1-emu, on-chip timing ----
@pytest.mark.skipif(os.environ.get("FM1_EMU_RUN") != "1", reason="run by tests/emu_e2e.sh (test_emu.py)")
def test_60_4_strict_timing_densest_piece_every_channel_unison(tmp_path):
    """the densest piece with all 8 channels UNISON (LAST, LO, HI): 10 s under on-chip timing, no empty audio half (the
    voices stay within the budget: player_test.c 60.4)"""
    from test_emu import dense, emu, replies, rms as erms, usb_script
    p = decode(dense())
    for k, c in enumerate(p.channels):
        c.mode = (UNISON, UNISON_LO, UNISON_HI)[k % 3]
    d = encode(p)
    usb, t = usb_script([d], gap=60)
    report, _, s = emu(tmp_path, t + 10500, usb=usb, keys=f"{t + 200}:PLAY,{t + 250}:PLAY^", strict=True, wav=True)
    assert replies(report)[-1] == 0x45, "saved under on-chip timing"
    m = re.search(r"usb audio: .*\((\d+) empty, (\d+) of them underruns\)", report)
    assert m and m[1] == "0" and m[2] == "0", report[-800:]
    assert erms(s, len(s) // 2 - 5 * 44100) > 300, "the densest piece, every channel UNISON, heard"
