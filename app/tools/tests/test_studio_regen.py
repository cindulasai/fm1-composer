"""US-44: regenerate a bar range of one part (studio/src/regen.rs through text2midi's session API; Rust tests in
regen_tests.rs, run here so the gate runs them)."""
import os, subprocess
from conftest import APP

REGEN_TESTS = ("test_44_1_inside_from_the_take_outside_as_before_others_untouched_undo_exact",
               "test_44_3_refusals_leave_the_piece_untouched", "test_44_3_the_same_range_twice_and_an_empty_take_and_a_project_file")


def test_44_1_regen_splices_the_take_into_the_bars_and_undoes_exactly():
    env = {**os.environ, "PATH": f"{os.path.expanduser('~/.cargo/bin')}:{os.environ['PATH']}"}
    r = subprocess.run(["cargo", "test", "--release", "-p", "studio", "--manifest-path", str(APP / "studio" / "engine" / "Cargo.toml"),
                        "--lib", "regen::tests", "--", "--test-threads=3"], capture_output=True, text=True, env=env, timeout=900)
    out = r.stdout + r.stderr
    assert r.returncode == 0, out[-3000:]
    for name in REGEN_TESTS:
        assert f"regen::tests::{name} ... ok" in out, name
