"""Builds index.html (the "One played day" web prototype) from template.html
Data/Gameplay/gameplay.json and Data/Narrative/beats.json, so the page always uses the shipped tuning.
IT'S HISTORY - a game by Apoth/TP.

    python3 SourceArt/Gameplay/Prototype/build.py
"""
import json
import pathlib

here = pathlib.Path(__file__).resolve().parent
data = json.loads((here / "../../../Data/Gameplay/gameplay.json").read_text(encoding="utf-8"))
beats_path = here / "../../../Data/Narrative/beats.json"  # Narrative's beat cards, when in the tree
beats = json.loads(beats_path.read_text(encoding="utf-8")) if beats_path.exists() else None
page = (here / "template.html").read_text(encoding="utf-8")
page = page.replace("__CONFIG__", json.dumps(data, separators=(",", ":")))
page = page.replace("__BEATS__", json.dumps(beats, separators=(",", ":")))
(here / "index.html").write_text(page, encoding="utf-8")
print("wrote", here / "index.html")
