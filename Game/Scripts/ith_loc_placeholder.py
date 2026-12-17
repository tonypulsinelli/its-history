"""Runner entry (Localization studio, LOC): one step of the UE localization pipeline, 'placeholder'.
It's History, a game by Apoth/TP. Thin wrapper: all logic is in ith_loc_pipeline.py next to this file.
Prints IH_LOC_GATHER=OK/FAIL and writes ith_loc_placeholder.json to $ITH_RUNNER_OUT (or Game/Saved/Localization)."""
import importlib.util
import os
import sys

_spec = importlib.util.spec_from_file_location(
    "ith_loc_pipeline", os.path.join(os.path.dirname(os.path.abspath(__file__)), "ith_loc_pipeline.py"))
_mod = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_mod)
_code = _mod.main(["--steps", "placeholder"])
if _mod.unreal is None:
    sys.exit(_code)
