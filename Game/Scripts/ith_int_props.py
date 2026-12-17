"""Runner entry for INT-02 (Interiors studio, It's History, a game by Apoth/TP): generate our own
prop meshes, import them, then rebuild and render the House A blockout with them. The PC runner
only runs Game/Scripts/<name>.py, so this file only calls the studio's own scripts:
  1. SourceArt/Interiors/Tools/propgen.py   (numpy; installed into <Project>/Saved/PythonDeps
     with the engine's own pip if UE's Python lacks it, the way ith_world_house.py does)
  2. SourceArt/Interiors/Editor/ith_int_import_props.py   -> /Game/ItsHistory/Interiors/Props
  3. SourceArt/Interiors/Editor/ith_int_blockout.py       -> L_INT_HouseA_Looks + 13 renders
Needs the full editor (scene captures render): runner step run_script_editor.
Needs in the runner snapshot: SourceArt/Interiors/, SourceArt/World/Tools/kitgen.py, Data/Interiors/.

*** UNTESTED IN UE until the PC runner logs ITH_INT_PROPS_IMPORTED and ITH_INT_HOUSE_DONE.
"""
import importlib
import os
import subprocess
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
os.environ.setdefault("ITH_REPO_ROOT", REPO)
for p in (os.path.join(REPO, "SourceArt", "Interiors", "Editor"), os.path.join(REPO, "SourceArt", "Interiors", "Tools")):
    if p not in sys.path:
        sys.path.insert(0, p)

import unreal  # noqa: E402


def log(msg):
    unreal.log("[ITH INT] " + msg)
    print("[ITH INT] " + msg)


def ensure_numpy():
    """numpy for propgen: UE's Python may not ship it (same approach as ith_world_house.py)."""
    try:
        import numpy  # noqa: F401
        return
    except ImportError:
        pass
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    target = os.path.join(saved, "PythonDeps")
    os.makedirs(target, exist_ok=True)  # a path added before it exists gets a cached None finder
    if target not in sys.path:
        sys.path.insert(0, target)
    try:
        import numpy  # noqa: F401
        return
    except ImportError:
        pass
    engine = unreal.Paths.convert_relative_path_to_full(unreal.Paths.engine_dir())
    plat = {"win32": ("Win64", "python.exe"), "darwin": ("Mac", "bin/python3")}.get(sys.platform, ("Linux", "bin/python3"))
    exe = os.path.join(engine, "Binaries", "ThirdParty", "Python3", plat[0], plat[1])
    if not os.path.exists(exe):
        raise RuntimeError(f"numpy is missing and the engine's Python was not found at {exe}")
    log(f"numpy missing: installing into {target} with {exe}")
    subprocess.run([exe, "-m", "pip", "install", "--disable-pip-version-check", "--target", target, "numpy"], check=True)
    importlib.invalidate_caches()
    import numpy  # noqa: F401,F811


ensure_numpy()
import propgen  # noqa: E402
import ith_int_import_props  # noqa: E402
import ith_int_blockout  # noqa: E402

for mod in (propgen, ith_int_import_props, ith_int_blockout):
    importlib.reload(mod)  # a long-lived editor keeps modules cached

_, fell_back, _ = propgen.generate(verbose=True)
log(f"propgen: meshes in {propgen.DEFAULT_OUT}; fell back: {fell_back or 'none'}")
ith_int_import_props.import_props()
ith_int_blockout.main()
