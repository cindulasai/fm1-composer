"""US-9: the firmware CI builds, in fm1-emu: boot screen, pushes over emulated USB, playing heard on USB audio,
power cut at every flash write of a save, strict on-chip timing. Screens are compared, pixel for pixel (RGB565),
with host mode running the same steps. Run by tests/emu_e2e.sh (FM1_EMU_RUN=1); the SKIP and `fm1c emu` checks
run in the plain gate."""
import os, re, struct, subprocess, sys
from pathlib import Path
import pytest
from conftest import APP, UI, run_host

sys.path.insert(0, str(APP / "tools"))
from fm1c import link  # noqa: E402
from fm1c.piece import Piece, PieceError, Channel, Note, encode  # noqa: E402
from test_cli import fm1c  # noqa: E402

LIVE, FWSC = os.environ.get("FM1_LIVE", ""), os.environ.get("FM1_FWSC", "")
emu_only = pytest.mark.skipif(os.environ.get("FM1_EMU_RUN") != "1", reason="run by tests/emu_e2e.sh")
ROLES = ["lead", "bass", "drums", "pad", "chords", "counter", "arp", "fx"]


def piece(name, bars=4):
    chans = [Channel(r, [Note(t * 96, (36 if r == "drums" else 48 + c * 3) + t % 3, 80, 110) for t in range(bars * 4)])
             for c, r in enumerate(ROLES)]
    return encode(Piece(name, 1200, bars * 384, chans))


def dense(sounds=None):
    """as many notes as a piece may hold: 8 channels of 16th-note pairs, near the 32 KB limit (sounds: one id a
    channel, else each role's default)"""
    best, bars = None, 1
    while True:
        chans = [Channel(r, [Note(s * 24, (38 if r == "drums" else 40 + c * 5) + k * 7 + s % 5, 20, 100)
                             for s in range(bars * 16) for k in range(2)], **({"sound": sounds[c]} if sounds else {}))
                 for c, r in enumerate(ROLES)]
        try:
            best, bars = encode(Piece("dense", 1400, bars * 384, chans)), bars + 1
        except PieceError:                                   # (one bar more than fits)
            return best


def frames(data):
    return ([link.frame(3, struct.pack("<I", len(data)))]
            + [link.frame(4, struct.pack("<I", o) + data[o:o + 256]) for o in range(0, len(data), 256)] + [link.frame(5)])


def usb_script(pieces, t=1500, gap=100):
    """FM1_USB_SEND for the pushes (no answer is awaited, so a frame every `gap` ms); (script, ms after)"""
    out = []
    for d in pieces:
        for f in frames(d):
            out.append(f"{t}:{f.hex()}")
            t += gap
        t += 200
    return ";".join(out), t


def said(lcd, text):
    """the footer (rows 223..239) shows `text` exactly as ui.c draws it (test_live_send.footer_px)"""
    from test_live_send import footer_px, lcd16, FOOT_ROWS
    return lcd16(lcd)[FOOT_ROWS] == footer_px(text)


def lit_rows(im):
    """(2.0.0, US-108/111) EVOLVE's move lights one part's row: per row of parts 1-4, the strongly coloured pixels
    (a lit row about 7600, a row with notes alone under 1600)"""
    out = []
    for y0 in (4, 42, 80, 118):
        n = 0
        for y in range(y0, y0 + 34):
            for x in range(4, 236):
                r, g, b = im[(y * 240 + x) * 3:(y * 240 + x) * 3 + 3]
                r, g, b = r << 3, g << 2, b << 3
                n += max(r, g, b) - min(r, g, b) > 60
        out.append(n)
    return out


def emu(tmp, ms, usb=None, keys=None, flash=None, cut=None, strict=False, wav=False, chip=None):
    """one headless fm1-live run; (report text, LCD as RGB565 bytes, USB audio samples or None)"""
    work = tmp / "run"
    (work / "work").mkdir(parents=True, exist_ok=True)
    env = {**os.environ}
    for k in ("FM1_USB_SEND", "FM1_BENCH_KEYS", "FM1_FLASH_CUT", "FM1_STRICT", "FM1_USB_WAV"):
        env.pop(k, None)
    env["FM1_NO_PLAY"] = "1"                                 # (--shot presses PLAY by itself otherwise)
    args = [LIVE, "--fwsc", FWSC, "--shot", str(ms), "--lcd-only"]
    if usb:
        (work / "usb.txt").write_text(usb)
        env["FM1_USB_SEND"] = "@" + str(work / "usb.txt")
    if usb or wav:
        args.append("--usb")
    if keys:
        env["FM1_BENCH_KEYS"] = keys
    if flash:
        args += ["--flash", str(flash)]
    if chip:
        args += ["--flash-chip", chip]                       # (US-102: p25q80, uc25hq80)
    if cut:
        env["FM1_FLASH_CUT"] = str(cut)
    if strict:
        env["FM1_STRICT"] = "1"
    if wav:
        env["FM1_USB_WAV"] = str(work / "usb.raw")
    r = subprocess.run(args, cwd=work, env=env, capture_output=True, text=True, timeout=600)
    assert r.returncode == 0, r.stdout[-2000:] + r.stderr[-2000:]
    samples = None
    if wav:
        raw = (work / "usb.raw").read_bytes()
        samples = struct.unpack(f"<{len(raw) // 2}h", raw)
    return r.stdout + r.stderr, rgb565(work / "work/lcd.ppm"), samples


def rgb565(path):
    from PIL import Image
    im = Image.open(path).convert("RGB")
    rgb = im.tobytes()
    return bytes(v >> (2 if k % 3 == 1 else 3) for k, v in enumerate(rgb))


