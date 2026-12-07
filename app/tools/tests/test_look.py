"""US-55: the COMPOSER firmware's look, through host mode: the header, the knob bar, the picked row, the role colours,
long names cut to their boxes, anti-aliased text, read off the SCREEN lines and the screen's pixels."""
import re, sys
import pytest
from conftest import APP, UI, knobs, lib_rows, run_host, screen_raw as screen_full, rgb565, LEFT

sys.path.insert(0, str(APP / "tools"))
import screens  # noqa: E402  (the screen tour: pieces, buttons, encoders)
from screens import BTN, ENC, piece, push  # noqa: E402

ROLE_RGB = {"lead": (255, 138, 61), "chords": (123, 211, 137), "bass": (108, 140, 255), "drums": (255, 93, 115),
            "pad": (94, 200, 229), "arp": (61, 219, 176), "counter": (255, 210, 63), "percussion": (199, 125, 255)}


def run(tmp_path, name, lines, end):
    p = tmp_path / f"{name}.txt"
    p.write_text("\n".join(lines + [f"{end} end"]) + "\n")
    return run_host(p)[0]


def ppm(name, ms):
    from PIL import Image
    return Image.open(APP / f"build/host/{name}-{ms}.ppm").convert("RGB")


def near(px, rgb, tol=10):
    return all(abs(a - b) <= tol for a, b in zip(px, rgb))


def tour(tmp_path):
    lines, shots, end = screens.tour()
    return run(tmp_path, "tour", lines, end), dict((n, ms) for ms, n in shots)


def head(log, t0, t1):
    """the header as last drawn in [t0, t1]: chip, title, figure"""
    h = {}
    for ms, y, x, c, txt in screen_full(log):
        if t0 <= ms <= t1:
            if y in (UI.CHIP, UI.PCHIP) and x == 13:   # (US-109: the PLAYER's slim header, its chip at y 5)
                h = {"chip": txt}
            elif 13 < x < 150 and (y in (UI.TITLE, UI.TITLE + 1) or y == UI.RIGHT and x < 100):   # (a long one smaller, lower)
                h["title"], h["tx"], h["tf"] = txt, x, "UI_M" if y == UI.TITLE else "UI_S"
            elif x >= 150 and y in (UI.RIGHT, UI.TITLE):
                h["right"] = txt
    return h


def window(shots, name):
    """the ms span that ends at a shot: from the shot before it"""
    order = sorted(shots.values())
    t = shots[name]
    prev = max([s for s in order if s < t], default=0)
    return prev + 1, t


def test_55_1_every_screen_opens_with_its_header(tmp_path):
    log, shots = tour(tmp_path)
    left = "-0:3"                               # (US-109: the PLAYER's figure is the seconds left; the tempo is on the knob bar)
    want = {"1-library": ("LIBRARY", None, "3 PIECES"), "2-player-playing": ("PLAY", "funk classic suite", left),
            "3-fx": ("FX", "MIX \u00b7 1 LEAD", "1/5"), "4-edit": ("EDIT", "1 LEAD", "BAR 1  1/16"), "5-steps": ("STEPS", "1 LEAD", "1-16"),
            "2b-player-stopped": ("STOP", "funk classic suite", left), "7-newsong": ("NEW SONG", None, "116 BPM")}
    for shot, (chip, title, right) in want.items():
        h = head(log, 0, shots[shot])
        assert h["chip"] == chip and h["right"].startswith(right) and (right != left or LEFT.fullmatch(h["right"])), (shot, h)
        assert title or "title" not in h, (shot, h)
        if title:
            assert h["title"].rstrip(".") and title.startswith(h["title"].rstrip(".")), (shot, h)


