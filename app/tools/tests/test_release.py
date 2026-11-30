"""US-61: ready for a first install on a real FM-1. 61.2: the USB rescue (OCT- held at power-on, recovery.c) in
fm1-emu on the CI-built package: the updater's identity query is answered as FM-1_000 (so a firmware can be put back
on), and COMPOSER itself never starts: no reply to a piece pushed over USB, silence after PLAY, its own screen.
A control run without OCT- shows the same steps reach the app. Run by tests/emu_e2e.sh (imported in test_emu.py)."""
import os, re, sys
import pytest
from conftest import APP

sys.path.insert(0, str(APP / "tools"))
from fm1_install import HS_QUERY, parse_identity  # noqa: E402


def identities(report):
    """the identity replies (cmd 0x11) the firmware sent, as text"""
    out = []
    for m in re.finditer(r"usb in:\s+([0-9a-f ]+)", report):
        ident = parse_identity(bytes.fromhex(m[1].replace(" ", "")))
        if ident:
            out.append(ident.text)
    return out


@pytest.mark.skipif(os.environ.get("FM1_EMU_RUN") != "1", reason="run by tests/emu_e2e.sh (test_emu.py)")
def test_61_2_oct_minus_at_power_on_is_the_usb_rescue_answering_as_fm1_000(tmp_path):
    from test_emu import emu, piece, usb_script, replies, rms   # (here: test_emu imports this file)
    push, t = usb_script([piece("alpha")])
    usb = f"1200:{HS_QUERY.hex()};{push};{t + 100}:{HS_QUERY.hex()}"
    play = f"{t + 300}:PLAY,{t + 350}:PLAY^"
    report, normal_lcd, s = emu(tmp_path / "normal", t + 2500, usb=usb, keys=play, wav=True)   # the control: no OCT-
    ids = identities(report)
    assert len(ids) == 2 and all(re.fullmatch(r"FM-1_95\d", i) for i in ids), ids
    assert replies(report)[-1] == 0x45, "the app took the piece"
    assert rms(s, len(s) // 2 - 44100) > 300, "and played it"

    report, lcd, s = emu(tmp_path / "rescue", t + 2500, usb=usb, keys="0:OCTDN," + play, wav=True)   # held, never let go
    assert identities(report) == ["FM-1_000", "FM-1_000"], "the rescue: the updater sees FM-1_000"
    assert [r for r in replies(report) if r in (0x43, 0x44, 0x45)] == [], "COMPOSER's USB link never started"
    assert s and max(abs(v) for v in s) == 0, "audio off: silence, PLAY too"
    assert lcd != normal_lcd and len(set(lcd)) > 1, "its own screen (USB RESCUE), not the app's"
