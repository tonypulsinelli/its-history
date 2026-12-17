"""Runner entry (Town studio): the river and Falls water material, driven by Lighting's water model (MPC_ITH_Water).

Thin launcher per Docs/STUDIOS.md: it only runs SourceArt/Town/Editor/ith_town_water.py.
A game by Apoth/TP.
"""
import os
import runpy

HERE = os.path.dirname(os.path.abspath(__file__))
runpy.run_path(os.path.join(HERE, "..", "..", "SourceArt", "Town", "Editor", "ith_town_water.py"), run_name="__main__")
