"""Runner entry (Town studio): build one level per district: World-kit shops, garages, sheds, hedges and St. Agnes (TWN-17), plus the blockout of the Undertow, water tower, Rivoli, mall and Iron Bridge truss.

Thin launcher per Docs/STUDIOS.md: it only runs SourceArt/Town/Editor/ith_town_districts.py.
A game by Apoth/TP.
"""
import os
import runpy

HERE = os.path.dirname(os.path.abspath(__file__))
runpy.run_path(os.path.join(HERE, "..", "..", "SourceArt", "Town", "Editor", "ith_town_districts.py"), run_name="__main__")
