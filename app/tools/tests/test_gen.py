"""US-65: the FM-1's composer (firmware/src/gen.c) against text2midi itself. For a few hundred knob settings (style,
mood, key, tempo, bars, parts, seed) the piece gen_song makes is byte for byte the piece Studio makes of the same
brief (tools/t2m_kb.py brief(), then studio-cli make: text2midi's compose, its MIDI export, Studio's fit), cut at a
bar to 32 KB when Studio's is longer (the FM-1's narrowing, SPEC decision 93)."""
import json, os, random, subprocess, sys
import pytest
from conftest import APP
from test_engine import studio_cli  # noqa: F401  (a fixture)

sys.path.insert(0, str(APP / "tools"))
import t2m_kb  # noqa: E402
from fm1c import piece as pc  # noqa: E402

KB = t2m_kb.load()
ROLES = t2m_kb.ROLES
BAR = 384


def combos(n, rng):
    out = []
    for i in range(n):
        style = i % len(t2m_kb.STYLES)
        st = KB["styles"][t2m_kb.STYLES[style][0]]
        nparts = rng.choice([1, 2, 3, 4, 5, 6, 7, 8, 8, 8])
        if i % 3 == 0:                                              # the style's own band, then anything
            roles = [e["role"] for e in st["palette"]][:nparts]
        else:
            roles = [rng.choice(ROLES) for _ in range(nparts)]
        bars = rng.choice([len(st["form"]), 8, 16, 24, 32, 48, 64, rng.randint(1, 64)])
        tempo = rng.choice([st["tempo"]["default"], rng.randint(40, 240)])
        out.append((style, rng.randint(0, 1), rng.randint(0, 11), tempo, max(bars, len(st["form"])), roles,
                    rng.randint(0, 2**32 - 1)))
    return out


CASES = combos(240, random.Random(65))


