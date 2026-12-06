"""US-101 (the user's 2026-12-05 ask: "one more page is required under FX button where it allows me to change the ADSR
attack, decay, sustain, release ... this most essential for any synth"). FX's 4th page, ADSR: KNOB1..4 ATTACK
DECAY SUSTAIN RELEASE of the selected part's sound, from its own values, heard at once, kept per song by SAVE; a kit or
an FM6 sound (their own envelopes) shows `-` and says why (host mode; the envelope itself: tests/synth_test.c)."""
from conftest import UI, run_host, screen_raw
from test_ui import script, piece
from test_mix import BTN, ENC, held, lr, session
from test_fx import fx_page

ENV = [(50, f"btn {BTN['PLAY']}"), (200, f"btn {BTN['FX']}"), (250, f"btn {BTN['FX']}"), (300, f"btn {BTN['FX']}"),
       (350, f"btn {BTN['FX']}")]                # PLAY, then FX four times: MIX EFFECTS FILTER ADSR
KNOBS = ("ATTACK", "DECAY", "SUSTAIN", "RELEASE")


def test_101_1_fx_fourth_page_envelope_the_sound_s_own_values_knobs_change_them(tmp_path):
    steps = ENV + [(600, f"enc {ENC['KNOB1']} 10"), (700, f"enc {ENC['KNOB3']} -100"), (720, f"enc {ENC['KNOB3']} -100"),
                   (800, f"enc {ENC['KNOB4']} 100"), (820, f"enc {ENC['KNOB4']} 100")]
    log, _, t = session(tmp_path, "env1", [held("e1", 1)], steps, 1000)
    head, page, v = fx_page(log, t + 350, t + 599)
    assert (head, page) == ("FX 1 LEAD", "ADSR") and set(KNOBS) <= set(v), (head, page, v)
    assert all(isinstance(v[k], int) and 0 <= v[k] <= 127 for k in KNOBS), v
    assert "4/5" in [x for ms, y, xx, c, x in screen_raw(log) if t + 350 <= ms < t + 600], "the page, 4 of 5"
    a = fx_page(log, t + 600, t + 699)[2]
    assert a["ATTACK"] == min(127, v["ATTACK"] + 10) and a["DECAY"] == v["DECAY"], (v, a)
    b = fx_page(log, t + 800, t + 999)[2]
    assert (b["SUSTAIN"], b["RELEASE"]) == (0, 127), "clamped at 0 and 127"


def test_101_2_a_drum_kit_shows_a_dash_and_says_why(tmp_path):
    steps = ENV + [(500, f"enc {ENC['SELECT']} 2"), (700, f"enc {ENC['KNOB1']} 5")]
    log, _, t = session(tmp_path, "env2", [piece("all8")], steps, 1000)
    head, page, v = fx_page(log, t + 500, t + 699)
    assert head == "FX 3 DRUMS" and page == "ADSR" and [v[k] for k in KNOBS] == ["-"] * 4, (head, page, v)
    foot = [m for m in log.splitlines() if " SCREEN " in m and f" {UI.FOOT} " in m and int(m.split()[0]) >= t + 700]
    assert any(m.endswith("A KIT: EACH DRUM SHAPES ITSELF") for m in foot), foot[-3:]


def test_101_3_a_slow_attack_is_heard_quieter_at_the_note_s_start(tmp_path):
    """a saw note 1 s long in a 4 s loop (silence after it): ATTACK 127 set during the first pass; the next pass's note
    (at 4.05 s, from silence) starts far quieter than without it, and still rises (about 10 s to full at 127)"""
    from fm1c.piece import Piece, Channel, Note, encode
    one = encode(Piece("e3", 1200, 768, [Channel("lead", [Note(0, 57, 192, 100)])]))
    turn = ENV + [(1000, f"enc {ENC['KNOB1']} 100"), (1050, f"enc {ENC['KNOB1']} 100")]
    _, w0, t0 = session(tmp_path, "env3a", [one], ENV, 8000)
    _, w1, t1 = session(tmp_path, "env3b", [one], turn, 8000)
    a0, _ = lr(w0, t0 + 4130, t0 + 4300)
    a1, _ = lr(w1, t1 + 4130, t1 + 4300)
    assert a1 < 0.3 * a0, ("the next note's first 200 ms far quieter with ATTACK 127", a0, a1)
    r1, _ = lr(w1, t1 + 4800, t1 + 5000)
    assert r1 > 2 * a1, ("and it rises", a1, r1)


def test_101_4_save_keeps_the_envelope_for_this_song_after_power_off(tmp_path):
    flash = tmp_path / "f.bin"
    steps = ENV + [(600, f"enc {ENC['KNOB2']} -7"), (700, f"enc {ENC['KNOB4']} 9"), (800, f"btn {BTN['HOME']}"),
                   (900, f"btn {BTN['PLAY']}"), (1100, f"btn {BTN['SAVE']}")]
    log, _, t = session(tmp_path, "env4", [held("e4", 1)], steps, 1600, flash)
    v = fx_page(log, t + 350, t + 599)[2]
    assert "blob 4 saved" in log, "the envelopes saved (blob 4)"
    s = [f"100 btn {BTN['PLAY']}"] + [f"{400 + 50 * k} btn {BTN['FX']}" for k in range(4)]
    log2, _ = run_host(script(tmp_path, "env4b", s, 900), env={"HOST_FLASH": str(flash)})
    w = fx_page(log2, 550)[2]
    assert (w["DECAY"], w["RELEASE"]) == (max(0, v["DECAY"] - 7), min(127, v["RELEASE"] + 9)), (v, w)
    assert (w["ATTACK"], w["SUSTAIN"]) == (v["ATTACK"], v["SUSTAIN"]), "the others: the sound's own"
