"""The screen tour: COMPOSER in host mode visits each screen with real pieces (pushed over SysEx, the real transfer
path) and writes build/screens/<name>.png plus a contact sheet, build/screens/tour.png.
   python tools/screens.py [out_dir]          (needs Pillow; builds the host firmware with tests/host_e2e.sh)"""
import random, struct, subprocess, sys
from pathlib import Path

APP = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(APP / "tools"))
from fm1c import link  # noqa: E402
from fm1c.piece import Piece, Channel, Note, Section, encode  # noqa: E402

BTN = dict(OCT_DOWN=0, OCT_UP=1, FX=2, SEL=3, ENV=4, LFO=5, EDIT=6, GLO=7, HOME=8, SAVE=9, ARP=10, SEQ=11, PLAY=12, REC=13)
ENC = dict(SELECT=0, ALGORITHM=1, KNOB1=2, KNOB2=3, KNOB3=4, KNOB4=5, PRESETS=6)
ROLES = ["lead", "chords", "bass", "drums", "pad", "arp", "counter", "percussion"]


def piece(name, nch, bars, tempo_x10, sections=(), seed=1):
    r = random.Random(seed)
    chans = []
    for c in range(nch):
        role = ROLES[c]
        notes, base = [], {"bass": 36, "drums": 36, "percussion": 42}.get(role, 55 + c * 2)
        for t in range(0, bars * 384, 96 if role in ("drums", "percussion") else 48):
            if r.random() < (0.9 if role == "drums" else 0.45):
                notes.append(Note(t, base + (r.choice((0, 2, 4, 7, 9, 12)) if role not in ("drums",) else r.choice((0, 2, 6))), 40, 70 + r.randrange(50)))
        chans.append(Channel(role, notes))
    secs = [Section(i * bars * 384 // len(sections), s) for i, s in enumerate(sections)]
    return encode(Piece(name, tempo_x10, bars * 384, chans, secs, (2, 1) if secs else None))


def push(t, data):
    out = [f"{t} sysex {link.frame(3, struct.pack('<I', len(data))).hex()}"]
    for off in range(0, len(data), 256):
        t += 2
        out.append(f"{t} sysex {link.frame(4, struct.pack('<I', off) + data[off:off + 256]).hex()}")
    t += 2
    out.append(f"{t} sysex {link.frame(5).hex()}")
    return out, t + 10


def tour():
    """script lines and [(ms, screen name)]"""
    lines, t, shots = ["200 shot"], 300, [(200, "0-start")]      # (the start screen, before the first piece arrives)
    for p in (piece("rainy night lofi", 4, 8, 780, seed=3),
              piece("funk classic suite", 6, 16, 1080, ("intro", "verse", "hook", "verse2", "hook2", "outro"), seed=5),
              piece("cinematic sunrise", 8, 32, 900, ("dawn", "rise", "peak", "fade"), seed=7)):
        l, t = push(t, p)
        lines += l
        t += 200

    def at(dt, what):
        nonlocal t
        t += dt
        lines.append(f"{t} {what}")

    def shot(name, dt=600):
        nonlocal t
        t += dt
        lines.append(f"{t} shot")
        shots.append((t, name))

    shot("1-library", 800)
    at(100, f"enc {ENC['SELECT']} 1")             # the second piece (sections)
    shot("1b-library-moved", 300)
    at(100, f"btn {BTN['PLAY']}")                 # opens it, playing
    shot("2-player-playing", 1800)
    at(100, f"btn {BTN['FX']}")
    shot("3-fx", 500)
    at(100, f"btn {BTN['HOME']}")
    at(300, f"btn {BTN['PLAY']}")                 # stop
    at(400, f"btn {BTN['EDIT']}")
    shot("4-edit", 500)
    at(100, f"btn {BTN['HOME']}")
    at(300, f"btn {BTN['LFO']}")
    shot("5-steps", 500)
    at(100, f"btn {BTN['HOME']}")
    at(300, f"btn {BTN['ARP']}")
    shot("6-keys", 500)
    at(100, f"btn {BTN['ARP']}")
    shot("2b-player-stopped", 500)
    at(100, f"btn {BTN['HOME']}")
    at(400, f"btn {BTN['SAVE']}")
    shot("7-newsong", 600)
    at(100, f"btn {BTN['HOME']}")
    return lines, shots, t + 300


README_SHOTS = ("0-start", "1b-library-moved", "2-player-playing", "3-fx", "5-steps", "4-edit")


def main(out=None):
    from PIL import Image
    out = Path(out or APP / "build/screens")
    out.mkdir(parents=True, exist_ok=True)
    lines, shots, end = tour()
    script = out / "tour.txt"
    script.write_text("\n".join(lines + [f"{end} end"]) + "\n")
    r = subprocess.run(["sh", str(APP / "tests/host_e2e.sh"), str(script)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stderr[-2000:])
    imgs = []
    for ms, name in shots:
        ppm = APP / f"build/host/tour-{ms}.ppm"
        im = Image.open(ppm).convert("RGB")
        im.save(out / f"{name}.png")
        imgs.append((name, im))
    scale, pad = 2, 16
    w, h = 240 * scale, 240 * scale
    cols = 4
    rows = (len(imgs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (w + pad) + pad, rows * (h + pad + 20) + pad), (40, 40, 44))
    from PIL import ImageDraw
    d = ImageDraw.Draw(sheet)
    for i, (name, im) in enumerate(imgs):
        x, y = pad + (i % cols) * (w + pad), pad + (i // cols) * (h + pad + 20)
        sheet.paste(im.resize((w, h), Image.NEAREST), (x, y + 20))
        d.text((x, y + 4), name, fill=(220, 220, 220))
    sheet.save(out / "tour.png")
    pick = dict(imgs)                                                   # the README's picture: six screens, 3 x 2
    six = [pick[n] for n in README_SHOTS]
    gap = 12
    rd = Image.new("RGB", (3 * (w + gap) + gap, 2 * (h + gap) + gap), (24, 26, 32))
    for i, im in enumerate(six):
        rd.paste(im.resize((w, h), Image.NEAREST), (gap + (i % 3) * (w + gap), gap + (i // 3) * (h + gap)))
    rd.save(out / "readme.png")
    print(out / "tour.png")


if __name__ == "__main__":
    main(*(sys.argv[1:2]))