def test_55_2_the_knob_bar_names_what_each_knob_sets_and_follows_it(tmp_path):
    log, shots = tour(tmp_path)
    want = {"1-library": [("SELECT", "PICK"), ("PLAY", "OPEN"), ("SAVE", "NEW"), ("FX", "DELETE")],
            "2-player-playing": [("PART 1", "LEAD"), ("TEMPO", "108"), ("VOICE", "POLY"), ("GLIDE", "0")],
            "4-edit": [("GRID", "1/16"), ("LENGTH", "1/16"), ("VEL", "100"), ("NOTE", "NEW")],
            "5-steps": [("PART 1", "LEAD"), ("LENGTH", "1"), ("VEL", "100"), ("LOOP", "OFF")],
            "6-keys": [("PART 1", "LEAD"), ("TEMPO", "108"), ("SCALE", "MAJ"), ("ROOT", "D")],
            "7-newsong": [("PARTS", "4"), ("TEMPO", "116"), ("LENGTH", "8"), ("PART", "1")]}
    for shot, k in want.items():
        assert knobs(log, *window(shots, shot)) == k, (shot, knobs(log, *window(shots, shot)))
    lines, t = push(100, piece("knobs", 4, 4, 1000))
    lines += [f"{t + 100} btn {BTN['PLAY']}", f"{t + 300} btn {BTN['PLAY']}",                 # opened, then stopped
              f"{t + 500} enc {ENC['KNOB2']} 2", f"{t + 700} enc {ENC['KNOB1']} 1", f"{t + 900} enc {ENC['KNOB3']} 4",
              f"{t + 1100} btndown {BTN['SEL']}", f"{t + 1300} enc {ENC['KNOB3']} 5", f"{t + 1500} btnup {BTN['SEL']}"]
    log = run(tmp_path, "knobs", lines, t + 1700)
    assert knobs(log, t + 500, t + 699)[1] == ("TEMPO", "102")
    assert knobs(log, t + 700, t + 899)[0] == ("PART 2", "CHORDS")
    assert knobs(log, t + 900, t + 1099)[2] == ("VOICE", "LEGATO")                            # POLY, four on: LEGATO (US-60: past MONO LO / HI)
    assert knobs(log, t + 1100, t + 1299)[2:] == [("ENERGY", "0"), ("SWING", "0")]            # SEL held: the macros
    assert knobs(log, t + 1300, t + 1499)[2] == ("ENERGY", "+5")
    assert knobs(log, t + 1500, t + 1700)[2] == ("VOICE", "LEGATO")                           # let go: the voice again


def test_55_3_only_the_picked_row_is_amber_and_the_chip_shows_play_stop_rec(tmp_path):
    log, shots = tour(tmp_path)
    rows = lib_rows(log, *window(shots, "1b-library-moved"))
    assert [p for p, _ in rows] == [False, True, False] and rows[1][1] == "funk classic suite", rows
    def amber(x, t0, t1, ys):
        last = {}
        for ms, y, xx, c, txt in screen_full(log):
            if t0 <= ms <= t1 and xx == x and y in ys:
                last[y] = c == UI.ACC
        return [last[y] for y in sorted(last)]
    t0, t1 = window(shots, "2-player-playing")
    assert amber(30, 0, t1, [UI.strip(c, True, 6) for c in range(6)]) == [True] + [False] * 5   # (US-109: role at x 30)
    fxv = [(x, c) for ms, y, x, c, txt in screen_full(log) if window(shots, "3-fx")[0] <= ms <= shots["3-fx"] and y == UI.FX_VAL]
    assert [x for x, _ in fxv][-4:] == [2, 62, 122, 182] and all(c == UI.ACC for _, c in fxv), fxv   # (US-89) the 4 values, amber
    assert amber(20, 0, shots["7-newsong"], [UI.ns(i) for i in range(4)]) == [True] + [False] * 3
    assert near(ppm("tour", shots["2-player-playing"]).getpixel((9, 13)), (255, 176, 32))     # PLAY: amber
    assert near(ppm("tour", shots["2b-player-stopped"]).getpixel((9, 13)), (40, 43, 52))      # STOP: grey
    lines, t = push(100, piece("rec", 4, 4, 1200))
    lines += [f"{t + 100} btn {BTN['PLAY']}", f"{t + 500} btn {BTN['REC']}",                # REC while it plays
              f"{t + 600} shot", f"{t + 6000} shot"]
    log = run(tmp_path, "rec", lines, t + 6100)
    chips = [txt for ms, y, x, c, txt in screen_full(log) if y in (UI.CHIP, UI.PCHIP) and x == 13 and ms > t + 500]
    assert "IN" in chips and "REC" in chips and chips.index("IN") < chips.index("REC"), chips
    assert near(ppm("rec", t + 6000).getpixel((9, 13)), (255, 72, 72))                        # REC: red


