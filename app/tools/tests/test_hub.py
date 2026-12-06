"""US-86 (SPEC decision 111): ready for The Firmware Hub. 86.1 COMPOSER's identity (app/IDENTITY + the version digits) is
no other firmware's in the Hub's catalogue (a snapshot: fixtures/hub_ids.json, CC-BY-4.0, "Firmware list: The Firmware
Hub - https://thefirmwarehub.com"), its update loader is one the Hub resumes; 86.2 fmhub.json follows the Hub's rules
(https://thefirmwarehub.com/fmhub.md, read 2026-12-02); 86.6 the release workflow is the Hub's signed one."""
import json, re, sys
import pytest
from conftest import APP

sys.path.insert(0, str(APP / "tools"))
import build  # noqa: E402

ROOT = APP.parent
HUB = json.loads((APP / "tools/tests/fixtures/hub_ids.json").read_text())
FIELDS = {"what", "author", "kinds", "devices", "play", "editor", "video", "cheat", "image", "sounds", "color", "verify",
          "smk37"}
KINDS = ("synth", "groove", "drums", "chords", "tracker", "other")


def wildcard(pat):
    """a catalogue pattern that takes any FM-1_ number (a firmware that keeps whatever it is given): no number avoids it"""
    return all(re.fullmatch(pat, x) for x in ("FM-1_123", "FM-1_98765432", "FM-1_4040404"))


def taken_by(ident):
    """who in the snapshot already answers as ident: [names]"""
    who = [f["name"] for f in HUB["firmwares"] if f["product"] == ident]
    who += [f["name"] for f in HUB["firmwares"] if f["ident"] and not wildcard(f["ident"]) and re.fullmatch(f["ident"], ident)]
    who += [r["name"] for r in HUB["reserved"] if re.fullmatch(r["ident"], ident)]
    return who + (["M-VAVE V15"] if ident == HUB["stock"]["product"] else [])


def test_86_1_identity_no_other_firmwares_in_the_hub_snapshot_loader_resumable():
    base = build.identity_base()
    digits = base.split("_", 1)[1]
    ids = [build.identity(base)] + [build.identity(base, f"{x}.{y}") for x in range(10) for y in range(10) if (x, y) != (0, 0)]
    assert build.identity(base, "1.0.0-rc1") == "FM-1_9266710" and ids[0] == "FM-1_9266700", "the snapshot was checked for these"
    for ident in ids:
        assert not taken_by(ident), (ident, taken_by(ident))
        assert len(ident) <= 20 and ident != "FM-1_000"
    assert not [f["name"] for f in HUB["firmwares"] if (f["product"] or "").startswith(base)], "the base is COMPOSER's alone"
    assert not [f["name"] for f in HUB["firmwares"] if "cindulasai/fm1-composer" == f["repo"]], "(not listed yet)"
    assert len(HUB["firmwares"]) > 300 and digits.startswith("9")
    plat = (APP / "firmware/src/platform.c").read_text()
    assert '"FM-1_9266700"' in plat and '"FM-1_990"' not in plat, "the fallback identity is COMPOSER's dev one, not Dinghy's"
    assert '(recovery_active ? "FM-1_000" : FELUCCA_ID)' in plat, "the USB rescue answers FM-1_000 (no firmware's own)"
    assert not taken_by("FM-1_000")
    ldr = (APP / "firmware/loader/loader.c").read_text()
    m = re.search(r'#else\n#define FELUCCA_ID "(ota-FM-1_\d+)"', ldr)
    assert m and re.fullmatch(HUB["loader_resume"], m[1]), "Felucca's loader, as the Hub resumes it (ota-FM-1_9NN)"
    assert "Felucca update loader" in ldr and "Hügelton Instruments" in ldr


def test_86_1_hostile_a_taken_identity_is_found():
    assert taken_by("FM-1_015") and taken_by("FM-1_950") and taken_by("FM-1_9535"), "V15, CS-1, OberVave's FM-1_95[3-9]N"
    assert taken_by("FM-1_92200203") and taken_by("FM-1_900"), "a reserved pattern (Compás), MYCELIUM's reserved FM-1_900"
    assert not taken_by("FM-1_9266799") and wildcard(r"FM-1_\d{3,8}") and not wildcard("FM-1_95[0-3]")