def host_ref(tmp, name, pieces):
    """the LIBRARY screen host mode draws after the same pushes"""
    lines, t = [], 100
    for d in pieces:
        for f in frames(d):
            lines.append(f"{t} sysex {f.hex()}")
            t += 2
        t += 20
    p = tmp / f"{name}.txt"
    at = max(t + 500, 1400)                                    # (no pieces: past the 1.2 s start screen, as the device is)
    p.write_text("\n".join(lines + [f"{at} shot", f"{at + 100} end"]) + "\n")
    run_host(p)
    return rgb565(APP / f"build/host/{name}-{at}.ppm")


def replies(report):
    """the reply commands the firmware sent, in order"""
    out = []
    for m in re.finditer(r"usb in:\s+([0-9a-f ]+)", report):
        p = link.parse(bytes.fromhex(m[1].replace(" ", "")))
        if p:
            out.append(p[0])
    return out


def rms(s, a=0, b=None):
    seg = s[a * 2:None if b is None else b * 2]
    return (sum(v * v for v in seg) / max(1, len(seg))) ** 0.5


@emu_only
def test_9_1_boot_screen_is_host_modes(tmp_path):
    _, lcd, _ = emu(tmp_path, 1600)                                       # (past the start screen)
    run_host("boot")
    assert lcd == rgb565(APP / "build/host/boot-1400.ppm")   # (named for its shot)