def test_55_4_each_part_keeps_its_roles_colour_on_every_screen(tmp_path):
    log, shots = tour(tmp_path)
    roles = ["lead", "chords", "bass", "drums", "pad", "arp"]
    im = ppm("tour", shots["2-player-playing"])
    def hue(px):                                # (US-108: the light, bright or dim, is its role's colour)
        n = sum(px) or 1
        return min(ROLE_RGB, key=lambda k: sum((a / n - b / sum(ROLE_RGB[k])) ** 2 for a, b in zip(px, ROLE_RGB[k])))
    for ch, r in enumerate(roles):                                                            # PLAYER: the light
        top, h = UI.row(ch, True, 6)
        px = max((im.getpixel((x, y)) for x in range(8, 15) for y in range(top + 1, top + h - 1)), key=lambda c: max(c) - min(c))
        assert max(px) - min(px) > 30 and hue(px) == r, (r, px)   # (the light's most coloured pixel, lit or dim)
    im = ppm("tour", shots["5-steps"])
    for ch, r in enumerate(roles):                                                            # STEPS: the row's tick, its notes
        y = 28 + ch * 13
        assert near(im.getpixel((16, y + 6)), ROLE_RGB[r]), (r, im.getpixel((16, y + 6)))
        cells = [im.getpixel((24 + i * 13 + 6, y + 6)) for i in range(16)]
        assert any(near(c, ROLE_RGB[r]) for c in cells), (r, cells)
        others = [v for k, v in ROLE_RGB.items() if k != r]
        assert not any(near(c, o, 4) for c in cells for o in others), (r, cells)
    im = ppm("tour", shots["7-newsong"])
    for i, r in enumerate(["drums", "bass", "chords", "lead"]):                               # NEW SONG: each part's mark
        px = max((im.getpixel((x, y)) for x in range(4, 18) for y in range(UI.ns(i) - 2, UI.ns(i) + 16)), key=lambda c: max(c) - min(c))
        assert max(px) - min(px) > 30 and hue(px) == r, (r, px)


def text_w(font, s):
    h = (APP / "firmware/gen/ui_font.h").read_text()
    adv = [int(v) for v in re.search(rf"{font}_ADV\[\d+\] = \{{([^}}]*)\}}", h)[1].replace("\n", " ").split(",") if v.strip()]
    s = s.replace("\\xC2\\xB7", "  ").replace("\u00b7", "  ")   # (US-82: the middle dot, two spaces wide, gfx.c ch_adv)
    return sum(adv[(ord(c) if 32 <= ord(c) <= 126 else 63) - 32] for c in s)


def test_55_5_long_names_are_cut_to_their_boxes_and_a_scroll_bar_shows_where_you_are(tmp_path):
    long = "A VERY LONG PIECE NAME XX"[:24]                                                  # (US-68: wider than 206 px)
    lines, t = [], 100
    for i in range(6):
        l, t = push(t, piece(f"p{i}", 2, 2, 1000))
        lines += l
        t += 50
    l, t = push(t, piece(long, 8, 4, 1234))
    lines += l
    lines += [f"{t + 200} shot", f"{t + 400} btn {BTN['PLAY']}", f"{t + 1400} shot"]
    log = run(tmp_path, "long", lines, t + 1500)
    rows = lib_rows(log, 0, t + 200)
    assert len(rows) == 4 and rows[0] == (True, long[:len(rows[0][1]) - 2] + "..") and rows[0][1].endswith(".."), rows
    assert text_w("UI_M", rows[0][1]) <= 206 < text_w("UI_M", long)                         # (US-68: no size on the row)
    im = ppm("long", t + 200)                                                                 # 7 pieces, 4 shown: the bar
    bar = [im.getpixel((234, y)) for y in range(28, 28 + 4 * 24 - 2)]                         # (US-68: four rows)
    lit = [near(p, (240, 244, 255)) for p in bar]   # (US-107: C_SUB, brighter)
    assert lit[0] and not lit[-1] and 0.5 < sum(lit) / len(lit) < 0.65, sum(lit) / len(lit)  # the top 4 of 7
    h = head(log, t + 401, t + 1400)
    assert h["title"].endswith("..") and LEFT.fullmatch(h["right"]), h        # (US-109: the seconds left at the right)
    edge = 234 - text_w("UI_S", h["right"]) - 8                               # (ui.c u_head_slim: the room left of the figure)
    f = "UI_S" if text_w("UI_S", h["title"]) <= edge - h["tx"] else "UI_XS" if text_w("UI_XS", h["title"]) <= edge - h["tx"] else "UI_XN"
    title_end = h["tx"] + text_w(f, h["title"])
    assert title_end <= edge, (f, title_end, edge)                           # clear of the figure
    for ms, y, x, c, txt in screen_full(log):
        assert x < 240 and y < 240 and len(txt) <= 47, (y, x, txt)