def luminance(hexrgb):
    r, g, b = (int(hexrgb[i:i + 2], 16) / 255 for i in (1, 3, 5))
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def problems(d, root=ROOT):
    """what the Hub would refuse in an fmhub.json (its rules, fmhub.md section 2 and 3), as a list of reasons"""
    from PIL import Image
    out = []
    link = re.compile(r"https?:|www\.|\b[\w-]+\.(com|org|net|io|dev|app|de)\b", re.I)
    if not isinstance(d, dict):
        return ["not an object"]
    out += [f"field {k} not allowed" for k in d if k not in FIELDS]
    what = d.get("what")
    if not isinstance(what, str) or not 20 <= len(what) <= 300:
        out.append("what: 20..300 characters")
    elif link.search(what) or re.search(r"[<>{}`]", what):
        out.append("what: plain words, no links or code")
    a = d.get("author")
    if not isinstance(a, str) or not 2 <= len(a) <= 60 or link.search(a):
        out.append("author: 2..60 characters, no links")
    k = d.get("kinds")
    if not isinstance(k, list) or not k or k[0] not in KINDS:
        out.append("kinds: a list, first one of " + "/".join(KINDS))
    for f in ("play", "editor", "cheat", "video"):
        if f in d and not (isinstance(d[f], str) and re.fullmatch(r"https://[^\s<>\"]+", d[f])):
            out.append(f"{f}: an https:// address")
    if "color" in d and not (isinstance(d["color"], str) and re.fullmatch(r"#[0-9A-Fa-f]{6}", d["color"])
                             and luminance(d["color"]) >= 0.35):
        out.append("color: #RRGGBB, bright on the dark page")
    if "verify" in d and not (isinstance(d["verify"], str) and re.fullmatch(r"hub-[0-9a-z]{4,}", d["verify"])):
        out.append("verify: the code from the Hub's mail")
    img = d.get("image")
    if not isinstance(img, str) or "://" in img or ".." in img or not (root / img).is_file():
        out.append("image: a file in the repository")
    else:
        p = root / img
        try:
            with Image.open(p) as im:
                fmt, (w, h) = im.format, im.size
        except Exception:
            fmt, w, h = None, 0, 0
        if fmt not in ("PNG", "WEBP", "JPEG") or w != h or not 240 <= w <= 1024 or p.stat().st_size > 300 * 1024:
            out.append("image: square PNG / WebP / JPEG, 240..1024 px, 300 KB at most")
    samples = sorted(x.name for x in (root / "app/assets/samples-cc0").glob("*") if x.is_dir() and any(x.glob("*.wav")))
    s = d.get("sounds", "")
    if not isinstance(s, str) or len(s) > 300 or link.search(s.replace("ATTRIBUTION.txt", "")):
        out.append("sounds: plain text, 300 characters at most, no links")
    elif samples and (s.strip().lower() in ("", "none") or s.lower().startswith("none")):
        out.append("sounds: the package carries samples " + ", ".join(samples))
    elif samples and not re.match(r"(own|CC0|public domain|licensed): ", s):
        out.append("sounds: own / CC0: / public domain: / licensed: <source>")
    elif samples and not all(n in s for n in samples):
        out.append("sounds: names every set carried (" + ", ".join(n for n in samples if n not in s) + " missing)")
    return out


def card():
    if not (ROOT / "fmhub.json").exists():                  # (prove's mutation copy holds app/ and PROVE_COPY only)
        pytest.skip("no fmhub.json beside app/: a copy of app/ alone, not the repository")
    return json.loads((ROOT / "fmhub.json").read_text())


def test_86_2_fmhub_json_follows_the_hubs_rules_composer_first():
    d = card()
    assert problems(d) == []
    assert set(d) == {"what", "author", "kinds", "play", "cheat", "image", "color", "sounds", "verify"}, sorted(d)
    assert re.fullmatch(r"hub-[0-9a-f]{8}", d["verify"]), "the code from the Hub's e-mail (the owner's, 2026-12-06)"
    assert d["cheat"] == "https://cindulasai.github.io/fm1-composer/cheat.html" and (APP / "studio/web/cheat.html").is_file(), "(US-85) the help tables as a page"
    assert d["what"].startswith("Compose whole songs on the FM-1") and "Studio" in d["what"].split("204 sounds")[1]
    for word in ("18 styles", "full song", "Morph", "new take", "sing", "204 sounds"):
        assert word in d["what"], word
    assert d["kinds"] == ["groove"] and d["play"] == "https://cindulasai.github.io/fm1-composer/"
    assert d["sounds"].startswith("CC0: ") and "VCSL" in d["sounds"] and "VSCO-2" in d["sounds"]
    from PIL import Image
    with Image.open(ROOT / d["image"]) as im:
        assert (im.format, im.size) == ("PNG", (240, 240)), "a 1x capture of the FM-1's screen (tests/scripts/hub_card.txt)"
    att = (APP / "assets/samples-cc0/ATTRIBUTION.txt").read_text()
    assert "CC0" in att and all(f"{n}/" in att for n in ("PIANO", "STRGS", "HORNS", "VIBES", "FLUTE"))


