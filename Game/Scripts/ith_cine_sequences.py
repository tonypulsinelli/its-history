"""Runner entry (Cinematics studio, CIN-05): bake the canonical scenes into Level Sequences
under /Game/ItsHistory/Cinematics/Sequences (LS_ITH_<Scene>) from SourceArt/Cinematics/Baked.

Thin launcher per Docs/STUDIOS.md: it only runs SourceArt/Cinematics/Editor/ith_cine_sequences.py.
A game by Apoth/TP.
"""
import os
import runpy

HERE = os.path.dirname(os.path.abspath(__file__))
runpy.run_path(os.path.join(HERE, "..", "..", "SourceArt", "Cinematics", "Editor", "ith_cine_sequences.py"), run_name="__main__")