def test_55_6_the_text_is_anti_aliased_inter_from_the_generator(tmp_path):
    log, shots = tour(tmp_path)
    im = ppm("tour", shots["1-library"])
    levels = {im.getpixel((x, y)) for x in range(18, 170) for y in range(UI.lib(1), UI.lib(1) + 18)}
    greys = {p for p in levels if p[0] == p[1] == p[2] or abs(p[0] - p[2]) < 12}
    assert len(greys) > 6, len(greys)                                                         # more than on / off
    import gen_ui_font
    assert (APP / "firmware/gen/ui_font.h").read_text() == gen_ui_font.render(), "stale: python3 tools/gen_ui_font.py"
    assert "SIL OPEN FONT LICENSE" in (APP / "tools/fonts/OFL.txt").read_text().upper()


def test_55_5_every_status_line_the_firmware_says_fits_whole():
    src = "".join((APP / f"firmware/src/{n}").read_text() for n in ("composer.c", "live.c", "ui.c"))
    said = set(re.findall(r'set_status\("([^"]+)"\)', src)) | set(re.findall(r'u_foot\("([^"]+)"', src))
    said |= set(re.findall(r'\[\d+\] = \{([^}]*)\}', src.split("static void tools_input")[1].split("}", 1)[0] + "}")[0].split('"')[1::2]) - {""}
    assert len(said) > 20, said
    too_long = [s for s in said if text_w("UI_XS", s) > 232]
    assert not too_long, too_long


@pytest.mark.parametrize("name", ["slow evening rain at sea",        # 24 (the most): the line drops to UI_XS
                                  "WWWWWWWWWWWWWWWWWWWWWWWW",        # widest letters: UI_XS and cut with ".."
                                  "ynadrmuwawpmrmavawpnayyo"])       # `LIVE: ` + this is exactly 232 px in UI_S: stays UI_S
def test_55_7_studio_reads_the_new_status_line_off_the_screen_long_names_cut_as_the_fm1_cuts(tmp_path, pw_browser, name):
    """the firmware draws `LIVE: <name>` (host mode, the real live-send path); Studio's model of the line (fm1link.js
    footerPixels, mirrored in Python) is pixel for pixel what the FM-1 drew, and its reader (footerSays) says yes to it,
    no to NEXT: and to another name"""
    from test_emu import rgb565
    from test_live_send import FOOT_ROWS, beta, footer_px, lcd16, session
    (log, _), t = session(tmp_path, "look7", [(600, beta(name)), (2500, "shot")], 2600)
    px = lcd16(rgb565(APP / f"build/host/look7-{t + 2500}.ppm"))
    web = APP / "studio" / "web"
    page = pw_browser.new_page()

    def serve(route):
        f = route.request.url.split("/", 3)[3].split("?")[0]
        if f.endswith(".js") and (web / f).is_file():
            route.fulfill(path=str(web / f), content_type="text/javascript")
        else:
            route.fulfill(body="<!doctype html><title>t</title>", content_type="text/html")
    page.route("http://studio.test/**", serve)
    page.goto("http://studio.test/blank")
    got = page.evaluate("""async ([px, piece]) => { const m = await import('./fm1link.js'), lcd = Uint16Array.from(px);
        const n = m.screenName(Uint8Array.from(piece));
        return [n, m.footerSays(lcd, `LIVE: ${n}`), m.footerSays(lcd, `NEXT: ${n}`), m.footerSays(lcd, 'LIVE: other'),
                Array.from(m.footerPixels(`LIVE: ${n}`))]; }""", [px, list(beta(name))])
    page.close()
    shown = got[0]
    assert px[FOOT_ROWS] == footer_px(f"LIVE: {shown}") == got[4], "Studio's line is the FM-1's, pixel for pixel"
    assert got[1:4] == [True, False, False], got[1:4]
    foot = [txt for ms, y, x, c, txt in screen_full(log) if y == UI.FOOT and ms >= t + 600]
    assert any(f.startswith("LIVE: ") for f in foot), foot
    if name.startswith("W"):
        assert any(f.endswith("..") for f in foot if f.startswith("LIVE: ")), "too wide even in UI_XS: cut with .."


