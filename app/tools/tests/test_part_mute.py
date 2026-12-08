"""A quick SEL tap toggles the selected part; its hold shortcuts still work."""
from conftest import run_host, screen_raw
from test_ui import script


def test_sel_tap_mutes_in_player_keys_and_mix(tmp_path):
    events = [
        "200 btn 9", "600 btn 12", "1500 enc 0 1",
        "2000 btn 3", "2500 btn 3",
        "3000 btndown 3", "3100 enc 4 1", "3200 btnup 3",
        "3500 btndown 3", "4000 btnup 3",
        "4300 btn 10", "4700 btn 3",
        "5200 btn 2", "5600 btn 3",
        "6100 btn 8", "6500 btn 7",
    ]
    log, _ = run_host(script(tmp_path, "part-mute", events, 7000))
    rows = screen_raw(log)
    changes = [(ms, value) for ms, _, _, _, value in rows if value in {"BASS MUTED", "BASS ON"}]
    for start, expected in [(2000, "BASS MUTED"), (2500, "BASS ON"),
                            (4700, "BASS MUTED"), (5600, "BASS ON")]:
        assert any(start <= ms < start + 200 and value == expected for ms, value in changes), expected
    assert not any(3000 <= ms < 4300 and value == "BASS MUTED" for ms, value in changes)
    assert any(ms in range(2000, 2200) and value == "MUTED" for ms, _, _, _, value in rows)
    assert "REGEN ch 1" in log
    assert not any(ms >= 1500 and value == "STOPPED" for ms, _, _, _, value in rows)