@pytest.fixture(scope="module")
def gen_host(tmp_path_factory):
    exe = tmp_path_factory.mktemp("gen") / "gen_host"
    r = subprocess.run(["cc", "-O2", "-Wall", "-Werror", "-Wno-unused-function", "-Ifirmware/src", "-Ifirmware/gen",
                        "-o", str(exe), "tests/gen_host.c"], cwd=APP, capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return str(exe)


def make_c(gen_host, tmp, case, name, work=None):
    """(the piece, gen_host's line), or (None, the error) when gen_song refuses; (US-70) a case of 9 adds each part's
    articulation (GEN_ART_*) and the progression, or of 8 ends "vary" (gen_vary's, as the FM-1 draws them) or (US-74)
    "fm1" (gen_vary's, then the piece as the FM-1 keeps it: its style's sounds and feel, feel.c)"""
    style, mood, key, tempo, bars, roles, seed = case[:7]
    out = tmp / "c.f1p"
    args = [gen_host, style, mood, key, tempo, bars, ",".join(str(ROLES.index(x)) for x in roles), seed, name, out]
    if len(case) == 8:
        args.append(case[7])
    elif len(case) == 9:
        args += [",".join(map(str, case[7])), case[8]]
    env = dict(os.environ, GEN_HOST_WORK=str(work)) if work else None
    r = subprocess.run([str(a) for a in args], capture_output=True, text=True, env=env)
    if r.returncode:
        return None, r.stderr
    return out.read_bytes(), r.stdout


def make_rust(cli, tmp, case, name, bars=None):
    """(the piece, ""), or (None, studio-cli's error)"""
    style, mood, key, tempo, b, roles, seed = case[:7]
    arts, prog = case[7:9] if len(case) == 9 else (None, 0)
    bj = tmp / "b.json"
    bj.write_text(json.dumps(t2m_kb.brief(KB, style, mood, key, tempo, bars or b, roles, arts, prog)))
    out = tmp / "r.f1p"
    r = subprocess.run([cli, "make", str(bj), "--seed", str(seed), "--name", name, "-o", str(out)], capture_output=True,
                       text=True)
    return (out.read_bytes(), "") if r.returncode == 0 else (None, r.stderr)


def cut(b):
    """fit.rs's loop, with the FM-1's 32 KB in place of Studio's 292 KB"""
    if len(b) <= pc.MAX_BYTES:
        return b
    p = pc.decode(b, pc.LONG_MAX)
    while True:
        try:
            return pc.encode(p)
        except pc.PieceError:
            p.len_ticks -= BAR
            for c in p.channels:
                c.notes = [n for n in c.notes if n.tick < p.len_ticks]
            p.sections = [s for s in p.sections if s.tick < p.len_ticks]


def same_as_rust(studio_cli, gen_host, tmp_path, case):  # noqa: F811
    name = f"{t2m_kb.STYLES[case[0]][1]} {case[6] % 10000}"
    c, said = make_c(gen_host, tmp_path, case, name)
    if c is None:                                                   # nothing to play (an FX part with no riser):
        assert "gen_song: -4" in said                               # GEN_EEMPTY, and Studio refuses it too
        r, err = make_rust(studio_cli, tmp_path, case, name)
        assert r is None and "no notes" in err, err
        return
    bars = int(said.split(" bars")[0].split()[-1])
    r, err = make_rust(studio_cli, tmp_path, case, name, bars)
    assert r is not None, err
    r = cut(r)
    if c != r:                                                      # say where they part
        pc_, pr = pc.decode(c), pc.decode(r)
        for k, (a, b) in enumerate(zip(pc_.channels, pr.channels)):
            assert (a.role, a.sound, a.src) == (b.role, b.sound, b.src), (k, a.role, b.role)
            sa, sb = sorted(a.notes), sorted(b.notes)
            diff = next((j for j, (x, y) in enumerate(zip(sa, sb)) if x != y), min(len(sa), len(sb)))
            assert sa == sb, (case, k, a.role, len(sa), len(sb), sa[diff:diff + 3], sb[diff:diff + 3])
        assert (pc_.len_ticks, pc_.tempo_x10, pc_.sections, pc_.key) == (pr.len_ticks, pr.tempo_x10, pr.sections, pr.key)
        assert c == r


@pytest.mark.parametrize("i", range(len(CASES)))
def test_65_2_same_piece_as_text2midi(studio_cli, gen_host, tmp_path, i):  # noqa: F811
    same_as_rust(studio_cli, gen_host, tmp_path, CASES[i])


def varied(n, rng):
    """(US-70) briefs with the fields gen_vary draws: each part's articulation, any of the knowledge base's
    progressions (or the style's own)"""
    nprog = len(KB["progressions"])
    return [c + ([rng.randrange(3) for _ in c[5]], rng.randint(0, nprog)) for c in combos(n, rng)]


VARIED = varied(200, random.Random(70))


@pytest.mark.parametrize("i", range(len(VARIED)))
def test_70_4_varied_briefs_same_piece_as_text2midi(studio_cli, gen_host, tmp_path, i):  # noqa: F811
    same_as_rust(studio_cli, gen_host, tmp_path, VARIED[i])


def test_70_4_gen_vary_draws_from_the_seed(gen_host, tmp_path):
    """gen_vary: the same seed the same brief; over seeds every articulation and several progressions, each of the
    mood's; what it draws gen_host reports, so a test can rebuild the brief"""
    seen_arts, seen_prog = set(), {0: set(), 1: set()}
    for seed in range(60):
        case = (3, seed % 2, 9, 130, 8, ["drums", "bass", "chords", "lead"], seed * 7919, "vary")
        c, said = make_c(gen_host, tmp_path, case, "V 1")
        c2, said2 = make_c(gen_host, tmp_path, case, "V 1")
        assert c is not None and c == c2 and said.split("ms")[1] == said2.split("ms")[1]
        arts = [int(a) for a in said.split("arts ")[1].split()[0].split(",")]
        prog = int(said.split("prog ")[1])
        seen_arts |= set(arts)
        seen_prog[seed % 2].add(prog)
        if prog:
            first = KB["progressions"][list(KB["progressions"])[prog - 1]]["roman"][0]
            assert (first[0] == "i") == (seed % 2 == 1) or first.startswith("ii"), (prog, first)
    assert seen_arts == {0, 1, 2} and all(len(p) >= 3 for p in seen_prog.values()), (seen_arts, seen_prog)


# Busy briefs: with 32 KB of work a score this big is composed with fewer bars (the same piece as text2midi's at
# those bars); with 64 KB (the host only) the whole score fits, and the piece is cut at a bar to 32 KB as fit.rs cuts.
BIG = [(7, 0, 2, 108, 64, ["drums"] * 8, 5), (7, 0, 2, 108, 64, ["arp"] * 8, 5), (8, 0, 2, 150, 64, ["chords"] * 8, 9),
       (10, 1, 3, 130, 64, ["drums", "bass", "lead", "chords", "arp", "counter", "percussion", "arp"], 7),
       (7, 1, 0, 240, 64, ["drums", "percussion", "arp", "arp", "chords", "bass", "lead", "counter"], 11)]


@pytest.mark.parametrize("work", [None, 65536])
@pytest.mark.parametrize("case", BIG)
def test_65_2_busy_briefs(studio_cli, gen_host, tmp_path, case, work):  # noqa: F811
    c, said = make_c(gen_host, tmp_path, case, "BUSY 1", work)
    assert c is not None, said
    bars = int(said.split(" bars")[0].split()[-1])
    r, err = make_rust(studio_cli, tmp_path, case, "BUSY 1", bars)
    assert r is not None, err
    if work:
        assert len(r) > pc.MAX_BYTES                            # Studio's piece is longer: cut
    else:
        assert bars < case[4] and len(r) <= pc.MAX_BYTES
    assert c == cut(r) and len(c) <= pc.MAX_BYTES


def test_65_tables_are_current():
    """firmware/gen/t2m_kb.h is what tools/t2m_kb.py makes of the pinned knowledge base"""
    r = subprocess.run([sys.executable, str(APP / "tools" / "t2m_kb.py"), "--check"], capture_output=True, text=True)
    assert r.returncode == 0, "run tools/t2m_kb.py: firmware/gen/t2m_kb.h is stale"
