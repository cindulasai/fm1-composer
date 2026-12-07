"""US-93: the drones, twelve heavy ANALOG drones at ids 192..203 in a category of their own, DRONES (firmware/src/sweet.c
SW_DRONE). The rows, the catalog, swell, hold, tune and loudness: tests/sweet_test.c 93.1, 93.2, 86.3. Here, on the FM-1
(host mode): PRESETS reaches each one in DRONES, shown whole with its number, and it sounds (93.3); EVOLVE and a new song
never pick one (93.4); the Studio's table and the README name them (93.5)."""
import re, sys
from conftest import APP, UI, run_host
from test_ui import push, script, at
from test_browse import BTN, ENC, cats, members, browse, shown
from test_sweet import lead_piece, SAW_LEAD
from conftest import wav_frames

sys.path.insert(0, str(APP / "tools"))
from fm1c import sounds  # noqa: E402

FIRST, N = 192, 12
NAMES = ["RAW DRONE", "SUB DRONE", "DIRT DRONE", "DARK DRONE", "PWM DRONE", "SYNC FIFTH", "SYNC OCT", "RUMBLE",
         "BUZZ DRONE", "WIND DRONE", "RESO DRONE", "TRI DRONE"]


def test_93_3_every_drone_reached_in_drones_shown_with_its_number_and_heard(tmp_path):
    cs = cats(tmp_path)
    m = members(cs)
    assert len(cs) == FIRST + N == len(sounds.NAMES) and [n for _, n in cs[FIRST:]] == NAMES == list(sounds.NAMES[FIRST:])
    assert [c for c, _ in cs[FIRST:]] == ["DRONES"] * N and m["DRONES"] == list(range(FIRST, FIRST + N))
    lines, t = push(100, lead_piece("dr3", N + 2))
    steps, turns, here, mem = [f"{t + 50} btn {BTN['PLAY']}"], [], SAW_LEAD, {}
    for k, sid in enumerate(range(FIRST, FIRST + N)):
        ms = 50 + 2000 * (k + 1) - 250                           # (just before the lead's next note)
        steps += [f"{t + ms + 20 * j} enc {ENC[e]} {d}" for j, (e, d) in enumerate(browse(cs, mem, here, sid))]
        turns.append((ms, sid, f"DRONES {k + 1}/{N}", cs[sid][1]))
        here = sid
    log, wav = run_host(script(tmp_path, "dr3", lines + steps, t + 50 + 2000 * (N + 1) + 200))
    f = wav_frames(wav)
    for ms, sid, card, name in turns:
        got = shown(log, t + ms, t + ms + 100)
        assert got and got[-1] == (card, name), (card, name, got)
        assert [x for y, x in at(log, t + ms, t + ms + 300) if x.startswith(card) and x.rstrip().endswith(f"#{sid + 1}")], \
            f"{name}: its own number #{sid + 1}"
        assert (211, name) in at(log, t + ms, t + ms + 600), f"the card shows {name}"   # (US-109: the card, not the row)
        x = f[int((t + ms + 550) / 1000 * 44100) * 2:int((t + ms + 2150) / 1000 * 44100) * 2]
        assert max(abs(v) for v in x) > 250, f"{name} heard"
    assert not [x for y, x in at(log, t) if x.endswith("..")], "every name whole"
    assert "ERROR" not in log


def test_93_4_evolve_and_a_new_song_never_pick_a_drone():
    prof = (APP / "firmware/src/evolve_prof.h").read_text()
    rows = re.findall(r'EVP\(\s*(\d+), EV_F_(\w+), \d, \d, (\d), +-?\d+, "ANALOG", "([A-Z0-9 ]+)"\),\s+/\* (\d+) \*/', prof)
    dr = [r for r in rows if r[3] in NAMES]
    assert len(dr) == N and all(r[0] == "0" and r[2] == "0" and int(r[4]) >= FIRST for r in dr), "no role: EVOLVE leaves them"
    feel = (APP / "firmware/src/feel.c").read_text() + (APP / "firmware/src/synth.c").read_text().split("SOUND_CAT[] =")[0]
    assert not [n for n in NAMES if f'"{n}"' in feel], "no style's palette, no role's default"


def test_93_5_the_studio_table_and_the_readme_name_them():
    rs = (APP / "studio/engine/studio/src/sounds.rs").read_text()
    assert "pub const NAMES: [&str; 204]" in rs and all(f'"{n}"' in rs for n in NAMES)
    assert sounds.DRONE_FIRST == FIRST and len(sounds.NAMES) == FIRST + N
    rd = (APP / "README.md").read_text()
    assert "204 sounds" in rd and "DRONES" in rd and all(n in rd for n in NAMES)
    assert re.search(r"\b204\s+sounds", (APP.parent / "README.md").read_text())


def test_93_6_each_drone_in_the_provenance_as_original():
    text = (APP / "firmware/SWEET-PROVENANCE.md").read_text().split("\n## DRONES")[1]
    rows = re.findall(r"^\| (original) \| fm1-composer \|(.*)$", text, re.M)
    assert [rest.split("|")[2].strip() for _, rest in rows] == NAMES
    assert all("original (fm1-composer)" in rest for _, rest in rows)
