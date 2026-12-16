"""Runner entry (Town studio): build the Marrow Falls Landscape into L_Town_Terrain.

Thin launcher per Docs/STUDIOS.md: it only runs SourceArt/Town/Editor/ith_town_terrain.py.
A game by Apoth/TP.
"""
import os
import runpy

HERE = os.path.dirname(os.path.abspath(__file__))
runpy.run_path(os.path.join(HERE, "..", "..", "SourceArt", "Town", "Editor", "ith_town_terrain.py"), run_name="__main__")
