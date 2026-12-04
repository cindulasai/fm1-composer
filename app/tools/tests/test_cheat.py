"""US-85: the cheat sheet on the Studio page is the FM-1's help tables, current (tools/cheat.py)."""
import sys
from pathlib import Path

APP = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(APP / "tools"))
import cheat  # noqa: E402


def test_92_1_cheat_sheet_is_the_help_tables_and_current():
    src = (APP / "firmware/src/composer.c").read_text()
    want = cheat.page(src)
    assert cheat.OUT.read_text() == want, "run python tools/cheat.py (the help tables changed)"
    for name, title, _ in cheat.SCREENS:
        assert f"<h2>{title}</h2>" in want
        for c, w in cheat.tables(src)[name]:
            assert f"<th>{c}</th>" in want, (name, c)
    assert "Hold HOME".lower() in want.lower() and "<script" not in want, "a plain printable page"


def test_92_2_the_hub_links_the_cheat_sheet_and_shows_evolve():
    import json
    from PIL import Image
    d = json.loads((APP.parent / "fmhub.json").read_text())
    assert d["cheat"] == "https://cindulasai.github.io/fm1-composer/cheat.html" and cheat.OUT.is_file()
    with Image.open(APP.parent / d["image"]) as im:
        assert (im.format, im.size) == ("PNG", (240, 240))
    assert "11000 shot" in (APP / "tests/scripts/hub_card.txt").read_text(), "EVOLVE making a move, 11 s in"
