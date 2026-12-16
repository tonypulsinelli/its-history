"""Runner entry for SourceArt/Interiors/Editor/ith_int_blockout.py (Interiors studio, INT-01,
It's History, a game by Apoth/TP). The PC runner only runs Game/Scripts/<name>.py, so this
file just finds the real script and runs it. Needs the full editor: runner step
run_script_editor (scene captures render), not the commandlet.

Needs in the runner snapshot: SourceArt/Interiors/Editor/ and Data/Interiors/ (with proof/).

*** UNTESTED IN UE until the PC runner logs ITH_INT_HOUSE_DONE.
"""
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
os.environ.setdefault("ITH_REPO_ROOT", REPO)
EDITOR = os.path.join(REPO, "SourceArt", "Interiors", "Editor")
if EDITOR not in sys.path:
    sys.path.insert(0, EDITOR)

import importlib  # noqa: E402

import ith_int_blockout  # noqa: E402

importlib.reload(ith_int_blockout)  # a long-lived editor keeps modules cached
ith_int_blockout.main()
