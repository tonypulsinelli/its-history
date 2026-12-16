"""Builds dist/index.html (the VFX web preview) from template.html,
Data/VFX/vfx.json and Data/World/art_tokens.json, so the page always shows the shipped tuning.
Everything is inlined: no network fetches, fonts or images.
IT'S HISTORY - a game by Apoth/TP.

    python3 -B SourceArt/VFX/Preview/build.py
"""
import json
import pathlib

here = pathlib.Path(__file__).resolve().parent
root = here / "../../.."
vfx = json.loads((root / "Data/VFX/vfx.json").read_text(encoding="utf-8"))
tokens = json.loads((root / "Data/World/art_tokens.json").read_text(encoding="utf-8"))


def inline(obj):
    # Safe inside <script>: no "</" can close the tag early.
    return json.dumps(obj, separators=(",", ":")).replace("</", "<\\/")


page = (here / "template.html").read_text(encoding="utf-8")
page = page.replace("__VFX__", inline(vfx)).replace("__TOKENS__", inline(tokens))
out = here / "dist" / "index.html"
out.parent.mkdir(exist_ok=True)
out.write_text(page, encoding="utf-8")
print("wrote", out)