@pytest.mark.parametrize("change, why", [
    ({"what": "x" * 301}, "what"), ({"what": "Plays songs, see https://example.com for more"}, "what"),
    ({"what": "short"}, "what"), ({"what": "A synth with <b>bold</b> words in its card text"}, "what"),
    ({"kinds": "groove"}, "kinds"), ({"kinds": ["sampler"]}, "kinds"), ({"kinds": []}, "kinds"),
    ({"play": "http://cindulasai.github.io/fm1-composer/"}, "play"), ({"cheat": "docs/cheat.pdf"}, "cheat"),
    ({"color": "#101010"}, "color"), ({"color": "orange"}, "color"), ({"image": "https://x.io/card.png"}, "image"),
    ({"image": "docs/studio.png"}, "image"), ({"image": "../../etc/passwd"}, "image"), ({"sounds": "none"}, "sounds"),
    ({"sounds": ""}, "sounds"), ({"sounds": "CC0: VCSL piano"}, "sounds"), ({"sounds": "from the internet"}, "sounds"),
    ({"author": "x"}, "author"), ({"verify": "my code"}, "verify"), ({"tags": ["fm"]}, "tags"), ({"author": None}, "author"),
])
def test_86_2_hostile_the_checker_refuses_what_the_hub_refuses(change, why):
    d = {**card(), **change}
    p = problems(d)
    assert p and any(why in x for x in p), (change, p)


def test_86_6_release_workflow_is_the_hubs_signed_build_and_ours_is_kept():
    import yaml
    rel = yaml.safe_load((ROOT / ".github/workflows/release.yml").read_text())
    assert rel[True] == {"push": {"tags": ["v*"]}}                    # (YAML 1.1 reads the key `on` as True)
    job = rel["jobs"]["build"]
    assert list(rel["jobs"]) == ["build"] and job["uses"] == "zvenson/fm1-build/.github/workflows/build.yml@v1"
    assert job["permissions"] == {"contents": "write", "id-token": "write", "attestations": "write"}
    assert set(job["with"]) == {"build", "packages", "test"} and job["with"]["packages"] == "dist/composer.fwsc"
    b = job["with"]["build"]
    assert 'build.py --tag-version "$GITHUB_REF_NAME"' in b and 'sh app/build.sh --release "$V"' in b
    assert 'cp "app/build/composer-$V.fwsc" dist/composer.fwsc' in b, "build.py's release name (composer-X.Y.fwsc)"
    assert "--print-identity" in job["with"]["test"] and "product_of" in job["with"]["test"]
    fw = yaml.safe_load((ROOT / ".github/workflows/firmware.yml").read_text())
    run = "\n".join(s.get("run", "") for s in fw["jobs"]["release"]["steps"])
    assert 'gh release download "$TAG"' in run and 'gh release edit "$TAG"' in run and "gh release create" in run
    edit = run.split("gh release download", 1)[1].split("else", 1)[0]
    assert "upload" not in edit and "--clobber" not in edit, "the signed composer.fwsc is never replaced"
    src = (APP / "tools/build.py").read_text()
    assert 'name = f"composer-{a.release}{suffix}.fwsc"' in src


SING_FIRST, GRAIN_FIRST = 187, 177                            # (US-80 the singers 187..191; US-75 GRAIN 177..186)


@pytest.mark.skipif(__import__("os").environ.get("FM1_EMU_RUN") != "1", reason="run by tests/emu_e2e.sh (test_emu.py)")
@pytest.mark.parametrize("what, ids", [("singing", [SING_FIRST + c % 5 for c in range(8)]),
                                       ("grain", [GRAIN_FIRST + c for c in range(8)])])
def test_86_7_strict_timing_densest_piece_all_singing_or_all_grain(tmp_path, what, ids):
    """CPU at the chip's own pace (fm1-emu FM1_STRICT, its model of the 100 MHz part): the densest piece, 16 voices, every
    channel on a singer (eng_sing.c) or on a GRAIN pad (eng_grain.c): no USB audio half empty, none late, heard"""
    from test_emu import dense, strict_densest              # (here: test_emu imports this file)
    d = dense(ids)
    assert len(d) > 30000
    empty, under, level = strict_densest(tmp_path, d)
    assert (empty, under) == ("0", "0"), (what, empty, under)
    assert level > 100, (what, level)
