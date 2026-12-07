"""US-104 robustness (the user, 2026-12-06: "perform all types of robustness testing, thorough testing is required").
Random walks over every button, key and knob (add a part, play and record notes, FX on any page, SAVE, HOME, PLAY,
EDIT, STEPS, ENV, REC, SEL+OCT, the library's own buttons), each ended by a power cut, on the sanitized host build.
Held after every walk:
  1. no crash, no out-of-bounds (sanitizers stop the run);
  2. the flash after the power cut is exactly what the run's library changes say (every `LIB PUT id len crc` not
     followed by `LIB DEL id`), each piece byte for byte (CRC-32 of what USB pulls back = the CRC written);
  3. every SAVE of a piece wrote what was playing then (its `SAVE id len crc` line = that id's `LIB PUT`, and the
     piece pulled back carries that CRC)."""
import os, random, re, struct, subprocess, sys, zlib
import pytest
from conftest import APP
from test_ui import push, script
from test_link import host_bin  # noqa: F401  (a fixture)
from test_channels import three
from test_again import TECHNO

sys.path.insert(0, str(APP / "tools"))

BTN = dict(OCT_DOWN=0, OCT_UP=1, FX=2, SEL=3, ENV=4, LFO=5, EDIT=6, GLO=7, HOME=8, SAVE=9, ARP=10, SEQ=11, PLAY=12, REC=13)
ENC = dict(SELECT=0, ALGORITHM=1, KNOB1=2, KNOB2=3, KNOB3=4, KNOB4=5, PRESETS=6)
WALKS = int(os.environ.get("FM1_FUZZ_WALKS", "100"))
PUT, DEL = re.compile(r"^LIB PUT (\d+) (\d+) ([0-9A-F]{8})$", re.M), re.compile(r"^LIB DEL (\d+)$", re.M)
SAVE = re.compile(r"^ *\d+ ms  SAVE (\d+) (\d+) ([0-9A-F]{8})$", re.M)


@pytest.fixture(scope="module")
def fw(tmp_path_factory):
    exe = tmp_path_factory.mktemp("fz") / "composer"
    san = subprocess.run(["sh", str(APP / "tests/sanflags.sh")], capture_output=True, text=True).stdout.split()
    subprocess.run(["cc", "-O1", "-g", "-w", "-DDINGHY_HOST", "-DAPP_VER=\"dev\"", *san, f"-I{APP}/firmware/hal",
                    f"-I{APP}/firmware/src", f"-I{APP}/firmware/gen", f"-I{APP}/engines", "-o", str(exe),
                    str(APP / "firmware/src/composer.c")], check=True)
    return exe


def walk(rng, t):
    """one random walk from t: [(ms, line)]"""
    out = []
    for _ in range(rng.randint(25, 60)):
        t += rng.choice((60, 120, 250, 400, 900))
        r = rng.random()
        if r < 0.30:                                            # the buttons that keep, leave, play
            out.append((t, f"btn {BTN[rng.choice(['SAVE', 'SAVE', 'HOME', 'PLAY', 'FX', 'EDIT', 'LFO', 'ENV', 'REC', 'ARP', 'GLO', 'SEQ'])]}"))
        elif r < 0.40:                                          # add / remove a part (SEL held + OCT)
            o = rng.choice(["OCT_UP", "OCT_UP", "OCT_DOWN"])
            out += [(t, f"btndown {BTN['SEL']}"), (t + 20, f"btn {BTN[o]}"), (t + 40, f"btnup {BTN['SEL']}")]
            t += 40
        elif r < 0.70:                                          # notes: white and black keys, held a while
            k = 1 << rng.randrange(27)
            out += [(t, f"keys {k:#x}"), (t + rng.choice((30, 150, 600)), "keys 0x0")]
            t += 600
        else:                                                   # a knob, SELECT, PRESETS, ALGORITHM
            out.append((t, f"enc {rng.choice(list(ENC.values()))} {rng.choice((-40, -5, -1, 1, 3, 20))}"))
    return out, t


def library(host_bin, flash):  # noqa: F811
    """{id: bytes} after the power cut, as USB pulls it"""
    port = f"exec:{host_bin} {flash}"
    fm1c = [sys.executable, "-m", "fm1c"]
    ls = subprocess.run([*fm1c, "list", "--port", port], capture_output=True, text=True, cwd=APP / "tools")
    assert ls.returncode == 0, ls.stderr
    out = {}
    for line in ls.stdout.splitlines():
        if line.startswith("#"):
            pid = int(line.split()[0][1:])
            dst = flash.with_suffix(f".{pid}.f1p")
            r = subprocess.run([*fm1c, "pull", str(pid), "-o", str(dst), "--port", port], capture_output=True, text=True, cwd=APP / "tools")
            assert r.returncode == 0, (pid, r.stderr)
            out[pid] = dst.read_bytes()
    return out


@pytest.mark.parametrize("seed", range(WALKS))
def test_104_6_random_walks_end_in_a_power_cut_the_flash_is_exactly_what_was_kept(tmp_path, fw, host_bin, seed):  # noqa: F811
    rng = random.Random(seed * 7919 + 104)
    if seed % 2:                                                # a song composed on the FM-1 (NEW SONG: TECHNO), playing
        lines, t = [f"{100 + ms} {w}" for ms, w in TECHNO], 400
    else:                                                       # a pushed piece, opened, playing
        lines, t = push(100, three())
        lines += [f"{t + 50} btn {BTN['PLAY']}"]
    steps, end = walk(rng, t + 100)
    lines += [f"{ms} {w}" for ms, w in steps]
    flash = tmp_path / "flash.bin"
    sc = script(tmp_path, f"fz{seed}", lines, end + 1500)
    r = subprocess.run([str(fw), str(tmp_path / f"fz{seed}"), str(sc)], capture_output=True, text=True,
                       env={**os.environ, "HOST_FLASH": str(flash)}, timeout=600)
    assert r.returncode == 0, (seed, r.stderr[-3000:])          # 1. no crash, no sanitizer report
    log = r.stdout
    want = {}
    for m in re.finditer(r"^LIB (PUT|DEL) .*$", log, re.M):    # 2. the library's changes, in order
        if (p := PUT.match(m[0])):
            want[int(p[1])] = (int(p[2]), int(p[3], 16))
        else:
            want.pop(int(DEL.match(m[0])[1]), None)
    got = library(host_bin, flash)
    assert sorted(got) == sorted(want), (seed, sorted(got), sorted(want))
    for pid, b in got.items():
        assert (len(b), zlib.crc32(b) & 0xFFFFFFFF) == want[pid], (seed, pid)
    puts = {int(p[1]): (int(p[2]), p[3]) for p in PUT.finditer(log)}
    for s in SAVE.finditer(log):                                # 3. SAVE wrote what played
        assert int(s[1]) in puts and puts[int(s[1])][0] == int(s[2]), (seed, s[0])
        if int(s[1]) in got:                                    # (still there: its own CRC, as it played)
            assert struct.unpack("<I", got[int(s[1])][-4:])[0] == int(s[3], 16), (seed, s[0])
