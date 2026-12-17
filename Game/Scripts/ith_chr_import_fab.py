"""Runner entry for SourceArt/Characters/Editor/ith_chr_import_fab.py (Characters studio,
It's History, a game by Apoth/TP). The PC runner's run_script_editor step only runs
Game/Scripts/<name>.py, so this file just finds the real script and runs it.

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
os.environ.setdefault("ITH_REPO_ROOT", REPO)
EDITOR = os.path.join(REPO, "SourceArt", "Characters", "Editor")
if EDITOR not in sys.path:
    sys.path.insert(0, EDITOR)

import importlib  # noqa: E402

# A long-lived editor keeps modules cached: reload so edits and the problem list start fresh.
import ith_chr_common  # noqa: E402
import ith_chr_mapping  # noqa: E402
import ith_chr_import_fab  # noqa: E402

for _m in (ith_chr_common, ith_chr_mapping, ith_chr_import_fab):
    importlib.reload(_m)
ith_chr_import_fab.C.reset_problems()
ith_chr_import_fab.main()