def test_55_9_the_start_screen_shows_composers_mark_then_gives_way(tmp_path):
    """boot: the mark (a tile, four bars in LEAD / CHORDS / BASS / DRUMS colours), COMPOSER and what it is; LIBRARY at
    1.2 s by itself, at once on a button, a key, any knob or a piece arriving"""
    from PIL import Image
    def boot(name, lines, end):
        p = tmp_path / f"{name}.txt"
        p.write_text("\n".join(lines + [f"{end} end"]) + "\n")
        log, _ = run_host(p)
        return log
    log = boot("boot", ["600 shot"], 1500)
    first = [(y, txt) for ms, y, x, c, txt in screen_full(log) if ms < 100]
    assert (128 + 2, "COMPOSER") in first and (177, "songs from words, on the FM-1") in first, first
    im = Image.open(APP / "build/host/boot-600.ppm").convert("RGB")
    bars = [im.getpixel((97 + 13 * i + 4, 38 + 50)) for i in range(4)]     # each bar's middle, near its foot
    want = [(255, 138, 61), (123, 211, 137), (108, 140, 255), (255, 93, 115)]
    assert all(max(abs(a - b) for a, b in zip(px, w)) <= 8 for px, w in zip(bars, want)), bars
    lib = [ms for ms, y, x, c, txt in screen_full(log) if txt == "LIBRARY" and x == 13]
    assert lib and 1200 <= lib[0] < 1300, lib                                 # by itself, at 1.2 s
    for name, what in (("bootbtn", [f"300 btn {BTN['SEL']}"]), ("bootenc", [f"300 enc {ENC['SELECT']} 1"]),
                       ("bootkey", ["300 keys 0x1", "320 keys 0x0"]),
                       *((f"bootk{k}", [f"300 enc {ENC[f'KNOB{k}']} 1"]) for k in (1, 2, 3, 4))):
        lib = [ms for ms, y, x, c, txt in screen_full(boot(name, what, 800)) if txt == "LIBRARY" and x == 13]
        assert lib and 300 <= lib[0] < 400, (name, lib)                       # at once
    lines, t = push(300, piece("early", 2, 2, 1200))
    lib = [ms for ms, y, x, c, txt in screen_full(boot("bootpush", lines, t + 300)) if txt == "LIBRARY" and x == 13]
    assert lib and lib[0] < 400, lib                                          # a piece arriving


def test_55_4_the_playing_step_lights_up_even_on_an_empty_row(tmp_path):
    """STEPS while playing: the step under the playhead is C_PLAY blue on a row with no notes"""
    from fm1c.piece import Channel, Note, Piece, encode
    from test_ui import push, script, shot
    p = encode(Piece("ph", 1200, 4 * 384, [Channel("lead", [Note(0, 60, 24, 100)]), Channel("bass")]))
    lines, t = push(100, p)
    lines += [f"{t + 50} btn 12", f"{t + 150} btn 5"] + [f"{t + ms} shot" for ms in (500, 700, 900)]
    run_host(script(tmp_path, "phead", lines, t + 1000))
    lit = 0
    for ms in (500, 700, 900):
        img = shot("phead", t + ms)
        row = [img.getpixel((24 + i * 13 + 6, 28 + 13 + 6)) for i in range(16)]          # channel 2 (empty), 16 steps
        lit += sum(1 for r, g, b in row if abs(r - 90) < 12 and abs(g - 170) < 12 and b > 240)
    assert lit >= 2, lit                                                               # (one step lit in each shot)


def test_55_6_a_name_with_a_tilde_is_asked_about_as_it_is(tmp_path):
    from fm1c.piece import Channel, Note, Piece, encode
    from test_setlist import foot
    from test_ui import push, script
    lines, t = push(100, encode(Piece("lo~w", 1200, 384, [Channel("lead", [Note(0, 60, 24, 100)])])))
    t0 = max(t + 50, 1300)                                                             # (after the start screen)
    log, _ = run_host(script(tmp_path, "tilde", lines + [f"{t0} btn 2"], t0 + 300))
    assert foot(log, t0)[-1] == "DELETE lo~w? FX = YES", foot(log, t0)               # '~' (126) is printable


