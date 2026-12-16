"""Runner entry for SourceArt/Animation/Editor/ith_anim_import_ual.py (Animation studio,
It's History, a game by Apoth/TP). The PC runner's run_script step only runs
Game/Scripts/<name>.py, so this file just finds the real script and runs it.

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
os.environ.setdefault("ITH_REPO_ROOT", REPO)
EDITOR = os.path.join(REPO, "SourceArt", "Animation", "Editor")
if EDITOR not in sys.path:
    sys.path.insert(0, EDITOR)

import importlib  # noqa: E402

# A long-lived editor keeps modules cached: reload so edits and the problem list start fresh.
import ith_anim_common  # noqa: E402
import ith_anim_import_mixamo  # noqa: E402  (the UAL importer borrows its helpers)
import ith_anim_import_ual  # noqa: E402

for _m in (ith_anim_common, ith_anim_import_mixamo, ith_anim_import_ual):
    importlib.reload(_m)
ith_anim_import_ual.main()
