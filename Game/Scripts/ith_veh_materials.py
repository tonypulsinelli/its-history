"""Runner entry for SourceArt/Vehicles/Editor/ith_veh_materials.py (Vehicles studio,
It's History, a game by Apoth/TP). The PC runner's run_script step only runs
Game/Scripts/<name>.py, so this file just finds the real script and runs it.
Builds M_ITH_Vehicle and MI_ITH_Vehicle_* in /Game/ItsHistory/Vehicles/Materials
(VEH-04). Prints ITH_VEH_MATERIALS=<count> last; writes logs/Vehicles/veh_materials.txt
when ITH_RUNNER_OUT is set.

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
os.environ.setdefault("ITH_REPO_ROOT", REPO)
EDITOR = os.path.join(REPO, "SourceArt", "Vehicles", "Editor")
if EDITOR not in sys.path:
    sys.path.insert(0, EDITOR)

import importlib  # noqa: E402

import ith_veh_materials  # noqa: E402

importlib.reload(ith_veh_materials)
ith_veh_materials.main()
