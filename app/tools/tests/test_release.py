"""US-61: ready for a first install on a real FM-1. 61.2: the USB rescue (OCT- held at power-on, recovery.c) in
fm1-emu on the CI-built package: the updater's identity query is answered as FM-1_000 (so a firmware can be put back
on), and COMPOSER itself never starts: no reply to a piece pushed over USB, silence after PLAY, its own screen.
A control run without OCT- shows the same steps reach the app. Run by tests/emu_e2e.sh (imported in test_emu.py).
US-62: the identity from one place (app/IDENTITY, tools/build.py identity()) and the tag-triggered GitHub release."""
import os, re, subprocess, sys
import pytest
from conftest import APP

sys.path.insert(0, str(APP / "tools"))
from fm1_install import HS_QUERY, parse_identity  # noqa: E402
import build  # noqa: E402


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
    base = build.identity_base()                # app/IDENTITY's: + 00 (dev) or + XY (a release, e.g. FM-1_9266710)
    assert len(ids) == 2 and ids[0] == ids[1] and re.fullmatch(re.escape(base) + r"\d\d", ids[0]), ids
    assert replies(report)[-1] == 0x45, "the app took the piece"
    assert rms(s, len(s) // 2 - 44100) > 300, "and played it"

    report, lcd, s = emu(tmp_path / "rescue", t + 2500, usb=usb, keys="0:OCTDN," + play, wav=True)   # held, never let go
    assert identities(report) == ["FM-1_000", "FM-1_000"], "the rescue: the updater sees FM-1_000"
    assert [r for r in replies(report) if r in (0x43, 0x44, 0x45)] == [], "COMPOSER's USB link never started"
    assert s and max(abs(v) for v in s) == 0, "audio off: silence, PLAY too"
    assert lcd != normal_lcd and len(set(lcd)) > 1, "its own screen (USB RESCUE), not the app's"


# ------------------------------------------------------------------ US-62 ---

def build_py(*args):
    return subprocess.run([sys.executable, str(APP / "tools/build.py"), *args], capture_output=True, text=True)


def test_62_1_identity_comes_from_app_identity_alone():
    base = build.identity_base()
    assert re.fullmatch(r"FM-1_\d+", base) and base == (APP / "IDENTITY").read_text().split("\n# ")[-1].split()[-1]
    src = (APP / "tools/build.py").read_text()
    assert not re.search(r'"FM-1_9\d', src), "no identity literal left in build.py: app/IDENTITY is the one place"
    assert re.search(r"^PRODUCT = None", src, re.M) and 'IDENTITY_FILE = SRC / "IDENTITY"' in src
    r = build_py("--print-identity")
    assert r.returncode == 0 and r.stdout.strip() == base + "00", r.stderr


def test_62_1_release_and_dev_derivation():
    i = build.identity
    assert i("FM-1_90100") == "FM-1_9010000"                    # dev: base + 00
    assert i("FM-1_90100", "0.3") == "FM-1_9010003"              # release X.Y: base + X + Y
    assert i("FM-1_90100", "1.2.5") == i("FM-1_90100", "1.2-beta") == "FM-1_9010012"   # .Z / suffix: text only
    assert i("FM-1_90100", "1.2", "smk37", "elite") == "SMK-37 Elite_9010012"           # 20 characters, the limit
    assert i("FM-1_90100", None, "smk37") == "SMK-37 Pro_9010000"
    rels = {i("FM-1_95", f"{x}.{y}") for x in range(10) for y in range(10) if (x, y) != (0, 0)}
    assert len(rels) == 99 and i("FM-1_95") not in rels, "every release unique, none the dev build's"
    assert build.parse_release("0.3") == ("03", "0.3") and build.parse_release("1.2.5-rc1")[1] == "1.2.5"


def test_62_1_identity_override_and_board(tmp_path):
    r = build_py("--identity", "FM-1_90100", "--release", "0.3", "--print-identity")
    assert r.returncode == 0 and r.stdout.strip() == "FM-1_9010003", r.stderr
    r = build_py("--identity", "FM-1_90100", "--board", "smk37", "--model", "mke", "--print-identity")
    assert r.returncode == 0 and r.stdout.strip() == "MKE-P37_9010000", r.stderr
    f = tmp_path / "IDENTITY"
    f.write_text("# a comment\n\n  FM-1_777  \n")
    assert build.identity_base(f) == "FM-1_777"


@pytest.mark.parametrize("base, release, board, model, why", [
    ("FM-1_", None, "fm1", "pro", "FM-1_ then digits only"),
    ("FM-1_95a", None, "fm1", "pro", "FM-1_ then digits only"),
    ("fm-1_95", None, "fm1", "pro", "FM-1_ then digits only"),
    ("SMK-37 Pro_95", None, "fm1", "pro", "FM-1_ then digits only"),
    ("FM-1_95 ", None, "fm1", "pro", "FM-1_ then digits only"),
    ("", None, "fm1", "pro", "FM-1_ then digits only"),
    ("FM-1_0", None, "fm1", "pro", "FM-1_000"),                  # the rescue's own identity
    ("FM-1_00", None, "fm1", "pro", "all zeros"),
    ("FM-1_9" + "0" * 13, None, "fm1", "pro", "at most 20"),     # 21 characters
    ("FM-1_901000", None, "smk37", "elite", "at most 20"),       # fits the FM-1 (13), not the Elite (21)
    ("FM-1_95", "0.0", "fm1", "pro", "dev build"),
    ("FM-1_95", "10.1", "fm1", "pro", "one digit each"),
])
def test_62_1_identity_refused_with_a_clear_message(base, release, board, model, why):
    with pytest.raises(SystemExit) as e:
        build.identity(base, release, board, model)
    assert why in str(e.value), e.value
    assert build.identity("FM-1_9" + "0" * 12) == "FM-1_9" + "0" * 14 and len("FM-1_9" + "0" * 14) == 20


def test_62_1_bad_identity_file_and_cli_refusals(tmp_path):
    f = tmp_path / "IDENTITY"
    f.write_text("FM-1_95\nFM-1_96\n")
    with pytest.raises(SystemExit, match="exactly one line"):
        build.identity_base(f)
    with pytest.raises(SystemExit, match="identity.s base"):
        build.identity_base(tmp_path / "missing")
    for args, why in ((["--identity", "FM-1_000"], "USB rescue"), (["--identity", "FM-1_1234567890123456"], "at most 20"),
                      (["--identity", "FM1_95"], "digits only"), (["--release", "0.0"], "dev build")):
        r = build_py(*args, "--print-identity")
        assert r.returncode != 0 and why in r.stderr and "Traceback" not in r.stderr, (args, r.stderr)


def test_62_1_package_and_ota_reply_hold_the_limit():
    import fm1pkg_make
    assert fm1pkg_make.PRODUCT_MAX == 20
    fm1pkg_make.check_product("SMK-37 Elite_9010012")
    with pytest.raises(SystemExit):
        fm1pkg_make.check_product("FM-1_" + "9" * 16)
    ota = (APP / "firmware/src/ota.c").read_text()
    assert "uint8_t id[27];" in ota, "the identity reply has room for 27 characters, more than the package's 20"


def workflow():
    import yaml
    return yaml.safe_load((APP.parent / ".github/workflows/firmware.yml").read_text())


def test_62_2_release_job_only_on_a_v_tag_after_the_gate():
    wf = workflow()
    on = wf[True]                                                # (YAML 1.1 reads the key `on` as True)
    assert on["push"] == {"branches": ["main"], "tags": ["v*"]}
    rel = wf["jobs"]["release"]
    assert rel["needs"] == "build", "after the build job, whose last check is the gate"
    assert rel["if"] == "github.event_name == 'push' && startsWith(github.ref, 'refs/tags/v')"
    assert "Gate" in [s.get("name") for s in wf["jobs"]["build"]["steps"]]
    assert rel["permissions"] == {"contents": "write"}
    assert "permissions" not in wf and all("permissions" not in j or n in ("release", "pages") for n, j in
                                           wf["jobs"].items()), "contents: write on the release job only"
    assert "contents" not in wf["jobs"]["pages"]["permissions"]
    assert all(j.get("if", "").find("refs/tags") < 0 for n, j in wf["jobs"].items() if n != "release")
    run = "\n".join(s.get("run", "") for s in rel["steps"])
    assert 'build.sh --release "${{ steps.tag.outputs.version }}"' in run
    assert "gh release create" in run and "dist/composer.fwsc dist/composer.fwsc.sha256" in run
    assert "sha256sum composer.fwsc" in run and "SHA-256 of composer.fwsc" in run
    assert "/blob/$TAG/LICENSING.md" in run and "/tree/$TAG" in run
    for job in wf["jobs"].values():                              # only actions already used; no third-party release action
        for s in job["steps"]:
            assert s.get("uses", "actions/").startswith("actions/"), s


def test_62_2_ordinary_pushes_never_reach_the_release_job():
    cond = workflow()["jobs"]["release"]["if"]

    def runs(event, ref):                                        # the condition, evaluated as GitHub does for these
        return event == "push" and ref.startswith("refs/tags/v")
    assert cond.count("&&") == 1 and "startsWith(github.ref, 'refs/tags/v')" in cond and "event_name == 'push'" in cond
    assert not runs("push", "refs/heads/main") and not runs("workflow_dispatch", "refs/tags/v0.1")
    assert not runs("push", "refs/tags/x0.1") and runs("push", "refs/tags/v0.1")


@pytest.mark.parametrize("tag", ["v1", "vfoo", "v1.2.3.4", "1.2", "v1.2.", "v10.1", "v0.0", "v1.2-", "v1.2-a b", ""])
def test_62_3_a_bad_tag_fails_clearly(tag):
    r = build_py("--tag-version", tag)
    assert r.returncode != 0 and r.stdout == "" and "Traceback" not in r.stderr, r.stderr
    assert "vX.Y" in r.stderr or "dev build" in r.stderr, r.stderr


@pytest.mark.parametrize("tag, version", [("v0.1", "0.1"), ("v1.2.3", "1.2.3"), ("v0.2-beta", "0.2-beta")])
def test_62_3_good_tags_give_the_release_version(tag, version):
    r = build_py("--tag-version", tag)
    assert r.returncode == 0 and r.stdout.strip() == version, r.stderr


def test_62_3_the_tag_is_checked_before_anything_is_built():
    steps = workflow()["jobs"]["release"]["steps"]
    assert steps[0]["uses"].startswith("actions/checkout@")
    check = steps[1]
    assert check["id"] == "tag" and 'build.py --tag-version "$TAG"' in check["run"]
    assert check["env"]["TAG"] == "${{ github.ref_name }}", "the tag via env, never pasted into the script"
    assert "set +e" not in check["run"] and "||" not in check["run"], "a refused tag fails the step"
    later = "\n".join(s.get("run", "") + s.get("uses", "") for s in steps[2:])
    assert "build.sh" in later and "get_toolchain" in later and "build.sh" not in check["run"]
