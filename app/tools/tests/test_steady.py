"""US-57: timing-sensitive tests made deterministic (B9, no flaky paths). Tests wait for a condition (Playwright
wait_for_function, the emulator's own clock, the page's own measurement), never for a fixed delay that a busy computer
can outrun; the flows that flaked under load run again here, several times in one process."""
import ast
from pathlib import Path

from test_studio import studio, studio_url  # noqa: F401  (fixtures)
from test_studio_look import browser  # noqa: F401
import test_live_send
import test_studio_muse

HERE = Path(__file__).resolve().parent
# the files US-57 made deterministic (and this one)
STEADY = ["test_studio_muse.py", "test_live_send.py", "test_studio_emu.py", "test_export.py", "test_studio_t2m.py",
          "test_studio_timeline.py", "test_steady.py"]


# ---- 57.1: the flows that flaked under load, again and again ----
def test_57_1_the_suggestion_and_live_send_flows_pass_again_and_again(studio):
    for i in range(3):                                                         # (kept under a minute)
        test_studio_muse.test_51_2_typing_completes_the_word_then_adds_what_is_missing(studio)   # ghost ≤ 300 ms, in-page
        test_studio_muse.test_51_5_no_ghost_mid_text_tab_moves_on_without_one_and_esc_hides_it(studio)
        if i < 2:
            test_live_send.test_34_9_studio_resending_the_live_name_waits_for_the_new_switch(studio)


def test_57_1_the_muse_never_corrects_a_word_it_wrote_itself(studio):
    """the flake 5 runs under load found: the page's random salt sometimes made "a clarinet melody" (just added by Tab)
    "clarinet melodica" (a typo fix); no word of the muse's own phrases is taken for a typo, real typos still are"""
    page, _, _ = studio(key="")
    f = test_studio_muse.box(page)
    fixed = f.evaluate("""() => { const W = window.studioMuse.words, M = window.studioMuse, out = [];
        const tok = (t) => t.split(/[^\\p{L}\\p{N}#.\\-']+/u).map((w) => w.replace(/^[-.']+|[-.']+$/g, '').toLowerCase()).filter(Boolean);
        W.STYLES.forEach((s) => [...s.inst, ...s.tex, ...s.nouns].forEach((t) => tok(t).forEach((w) => { const m = M.matchWord(w); if (m && m.fix) out.push(w + ' -> ' + m.word); })));
        return out; }""")
    assert fixed == [], fixed[:20]
    assert f.evaluate("w => window.studioMuse.matchWord(w)", "melody") is None
    assert f.evaluate("w => window.studioMuse.matchWord(w)", "jzaz") == {"word": "jazz", "fix": True}


# ---- 57.2: no fixed delay used as synchronization ----
def fixed_waits(src):
    """(line, call) for each time.sleep( / wait_for_timeout( not inside a loop that re-checks (a poll with a deadline),
    and each wait given a deadline under a second (a tight deadline is a fixed delay in disguise)"""
    tree, out = ast.parse(src), []

    def walk(node, looped):
        for child in ast.iter_child_nodes(node):
            if isinstance(child, ast.Call) and isinstance(child.func, ast.Attribute):
                name = child.func.attr
                if name in ("sleep", "wait_for_timeout") and not looped:
                    out.append((child.lineno, name))
                for kw in child.keywords:
                    if kw.arg == "timeout" and isinstance(kw.value, ast.Constant) and isinstance(kw.value.value, (int, float)) \
                            and name.startswith("wait") and kw.value.value < 1000:
                        out.append((child.lineno, f"{name}(timeout={kw.value.value})"))
            walk(child, looped or isinstance(child, (ast.While, ast.For)))
    walk(tree, False)
    return out


def test_57_2_no_fixed_delay_synchronizes_the_steady_tests():
    bad = {name: fixed_waits((HERE / name).read_text()) for name in STEADY}
    assert all(not v for v in bad.values()), bad
    # hostile: the check catches what US-57 removed, and lets a poll with a deadline through
    assert fixed_waits("page.keyboard.type('x')\npage.wait_for_timeout(100)\nassert ghost(f) == ''\n") == [(2, "wait_for_timeout")]
    assert fixed_waits("page.keyboard.down(' '); time.sleep(0.25); page.keyboard.up(' ')\n") == [(1, "sleep")]
    assert fixed_waits("__import__('time').sleep(3)\n") == [(1, "sleep")]
    assert fixed_waits("f.wait_for_function('() => ok()', timeout=300)\n") == [(1, "wait_for_function(timeout=300)")]
    assert fixed_waits("while time.time() < end:\n    if done():\n        break\n    time.sleep(0.1)\n") == []


def test_57_1_three_ideas_whatever_the_pages_salt():
    """51.3's three idea buttons come for every salt, not most: duplicates among the drawn ideas are drawn again"""
    import shutil, subprocess
    node = shutil.which("node")
    assert node, "node (it builds text2midi's window) is needed"
    muse = (Path(__file__).resolve().parents[2] / "studio/t2m-ui/studio/muse.js").as_uri()
    js = ("const m = await import(process.argv[1]); let bad = [];"
          "for (const t of ['rainy night', 'lofi', 'sad jazz with a clarinet', 'x']) for (let i = 0; i < 2000; i++) {"
          "  const s = m.complete(t, `s${i}|0`); if (s.alts.length !== 3 || new Set([s.add, ...s.alts]).size !== 4) bad.push([t, i, s]); }"
          "console.log(JSON.stringify(bad.slice(0, 3)), bad.length);")
    out = subprocess.run([node, "--input-type=module", "-e", js, muse], capture_output=True, text=True, timeout=120)
    assert out.returncode == 0, out.stderr[-800:]
    assert out.stdout.strip().endswith(" 0"), out.stdout[-800:]
