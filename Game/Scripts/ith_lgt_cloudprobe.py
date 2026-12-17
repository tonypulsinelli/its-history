"""Runner entry for SourceArt/Lighting/Editor/ith_lgt_cloudprobe.py (Lighting studio,
It's History, a game by Apoth/TP). The PC runner's run_script step only runs
Game/Scripts/<name>.py, so this file just finds the real script and runs it.

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import importlib
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
EDITOR = os.path.join(REPO, "SourceArt", "Lighting", "Editor")
if EDITOR not in sys.path:
    sys.path.insert(0, EDITOR)

import ith_lgt_cloudprobe  # noqa: E402

importlib.reload(ith_lgt_cloudprobe)
ith_lgt_cloudprobe.main()
