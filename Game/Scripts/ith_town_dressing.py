"""Runner entry (Town studio): dress the town beyond Wren Street (yards, woods and fields; street furniture is placed at runtime by World and Slice).

Thin launcher per Docs/STUDIOS.md: it only runs SourceArt/Town/Editor/ith_town_dressing.py.
A game by Apoth/TP.
"""
import os
import runpy

HERE = os.path.dirname(os.path.abspath(__file__))
runpy.run_path(os.path.join(HERE, "..", "..", "SourceArt", "Town", "Editor", "ith_town_dressing.py"), run_name="__main__")