def test_55_1_every_tour_screen_and_the_readme_picture_are_what_the_firmware_draws(tmp_path):
    """the screen tour regenerated pixel for pixel against the references (tools/tests/look/fm1/) and the README's
    picture (docs/fm1-screens.png): a change to the look shows here first. A deliberate change: rerun
    `python tools/screens.py`, look at the screens, copy them over the references and docs/fm1-screens.png"""
    from PIL import Image, ImageChops
    screens.main(tmp_path)
    ref = APP / "tools/tests/look/fm1"
    names = sorted(p.name for p in ref.glob("*.png"))
    assert names == sorted(p.name for p in tmp_path.glob("[0-9]*.png")), names
    for n in names + ["readme.png"]:
        want = APP / "docs/fm1-screens.png" if n == "readme.png" else ref / n
        d = ImageChops.difference(Image.open(tmp_path / n).convert("RGB"), Image.open(want).convert("RGB")).getbbox()
        assert d is None, f"{n} differs from {want.relative_to(APP)} in {d}"


def test_55_3_the_loop_pill_comes_first_and_the_section_pills_follow_it(tmp_path):
    """SEQ in PLAYER: LOOP is drawn at the strip's left, every section pill to the right of it, none overlapping it"""
    lines, t = push(100, piece("loops", 3, 8, 1200, ("intro", "verse", "hook"), seed=2))
    lines += [f"{t + 300} btn {BTN['PLAY']}", f"{t + 700} btn {BTN['SEQ']}", f"{t + 1000} shot"]
    log = run(tmp_path, "loop55", lines, t + 1500)
    from conftest import screen_full as drawn                                       # (every text drawn, in place)
    strip = [(ms, x, txt) for ms, y, x, c, txt in drawn(log) if y == UI.SECT and ms >= t + 700]
    on = [ms for ms, x, txt in strip if txt == "LOOP"]                                # the strip drawn with LOOP on
    row = [(x, txt) for ms, x, txt in strip if on and ms == on[0]]
    loop = [x for x, txt in row if txt == "LOOP"]
    secs = [x for x, txt in row if re.match(r"^\d ", txt)]
    assert loop and secs, row
    assert min(secs) >= max(loop) + text_w("UI_XN", "LOOP") + 8, row   # (US-109: the pills in UI_XN when tight)
    im, top = ppm("loop55", t + 1000), UI.SECT - 1                                # the pills' top edge (US-109: y 25)
    mid = max(loop) + text_w("UI_XN", "LOOP") // 2
    assert near(im.getpixel((mid, top)), (255, 176, 32)), im.getpixel((mid, top))   # LOOP: dark, ringed in amber


def test_55_6_importing_the_font_generator_writes_nothing():
    import subprocess
    r = subprocess.run([sys.executable, "-c", "import gen_ui_font"], cwd=APP / "tools", capture_output=True, text=True)
    assert r.returncode == 0 and r.stdout == "", (r.stdout, r.stderr)


def test_55_5_a_knob_value_too_long_for_its_cell_is_drawn_smaller_and_stays_in_it(tmp_path):
    """KEYS on, SCALE turned to CHROMATIC: said CHROMA (US-109: whole, never cut), and every lit pixel of it stays
    inside its 60 px cell"""
    from PIL import Image
    lines, t = push(300, piece("k", 2, 2, 1000))
    lines += [f"{t+100} btn {BTN['PLAY']}", f"{t+200} btn {BTN['PLAY']}", f"{t+300} keys 0x0", f"{t+400} btn {BTN['ARP']}"]
    lines += [f"{t+500+k*40} enc {ENC['KNOB3']} 1" for k in range(20)]
    p = tmp_path / "vals.txt"; p.write_text("\n".join(lines + [f"{t+1400} end"]) + "\n")
    log, _ = run_host(p)
    at = [(ms, x) for ms, y, x, c, txt in screen_full(log) if y == UI.KB_VAL and txt == "CHROMA"]
    assert at, sorted({txt for ms, y, x, c, txt in screen_full(log) if y == UI.KB_VAL})
    assert not [t for ms, y, x, c, t in screen_full(log) if y == UI.KB_VAL and t.endswith("..")]
    ms, x = at[0]
    p.write_text("\n".join(lines + [f"{ms+5} shot", f"{ms+30} end"]) + "\n")
    run_host(p)
    im = Image.open(APP / f"build/host/vals-{ms+5}.ppm").convert("RGB")
    cell = (x - 2) // 60 * 60
    bg = im.getpixel((cell + 59, UI.KB_VAL + 13))
    lit = [cx for cx in range(max(0, cell - 6), min(240, cell + 66)) for cy in range(UI.KB_VAL, UI.KB_VAL + 14)
           if max(abs(a - b) for a, b in zip(im.getpixel((cx, cy)), bg)) > 60]
    assert lit and min(lit) >= cell and max(lit) < cell + 60, (cell, lit)       # nothing spills out of its cell
