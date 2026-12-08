import re, subprocess
from conftest import APP, run_host, screen, wav_frames


def test_1_1_boot_screen_shows_name_and_how_to_make_a_song():
    log, _ = run_host("boot")
    texts = [t for _, _, t in screen(log)]
    assert "COMPOSER" in texts
    assert {"MAKE A SONG", "Press SAVE to start", "Then PLAY to compose"} <= set(texts)
    assert not any("fm1c" in t for t in texts)


def test_1_2_boot_audio_is_silent_stereo_44k():
    _, wav = run_host("boot")
    s = wav_frames(wav)
    assert len(s) > 0
    assert max(abs(v) for v in s) == 0


def test_1_3_identity_is_our_own():
    src = (APP / "firmware/src/composer.c").read_text()
    assert '#define APP_NAME "COMPOSER"' in src
    build = (APP / "tools/build.py").read_text()
    assert 'IDENTITY_FILE = SRC / "IDENTITY"' in build             # US-62: the identity's one place
    assert re.search(r"^FM-1_\d+$", (APP / "IDENTITY").read_text(), re.M)
    store = (APP / "firmware/src/store.h").read_text()
    m = re.search(r"#define STORE_MAGIC \(?(0x[0-9A-F]+)u", store)   # (2.0.2: "(0x...u ^ DATA_EPOCH)")
    assert m and m.group(1) != "0x59474E44"


def test_1_4_unknown_script_is_refused_cleanly():
    before = sorted(p.name for p in (APP / "build/host").glob("*")) if (APP / "build/host").exists() else []
    r = subprocess.run(["sh", str(APP / "tests/host_e2e.sh"), "no-such-script"], capture_output=True, text=True)
    assert r.returncode == 2
    assert "unknown script" in r.stderr
    assert "Traceback" not in r.stderr
    after = sorted(p.name for p in (APP / "build/host").glob("*")) if (APP / "build/host").exists() else []
    assert after == before
    r = subprocess.run(["sh", str(APP / "tests/host_e2e.sh")], capture_output=True, text=True)
    assert r.returncode == 2 and "unknown script" in r.stderr


def test_1_4_gate_without_python_packages_says_what_to_install(tmp_path):
    fake = tmp_path / "python"
    fake.write_text("#!/bin/sh\nexit 1\n")
    fake.chmod(0o755)
    import os
    r = subprocess.run(["sh", str(APP / "check.sh")], env={**os.environ, "PY": str(fake)}, capture_output=True, text=True)
    assert r.returncode == 2 and "pip install -r tools/requirements.txt" in r.stderr, r.stderr
