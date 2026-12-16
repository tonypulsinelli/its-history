"""Builds index.html (the "One played day" web prototype) from template.html
and Data/Gameplay/gameplay.json, so the page always uses the shipped tuning.
IT'S HISTORY - a game by Apoth/TP.

    python3 SourceArt/Gameplay/Prototype/build.py
"""
import json
import pathlib

here = pathlib.Path(__file__).resolve().parent
data = json.loads((here / "../../../Data/Gameplay/gameplay.json").read_text(encoding="utf-8"))
page = (here / "template.html").read_text(encoding="utf-8")
(here / "index.html").write_text(page.replace("__CONFIG__", json.dumps(data, separators=(",", ":"))), encoding="utf-8")
print("wrote", here / "index.html")
