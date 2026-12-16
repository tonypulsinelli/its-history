"""Runner entry (Town studio): build one level per district with its blockout (shops, church, Undertow, water tower, Rivoli, mall, Iron Bridge truss).

Thin launcher per Docs/STUDIOS.md: it only runs SourceArt/Town/Editor/ith_town_districts.py.
A game by Apoth/TP.
"""
import os
import runpy

HERE = os.path.dirname(os.path.abspath(__file__))
runpy.run_path(os.path.join(HERE, "..", "..", "SourceArt", "Town", "Editor", "ith_town_districts.py"), run_name="__main__")