@emu_only
def test_9_2_push_two_pieces_over_usb_then_play(tmp_path):
    a, b = piece("alpha"), piece("beta")
    usb, t = usb_script([a, b])
    report, lcd, s = emu(tmp_path, t + 500, usb=usb, wav=True)
    n = len(frames(a)) - 2
    assert replies(report) == [0x43] + [0x44] * n + [0x45] + [0x43] + [0x44] * n + [0x45], replies(report)
    assert lcd == host_ref(tmp_path, "emu2", [a, b]), "LIBRARY lists both, as host mode does"
    assert s and rms(s) == 0, "silent until PLAY"
    report, lcd, s = emu(tmp_path, t + 2500, usb=usb, keys=f"{t + 300}:PLAY,{t + 350}:PLAY^", wav=True)
    assert rms(s, len(s) // 2 - 44100) > 300, "playing, heard on the USB audio"


@emu_only
def test_9_3_power_cut_at_every_flash_write_of_a_save(tmp_path):
    a, b = piece("alpha"), piece("beta")
    usb, t = usb_script([a, b])
    refs = [host_ref(tmp_path, "cut0", []), host_ref(tmp_path, "cut1", [a]), host_ref(tmp_path, "cut2", [a, b])]
    report, _, _ = emu(tmp_path, t, usb=usb, flash=tmp_path / "whole.bin")
    ops = int(re.search(r"flash: (\d+) erases / programs", report)[1])
    assert ops >= 4, report[-500:]
    states = []
    for n in range(1, ops + 1):
        f = tmp_path / f"cut{n}.bin"
        report, _, _ = emu(tmp_path, t, usb=usb, flash=f, cut=n)
        assert f"power cut at op {n}" in report
        _, lcd, _ = emu(tmp_path, 1000, flash=f)               # power back on
        assert lcd in refs, f"cut at op {n}: the library is not one of: empty, alpha, alpha + beta"
        states.append(refs.index(lcd))
    assert states == sorted(states) and 1 in states, states  # never a piece back from an unfinished save
    _, lcd, _ = emu(tmp_path, 1000, flash=tmp_path / "whole.bin")
    assert lcd == refs[2]
    f = tmp_path / f"cut{states.index(1) + 1}.bin"             # after a cut, the next push works
    report, _, _ = emu(tmp_path, 4000, usb=usb_script([piece("gamma")])[0], flash=f)
    assert replies(report)[-1] == 0x45, replies(report)


@emu_only
def test_9_4_strict_timing_densest_piece_never_starves(tmp_path):
    d = dense()
    assert len(d) > 30000
    usb, t = usb_script([d], gap=60)
    report, _, s = emu(tmp_path, t + 10500, usb=usb, keys=f"{t + 200}:PLAY,{t + 250}:PLAY^", strict=True, wav=True)
    assert replies(report)[-1] == 0x45, "saved under on-chip timing"
    m = re.search(r"usb audio: .*\((\d+) empty, (\d+) of them underruns\)", report)
    assert m and m[1] == "0" and m[2] == "0", report[-800:]
    assert rms(s, len(s) // 2 - 5 * 44100) > 300, "10 s of the densest piece, heard"


def strict_densest(tmp_path, d):
    """d pushed and played 10 s under on-chip timing: (empty halves, underruns, rms of the last 5 s)"""
    usb, t = usb_script([d], gap=60)
    report, _, s = emu(tmp_path, t + 10500, usb=usb, keys=f"{t + 200}:PLAY,{t + 250}:PLAY^", strict=True, wav=True)
    assert replies(report)[-1] == 0x45, "saved under on-chip timing"
    m = re.search(r"usb audio: .*\((\d+) empty, (\d+) of them underruns\)", report)
    assert m, report[-800:]
    return m[1], m[2], rms(s, len(s) // 2 - 5 * 44100)


FM6_FIRST, KITS_FIRST = 72, 40                               # (v5 catalog: v4's 40, SLOOP's 32 kits, FM6's 8)


@emu_only
def fm6_presets():
    """FM6's presets as eng_fm6.c lists them: [(name, mono)]"""
    src = (APP / "engines/eng_fm6.c").read_text()
    return [(n, int(m)) for n, m in re.findall(r'^\s*\{"([^"]+)", \{[^}]*\}, \{[^}]*\}, -?\d+, (\d+), FX', src, re.M)]


def fm6_sixteen():
    """the most FM6 the firmware plays: its 3 FM6 channels (ENG_FM6_MAX) on polyphonic presets, each a 6-note chord a
    16th held a half note, so 18 FM6 notes always want the 16 voices (the rest of the channels silent)"""
    poly = [FM6_FIRST + k for k, (_, mono) in enumerate(fm6_presets()) if not mono][:3]
    best, bars = None, 1
    while True:
        chans = [Channel(r, [Note(s * 24, 48 + c * 4 + k * 3 + s % 3, 192, 100) for s in range(bars * 16) for k in range(6)],
                         sound=poly[c]) for c, r in enumerate(["lead", "pad", "chords"])]
        try:
            best, bars = (encode(Piece("fm6x16", 1400, bars * 384, chans)), chans), bars + 1
        except PieceError:
            return best


def host_render(tmp_path, d, name="p"):
    """the piece through the firmware's own player and synth on this computer (tests/render_piece.c): its report"""
    exe, f1p = tmp_path / "render_piece", tmp_path / f"{name}.f1p"
    if not exe.exists():
        subprocess.run(["cc", "-O1", "-Wno-unused-function", f"-I{APP}/firmware/src", f"-I{APP}/engines", "-o", str(exe),
                        str(APP / "tests/render_piece.c"), "-lm"], check=True)
    f1p.write_bytes(d)
    return subprocess.run([str(exe), str(f1p), str(tmp_path / f"{name}.wav"), "10"], capture_output=True, text=True,
                          check=True).stdout


@emu_only
def test_19_6_strict_timing_sixteen_fm6_voices(tmp_path):
    presets = fm6_presets()
    assert len(presets) == 8 and sum(m for _, m in presets) >= 1, presets      # (the table read: ROUND BASS is mono)
    d, chans = fm6_sixteen()
    assert len(chans) == 3 == int(re.search(r"#define ENG_FM6_MAX (\d+)u", (APP / "firmware/src/sloop_glue.c").read_text())[1])
    assert not [ch for ch in chans if presets[ch.sound - FM6_FIRST][1]], "no mono preset (one voice a channel)"
    host = host_render(tmp_path, d)
    assert " at once 16 (FM6 16)" in host, host                 # the firmware's synth sounds 16 FM6 voices at once
    empty, under, level = strict_densest(tmp_path, d)
    assert (empty, under) == ("0", "0") and level > 300


@emu_only
def test_21_5_strict_timing_densest_piece_on_sloop_kits(tmp_path):
    names = re.findall(r'"([^"]+)"', re.search(r"#define DS_KIT_NAME_LIST (.*)",
                                               (APP / "firmware/src/felucca_drumkits.h").read_text())[1])
    glitch = KITS_FIRST + names.index("GLITCH")             # (the costliest kit on the host, synth_test 21.5)
    for kit in (glitch, KITS_FIRST):
        d = dense([kit if r == "drums" else FM6_FIRST + c for c, r in enumerate(ROLES)])
        empty, under, level = strict_densest(tmp_path, d)
        assert (empty, under) == ("0", "0"), f"kit {kit}"
        assert level > 300, "heard"


PHYS_FIRST = 80                                                # (v5 catalog: after FM6's 72..79; US-20)


@emu_only
def test_20_6_strict_timing_densest_piece_all_on_phys(tmp_path):
    names = re.findall(r'^\s*\{"([^"]+)", \{PM_', (APP / "engines/eng_phys.c").read_text(), re.M)
    bowl = PHYS_FIRST + names.index("GLASS BOWL")           # (a bowed modal bank: the costliest of PHYS, DIGITAL and VOICE
    d = dense([bowl] * 8)                                    # a voice, SLOOP's cpu_baseline.txt; every channel on it, 16 voices)
    assert len(d) > 30000
    empty, under, level = strict_densest(tmp_path, d)
    assert (empty, under) == ("0", "0")
    # (a bowed sound retriggered every 16th never swells: quiet on the host too. Heard as loud as the firmware's own
    # code renders it on this computer, so no voice went missing under on-chip timing)
    exe, f1p = tmp_path / "render_piece", tmp_path / "bowl.f1p"
    subprocess.run(["cc", "-O1", "-Wno-unused-function", f"-I{APP}/firmware/src", f"-I{APP}/engines", "-o", str(exe),
                    str(APP / "tests/render_piece.c"), "-lm"], check=True)
    f1p.write_bytes(d)
    r = subprocess.run([str(exe), str(f1p), str(tmp_path / "bowl.wav"), "10"], capture_output=True, text=True, check=True)
    host = float(re.search(r"rms (\d+)", r.stdout)[1])
    assert host > 20 and level > 0.5 * host, (level, host)



SAMPLED_FIRST = 135                                           # (v11: PIANO, STRINGS, HORNS, SLOOP's SAMPLE engine; US-35)


@emu_only
def test_35_3_strict_timing_densest_piece_all_on_the_sampled_sounds(tmp_path):
    """the densest piece with PIANO, STRINGS and HORNS on the 8 channels (16 sampled voices, IMA ADPCM decoded from
    flash): no starved half under on-chip timing, heard as loud as the firmware's own code renders it here (a firmware
    without the samples plays the roles' defaults)"""
    d = dense([SAMPLED_FIRST + c % 3 for c in range(8)])
    assert len(d) > 30000
    host = host_render(tmp_path, d, "sampled")
    assert " at once 16 " in host, host                         # 16 sampled voices at once on the host
    empty, under, level = strict_densest(tmp_path, d)
    assert (empty, under) == ("0", "0")
    ref = float(re.search(r"rms (\d+)", host)[1])
    assert ref > 300 and 0.5 * ref < level < 2 * ref, (level, ref)

@emu_only
def test_70_6_the_real_firmware_save_then_play_composes_a_song_heard_on_usb(tmp_path, keys=None):
    """US-70: on the CI-built firmware, not host mode: NEW SONG (SAVE) then PLAY, no knob touched, composes a song
    (NEW SONG opens on a style, never EMPTY) that plays, heard on the USB audio, the PLAYER's chip amber (EVOLVE: US-90)"""
    keys = keys or "1600:SAVE,1650:SAVE^,1900:PLAY,1950:PLAY^"
    report, lcd, s = emu(tmp_path, 6000, keys=keys, wav=True)
    assert rms(s, len(s) // 2 - 44100) > 300, "a composed song, heard"
    amber = (255 >> 3, 176 >> 2, 32 >> 3)
    at = lambda x, y: tuple(lcd[(y * 240 + x) * 3:(y * 240 + x) * 3 + 3])
    # (2.0.0's PLAYER, US-107..111: no header chip; amber is the picked part's name and the song slider's played part)
    assert at(20, 20) == amber, ("the PLAYER: part 1 picked, its name amber", at(20, 20))
    assert at(62, 179) == amber, ("playing: the song's slider moved on, amber", at(62, 179))


@emu_only
def test_71_8_the_real_firmware_glo_gives_a_part_a_new_take_said_large_still_heard(tmp_path):
    """US-71: on the CI-built firmware: SAVE, PLAY composes and plays; GLO (the DRUMS part, the first, selected) makes a
    new take: `NEW DRUMS` large and amber where the position is, and the song plays on, heard on the USB audio"""
    keys = "1600:SAVE,1650:SAVE^,1750:SEQ,1780:SEQ^,1900:PLAY,1950:PLAY^,4500:GLO,4550:GLO^"
    report, lcd, s = emu(tmp_path, 5200, keys=keys, wav=True)
    assert said(lcd, "NEW DRUMS PLAYING"), "NEW DRUMS PLAYING on the footer (2.0.0: US-110, the news on the footer)"
    assert rms(s, len(s) // 2 - 22050) > 300, "the song plays on"


@emu_only
def test_76_11_the_real_firmware_seq_then_play_composes_a_song_its_chip_says_song(tmp_path):
    """US-76: on the CI-built firmware: SAVE, SEQ twice (EVOLVE, LOOP, SONG), PLAY composes a SONG (song.c's arc) that plays, heard on the
    USB audio; the PLAYER's chip is drawn as host mode draws `SONG` (pixel for pixel: the chip's corner)"""
    keys = "1600:SAVE,1650:SAVE^,1800:SEQ,1820:SEQ^,1850:SEQ,1870:SEQ^,1900:PLAY,1950:PLAY^"
    report, lcd, s = emu(tmp_path, 5000, keys=keys, wav=True)
    assert rms(s, len(s) // 2 - 22050) > 300, "a composed SONG, heard"
    p = tmp_path / "song.txt"
    p.write_text("1600 btn 9\n1800 btn 11\n1850 btn 11\n1900 btn 12\n5000 shot\n5100 end\n")
    run_host(p)
    ref = rgb565(APP / "build/host/song-5000.ppm")
    box = [(y * 240 + x) * 3 for y in range(2, 22) for x in range(0, 56)]
    assert all(lcd[i:i + 3] == ref[i:i + 3] for i in box), "the chip: SONG, as host mode draws it"


@emu_only
def test_77_13_the_real_firmware_sel_knob1_morphs_density_said_large_still_heard(tmp_path):
    """US-77: on the CI-built firmware: SAVE, PLAY composes and plays; SEL held + KNOB1 two detents up: `DENSITY 5/5`
    large and amber where the position is, the song composed again (gen_morph) and still heard on the USB audio"""
    keys = "1600:SAVE,1650:SAVE^,1750:SEQ,1780:SEQ^,1900:PLAY,1950:PLAY^,4000:SCL,4050:e2:2,4150:SCL^"
    report, lcd, s = emu(tmp_path, 5000, keys=keys, wav=True)
    assert said(lcd, "DENSITY 5/5 FROM BAR 1"), "DENSITY 5/5 on the footer (2.0.0: US-110)"
    assert rms(s, len(s) // 2 - 22050) > 300, "the song plays on"


@emu_only
def test_87_12_the_real_firmware_evolves_a_pop_song_six_minutes_never_silent_flash_untouched(tmp_path):
    """US-87: on the CI-built firmware: SAVE, PLAY composes POP (EVOLVE, the first time: US-90) and it evolves for 6 minutes: the
    USB audio never quiet for 2 s; the footer and the chip at the end as host mode draws them after the same steps
    (the same moves: host mode logs them: >= 6, >= 2 sound moves, >= 1 chapter); no flash write after the compose"""
    keys = "1600:SAVE,1650:SAVE^,1900:PLAY,1950:PLAY^"                       # (US-90: EVOLVE, the first time)
    f0, f1 = tmp_path / "a.bin", tmp_path / "b.bin"
    (tmp_path / "a").mkdir()
    r0, _, _ = emu(tmp_path / "a", 10000, keys=keys, flash=f0)
    report, lcd, s = emu(tmp_path, 362000, keys=keys, wav=True, flash=f1)
    ops = [re.search(r"flash: (\d+) erases / programs", r) for r in (r0, report)]
    assert ops[0] and ops[1] and ops[0][1] == ops[1][1], (ops, report[-500:])     # nothing written while it evolves
    win = 22050
    quiet = [rms(s, a, a + win) < 30 for a in range(44100 * 3, len(s) // 2 - win, win)]
    assert not any(all(quiet[i:i + 4]) for i in range(len(quiet))), "never quiet for 2 s"
    p = tmp_path / "evo.txt"
    p.write_text("1600 btn 9\n1900 btn 12\n362000 shot\n362100 end\n")
    log = run_host(p)[0]
    mv = re.findall(r"^ *\d+ ms  EVOLVE \d+ (\d+) \d+ ", log, re.M)
    assert len(mv) >= 6 and mv.count("25") >= 2 and "26" in mv, mv
    ref = rgb565(APP / "build/host/evo-362000.ppm")
    foot = [(y * 240 + x) * 3 for y in range(222, 238) for x in range(0, 240)]
    assert all(lcd[i:i + 3] == ref[i:i + 3] for i in foot), "the footer, as host mode"
    # (v52, US-109: the top is EVOLVE's one line, a move or `X IN n BARS`: its words follow the seed, salted by the clock
    # (decision 97), so host-tested (test_evolve 88.x, test_lights 108.4); here: the line is drawn, bright, on black)
    bright = lambda im: sum(1 for y in range(2, 22) for x in range(0, 240) if max(im[(y * 240 + x) * 3:(y * 240 + x) * 3 + 3]) >= 24)
    assert bright(lcd) > 150 and bright(ref) > 150, ("EVOLVE's line drawn", bright(lcd), bright(ref))


@emu_only
def test_88_8_the_real_firmware_shows_evolves_thinking_as_host_mode_draws_it(tmp_path):
    """US-88: on the CI-built firmware, POP evolving (SAVE, PLAY: US-90): at 10.5 s a move: one part's row lit in its
    colour and the move's words on the footer; at 16 s no row lit. The knob bar pixel for pixel as host mode draws it
    after the same steps. (2.0.0's PLAYER: no header; which move and its words follow the seed, whose salt is the clock
    at the first compose (decision 97): fm1-emu's clock is not host mode's, so those are host-tested: test_evolve 88.x)"""
    keys = "1600:SAVE,1650:SAVE^,1900:PLAY,1950:PLAY^"                       # (US-90: EVOLVE, the first time)
    p = tmp_path / "evo88.txt"
    p.write_text("1600 btn 9\n1900 btn 12\n10500 shot\n16000 shot\n16100 end\n")
    log = run_host(p)[0]
    assert re.search(r"^ *\d+ ms  EVOLVE 1 \d+ \d+ \S", log, re.M), "host mode: the first move"
    knobs = [(y * 240 + x) * 3 for y in range(186, 221) for x in range(0, 240)]
    for ms in (10500, 16000):
        (tmp_path / str(ms)).mkdir()
        _, lcd, _ = emu(tmp_path / str(ms), ms, keys=keys)
        ref = rgb565(APP / f"build/host/evo88-{ms}.ppm")
        assert all(lcd[i:i + 3] == ref[i:i + 3] for i in knobs), f"the knob bar at {ms} ms, as host mode"
        rows, host_rows = lit_rows(lcd), lit_rows(ref)
        if ms == 10500:
            assert sum(n > 5000 for n in rows) == 1 and sum(n > 5000 for n in host_rows) == 1, ("one part lit", rows, host_rows)
            foot = sum(1 for y in range(223, 240) for x in range(240) if max(lcd[(y * 240 + x) * 3:(y * 240 + x) * 3 + 3]) >= 24)
            assert foot > 150, ("the move's words on the footer", foot)
        else:
            assert max(rows) < 5000 and max(host_rows) < 5000, ("no move now: no row lit", rows, host_rows)


@emu_only
def test_83_11_the_real_firmware_build_rises_then_drops_louder(tmp_path):
    """US-83: on the CI-built firmware: SAVE, PLAY composes POP and plays; A#3 (BUILD) held ~2 bars, then let go: the
    USB audio rises across the build (the snare roll speeding up, the FILTER opening), then the DROP's downbeat is
    louder than the build's start; `DROP!` / `BUILD n/4` amber, large, where the position is"""
    keys = "1600:SAVE,1650:SAVE^,1750:SEQ,1780:SEQ^,1900:PLAY,1950:PLAY^,4000:A#3,8600:A#3^"
    report, lcd, s = emu(tmp_path, 8000, keys=keys)               # (held: BUILD n/4 on screen)
    assert any(said(lcd, f"BUILD {n}/4") for n in range(1, 5)), "BUILD n/4 on the footer (2.0.0: US-110)"
    report, lcd, s = emu(tmp_path, 12000, keys=keys, wav=True)
    r, w = 44100, s[-12 * 44100 * 2:]                                # (12 s from about the boot)
    early, late = rms(w, int(4.1 * r), int(5.0 * r)), rms(w, int(7.4 * r), int(8.5 * r))
    drop = max(rms(w, int(t * r), int((t + 0.25) * r)) for t in [8.6 + 0.05 * k for k in range(50)])
    assert late > 1.1 * early > 0 and drop > 1.1 * early, (early, late, drop)


@emu_only
def test_83_11_the_real_firmware_key_up_moves_the_bass_a_semitone(tmp_path):
    """US-83: a bass-only piece pushed over USB, PLAY, D#4 (KEY +1): its A2 (110 Hz) sounds a semitone higher from
    the next bar on the USB audio (autocorrelation, as host mode's test_perform)"""
    from test_perform import BASS, f0
    usb, t = usb_script([BASS])
    keys = f"{t + 300}:PLAY,{t + 350}:PLAY^,{t + 2600}:D#4,{t + 2650}:D#4^"
    report, lcd, s = emu(tmp_path, t + 7000, usb=usb, keys=keys, wav=True)
    w = s[-int(6.5 * 44100) * 2:]                                    # (the last 6.5 s: from about the PLAY)
    lo = [f0(w, a, a + 0.3) for a in (0.6, 1.0, 2.6)]
    hi = [f0(w, a, a + 0.3) for a in (4.6, 5.0)]
    assert all(100 < x < 120 for x in lo) and all(1.04 < x / lo[0] < 1.08 for x in hi), (lo, hi)


@emu_only
def test_83_11_the_real_firmware_edit_opens_at_the_drums_notes(tmp_path):
    """US-83: SAVE, PLAY composes POP, PLAY stops, EDIT on its DRUMS (channel 1): the kick, snare, hats are on the
    roll at once (OCT -2), no OCT press: the drums' colour fills cells"""
    keys = "1600:SAVE,1650:SAVE^,1750:SEQ,1780:SEQ^,1900:PLAY,1950:PLAY^,3500:PLAY,3550:PLAY^,3800:EDIT,3850:EDIT^"
    report, lcd, s = emu(tmp_path, 4300, keys=keys)
    red = sum(1 for y in range(26, 26 + 27 * 6) for x in range(24, 24 + 16 * 13)
              if tuple(lcd[(y * 240 + x) * 3:(y * 240 + x) * 3 + 3]) == (255 >> 3, 93 >> 2, 115 >> 3))
    assert red > 60, red


@emu_only
def test_82_13_the_real_firmware_rec_six_notes_play_the_lead_states_them_heard(tmp_path):
    """US-82: on the CI-built firmware: LIBRARY REC (MIDI OUT on), SAVE (NEW SONG, POP 116), REC: a bar of clicks, then
    C4 E4 G4 E4 D4 C4 on eighths on the note keys; after 2 bars PLAY composes on the idea: the lead's notes going out
    on USB MIDI (part 3, channel 3) in the bar of its first one hold C E G E D C in order, and the song is heard"""
    t, keys = 2000 + 2069 + 30, ["1600:REC", "1650:REC^", "1800:SAVE", "1850:SAVE^", "2000:REC", "2050:REC^"]
    for i, n in enumerate(["C4", "E4", "G4", "E4", "D4", "C4"]):
        keys += [f"{t + i * 259}:{n}", f"{t + i * 259 + 150}:{n}^"]
    keys += ["8600:PLAY", "8650:PLAY^"]
    report, lcd, s = emu(tmp_path, 13200, keys=",".join(keys), wav=True)
    on = []
    for m in re.finditer(r"\[\s*(\d+) ms\] usb in:\s+([0-9a-f ]+)", report):
        b = bytes.fromhex(m[2].replace(" ", ""))
        k = 0                                                  # (fm1-live logs raw MIDI bytes: `92 3c 64`, `f8`)
        while k < len(b):
            st = b[k]
            if st & 0xF0 in (0x80, 0x90, 0xA0, 0xB0, 0xE0) and k + 2 < len(b):
                if st == 0x92 and b[k + 2]:
                    on.append((int(m[1]), b[k + 1]))
                k += 3
            elif st & 0xF0 in (0xC0, 0xD0):
                k += 2
            else:
                k += 1
    assert on, "no lead notes on USB MIDI"
    bar = 60000 * 4 / 116
    first = [p % 12 for ms, p in on if ms - on[0][0] < bar - 30]
    it = iter(first)                            # (in order; a note on beat 1 or 3 that clashes with the chord is sung
    near = lambda a, w: min((a - w) % 12, (w - a) % 12)   # as its nearest chord tone, gen.c idea_fit: the seed, drawn
    assert all(any(near(a, w) <= (2 if k in (0, 4) else 0) for a in it)   # from the clock, picks the chords)
               for k, w in enumerate([0, 4, 7, 4, 2, 0])), first
    assert rms(s, len(s) // 2 - 22050) > 300, "the song, heard"


def test_9_5_missing_emulator_or_firmware_is_a_visible_skip(tmp_path):
    sh = APP / "tests/emu_e2e.sh"
    r = subprocess.run(["sh", str(sh)], env={**os.environ, "FM1_LIVE": str(tmp_path / "none")}, capture_output=True, text=True)
    assert r.returncode == 0 and r.stdout.startswith("emu e2e: SKIP") and "fm1-live" in r.stdout
    r = subprocess.run(["sh", str(sh)], env={**os.environ, "FM1_LIVE": "/bin/sh", "FM1_FWSC": str(tmp_path / "x.fwsc")},
                       capture_output=True, text=True)
    assert r.returncode == 0 and r.stdout.startswith("emu e2e: SKIP") and ".fwsc" in r.stdout
    gate = (APP / "check.sh").read_text()
    assert re.search(r"^sh tests/emu_e2e\.sh(\s+#.*)?$", gate, re.M), "the gate runs it, its line shown"


def test_9_5_fm1c_emu_starts_the_emulator(tmp_path):
    fake = tmp_path / "fm1-live"
    fake.write_text("#!/bin/sh\necho \"ARGS $*\"\n")
    fake.chmod(0o755)
    fw = tmp_path / "c.fwsc"
    fw.write_bytes(b"x")
    os.environ["FM1C_LIVE"] = str(fake)
    try:
        r = fm1c("emu", "--fwsc", fw, "--flash", tmp_path / "lib/f.bin")
        assert r.returncode == 0 and f"ARGS --fwsc {fw} --usb --flash {tmp_path / 'lib/f.bin'}" in r.stdout, r.stdout + r.stderr
        assert (tmp_path / "lib").is_dir()
        r = fm1c("emu", "--fwsc", tmp_path / "none.fwsc")
        assert r.returncode == 2 and "no COMPOSER firmware" in r.stderr and "Traceback" not in r.stderr
        os.environ["FM1C_LIVE"] = str(tmp_path / "nothing")
        r = fm1c("emu", "--fwsc", fw)
        assert r.returncode == 2 and "get_emu.sh" in r.stderr
    finally:
        os.environ.pop("FM1C_LIVE", None)


def test_7_3_default_port_is_the_fm1s_usb_name(monkeypatch):
    from test_link import fake_rtmidi
    fake_rtmidi(monkeypatch, ["Felucca (emu)"], ["Felucca (emu)"])
    monkeypatch.delenv("FM1C_PORT", raising=False)
    assert isinstance(link.open_port(None), link.MidiPort)
    fake_rtmidi(monkeypatch, ["other"], ["other"])
    with pytest.raises(link.PortError, match="FM-1"):
        link.open_port(None)


ENC_SELECT, ENC_KNOB1, ENC_KNOB2 = 0, 2, 3                  # fm1-emu's matrix encoders (FM-1 order: platform.c)
BTN_FX = "FX"


def fx_all_up(t):
    """(US-89: the pages) encoder turns and FX presses (emulator FM1_BENCH_KEYS, host lines) setting, on all 8 channels
    from the FX screen, BASS and TREBLE to +12 (MIX: KNOB3, KNOB4; both shelves running), then SPACE, ECHO, WIDTH, DRIVE
    to 127 (EFFECTS: KNOB1..4), FX four times back to MIX (US-91, US-101: ADSR the 4th page, SONG the 5th), SELECT the next; the last channel left on EFFECTS. Each turn
    played out before the next (fm1-emu moves a contact every 2 ms: a detent takes 8 ms, so 128 detents ~1 s)"""
    emu_k, host_k, at = [], [], t

    def turn(enc, d):
        nonlocal at
        emu_k.append(f"{at}:e{enc}:{d}")
        host_k.append(f"{at} enc {enc} {d}")      # (127: host mode takes a turn as a signed byte)
        at += 8 * abs(d) + 300   # (300 ms: at full load, every effect on 8 parts, the UI may take its turns late; 150 missed one, 1 run in 3)

    def fx():
        nonlocal at
        emu_k.extend([f"{at}:{BTN_FX}", f"{at + 50}:{BTN_FX}^"])
        host_k.append(f"{at} btn 2")
        at += 700   # (a button is one bit an edge until the UI takes it: at full load a pass that redraws a page outlasts
                    # 250 ms, so two FX 200 ms apart counted once, left SONG, where SELECT is not the channel: CI 47372988657)

    for ch in range(8):
        turn(4, 12)
        turn(5, 12)
        fx()
        for enc in (2, 3, 4, 5):
            turn(enc, 127)
        if ch < 7:
            fx()
            fx()
            fx()
            fx()                                  # (US-91, US-101: FILTER, ADSR, SONG, then MIX)
            turn(ENC_SELECT, 1)
    return emu_k, host_k, at


@emu_only
def test_18_9_strict_timing_densest_piece_every_effect(tmp_path):
    """the densest piece with SPACE, ECHO, WIDTH, DRIVE at 127 and (US-89) BASS, TREBLE at +12 on all 8 channels: no
    empty audio half; the EFFECTS page at the end is host mode's, pixel for pixel (every value really set)"""
    d = dense()
    usb, t = usb_script([d], gap=60)
    emu_k, _, at = fx_all_up(t + 600)
    keys = [f"{t + 200}:PLAY", f"{t + 250}:PLAY^", f"{t + 400}:FX", f"{t + 450}:FX^"] + emu_k
    report, lcd, s = emu(tmp_path, at + 10500, usb=usb, keys=",".join(keys), strict=True, wav=True)
    m = re.search(r"usb audio: .*\((\d+) empty, (\d+) of them underruns\)", report)
    assert m and m[1] == "0" and m[2] == "0", report[-800:]
    assert rms(s, len(s) // 2 - 5 * 44100) > 300, "the densest piece, every effect on, heard"
    lines, h = [], 100
    for f in frames(d):
        lines.append(f"{h} sysex {f.hex()}")
        h += 2
    _, host_k, h2 = fx_all_up(h + 600)
    lines += [f"{h + 200} btn 12", f"{h + 400} btn 2"] + host_k + [f"{h2 + 500} shot", f"{h2 + 600} end"]
    p = tmp_path / "fxref.txt"
    p.write_text("\n".join(lines) + "\n")
    log, _ = run_host(p)
    from test_fx import fx_page
    head, page, v = fx_page(log, h2 - 6000)        # (from before the last FX press: 4 turns of 127 at 1316 ms each after it)
    assert (head, page) == ("FX 8 FX", "EFFECTS") and [v[k] for k in ("SPACE", "ECHO", "WIDTH", "DRIVE")] == [127] * 4, (head, v)
    assert lcd == rgb565(APP / f"build/host/fxref-{h2 + 500}.ppm"), "the emulator's EFFECTS page: every effect at 127"


@emu_only
def test_89_4_the_real_firmware_mix_volume_down_quieter_pan_left_right_quieter(tmp_path):
    """US-89: a one-channel held saw pushed over USB, PLAY, FX (MIX): KNOB2 50 detents left (PAN L50): the right side of
    the USB audio far quieter; KNOB2 back to C, KNOB1 60 down (VOLUME 40): both sides quieter; FX FX: the FILTER page"""
    from test_mix import held
    usb, t = usb_script([held("lvl", 1)])
    keys = [f"{t + 300}:PLAY", f"{t + 350}:PLAY^", f"{t + 800}:FX", f"{t + 850}:FX^", f"{t + 2000}:e{ENC_KNOB2}:-50",
            f"{t + 4000}:e{ENC_KNOB2}:50", f"{t + 5000}:e{ENC_KNOB1}:-60", f"{t + 7000}:FX", f"{t + 7050}:FX^", f"{t + 7200}:FX",
            f"{t + 7250}:FX^"]
    report, lcd, s = emu(tmp_path, t + 7800, usb=usb, keys=",".join(keys), wav=True)
    w, r = s[-int(7.8 * 44100) * 2:], 44100                          # (from the push's end)
    def side(a, b, k):
        seg = w[int(a * r) * 2 + k:int(b * r) * 2:2]
        return (sum(x * x for x in seg) / max(1, len(seg))) ** 0.5
    l0, r0 = side(1.0, 1.9, 0), side(1.0, 1.9, 1)
    l1, r1 = side(3.0, 3.9, 0), side(3.0, 3.9, 1)
    l2, r2 = side(6.0, 6.9, 0), side(6.0, 6.9, 1)
    assert r1 < 0.5 * r0 and l1 > 0.9 * l0, (l0, r0, l1, r1)
    assert l2 < 0.75 * l0 and r2 < 0.75 * r0, (l0, r0, l2, r2)


def dense_sections():
    """dense() with a section on every bar (as many as fit beside the notes, at most 24)"""
    from fm1c.piece import Section, decode
    p = decode(dense())
    while True:
        bars = p.len_ticks // 384
        p.sections = [Section(b * 384, f"BAR{b + 1}") for b in range(min(24, bars))]
        try:
            return encode(p), len(p.sections)
        except PieceError:                                   # (the table needs room: one bar less)
            p.len_ticks -= 384
            for c in p.channels:
                c.notes = [n for n in c.notes if n.tick < p.len_ticks]



from test_sections import test_23_6_strict_timing_densest_piece_a_section_jump_every_bar  # noqa: E402,F401  (run here by tests/emu_e2e.sh)
from test_live import test_24_6_strict_timing_densest_piece_and_4_live_notes, test_24_4_midi_in_raw_bytes_through_the_jack_parser_in_the_emulator  # noqa: E402,F401  (run here by tests/emu_e2e.sh)
from test_steps import test_25_6_strict_timing_8_tracks_64_steps_chords_swing_60  # noqa: E402,F401  (run here by tests/emu_e2e.sh)
from test_voices import test_30_7_strict_timing_densest_piece_4_mono_glide_channels  # noqa: E402,F401  (run here by tests/emu_e2e.sh)
from test_unison import test_60_4_strict_timing_densest_piece_every_channel_unison  # noqa: E402,F401  (run here by tests/emu_e2e.sh)
from test_live_send import test_34_6_strict_timing_live_switch_on_the_densest_piece  # noqa: E402,F401  (run here by tests/emu_e2e.sh)
from test_release import test_61_2_oct_minus_at_power_on_is_the_usb_rescue_answering_as_fm1_000  # noqa: E402,F401  (run here by tests/emu_e2e.sh)
from test_hub import test_86_7_strict_timing_densest_piece_all_singing_or_all_grain  # noqa: E402,F401  (run here by tests/emu_e2e.sh)


@emu_only
@pytest.mark.parametrize("chip", ["p25q80", "uc25hq80"])
def test_102_2_the_real_firmware_on_a_store_of_random_bytes_boots_composes_saves_code_and_key_mac_untouched(tmp_path, chip):
    """US-102 (safe to install on any FM-1: whatever another firmware left in 0x97000..0xFCFFF): the CI-built firmware
    on a flash whose whole store (library, staging, blobs, settings) is random bytes boots, composes (SAVE, PLAY),
    saves (SAVE), and after a power cycle shows its library (not the empty one); every byte below 0x97000 (the boot
    head, its code) and from 0xFD000 (key_mac) as before; on both flash parts FM-1s ship with"""
    import random
    (tmp_path / "a").mkdir(), (tmp_path / "b").mkdir(), (tmp_path / "c").mkdir()
    f0 = tmp_path / "f0.bin"
    emu(tmp_path / "a", 1500, flash=f0, chip=chip)                          # an image holding this firmware
    img = bytearray(f0.read_bytes())
    assert len(img) == 1 << 20
    rnd = random.Random(102)
    img[0x97000:0xFD000] = bytes(rnd.getrandbits(8) for _ in range(0xFD000 - 0x97000))
    before = bytes(img)
    fj = tmp_path / "junk.bin"
    fj.write_bytes(before)
    keys = "1600:SAVE,1650:SAVE^,2600:PLAY,2650:PLAY^,9000:PLAY,9050:PLAY^,9500:SAVE,9550:SAVE^"
    r1, _, _ = emu(tmp_path, 11000, keys=keys, flash=fj, chip=chip)
    assert int(re.search(r"flash: (\d+) erases / programs", r1)[1]) > 0, r1[-500:]   # composed and saved over the junk
    _, lcd, _ = emu(tmp_path / "b", 2500, flash=fj, chip=chip)                       # power back on: the library
    after = fj.read_bytes()
    assert after[:0x97000] == before[:0x97000], "the boot head and the code untouched"
    assert after[0xFD000:] == before[0xFD000:], "key_mac and the globals' tail untouched"
    f1 = tmp_path / "f1.bin"
    f1.write_bytes(f0.read_bytes())
    _, empty, _ = emu(tmp_path / "c", 2500, flash=f1, chip=chip)                     # the same firmware, an empty library
    assert lcd != empty, "the saved song is in the library after the power cycle"
