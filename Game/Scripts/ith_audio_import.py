"""Runner entry for SourceArt/Audio/Editor/ith_audio_import.py (Audio studio, card AUD-02,
It's History, a game by Apoth/TP). The PC runner's run_script step only runs
Game/Scripts/<name>.py, so this file just finds the real script and runs it.

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
os.environ.setdefault("ITH_REPO_ROOT", REPO)
EDITOR = os.path.join(REPO, "SourceArt", "Audio", "Editor")
if EDITOR not in sys.path:
    sys.path.insert(0, EDITOR)

import importlib  # noqa: E402

import ith_audio_import  # noqa: E402

importlib.reload(ith_audio_import)
ith_audio_import.main()
