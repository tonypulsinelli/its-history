"""ith_world_luts -- make and import the per-life colour-grade LUTs (A game by Apoth/TP).

Runner launcher (run_script takes no args): runs SourceArt/World/Tools/lutgen.py on
Data/World/grades.json (writes SourceArt/World/Generated/LUTs), then ith_import_luts imports
/Game/ItsHistory/World/LUTs/T_LUT_ITH_<id> (neutral, clearday, sunprint, tapeglow, goldleaf, echo).
Lighting's runtime grades (LGT-16) load those textures by that path.

lutgen needs numpy and Pillow; both are pip-installed into <Project>/Saved/PythonDeps with the
engine's own Python when missing (same as ith_world_house's numpy). Safe to re-run.

Run: runner run_script step, or the Output Log: py "<repo>/Game/Scripts/ith_world_luts.py"
"""
from __future__ import annotations

import importlib
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_world_house as H  # noqa: E402  (puts SourceArt/World/{Editor,Tools} on sys.path)

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None


def ensure_pillow():
    """Import PIL, pip-installing Pillow next to numpy (Saved/PythonDeps) when the engine lacks it."""
    try:
        import PIL  # noqa: F401
        return
    except ImportError:
        pass
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    target = os.path.join(saved, "PythonDeps")
    os.makedirs(target, exist_ok=True)
    if target not in sys.path:
        sys.path.insert(0, target)
    importlib.invalidate_caches()
    try:
        import PIL  # noqa: F401,F811
        return
    except ImportError:
        pass
    engine = unreal.Paths.convert_relative_path_to_full(unreal.Paths.engine_dir())
    plat = {"win32": ("Win64", "python.exe"), "darwin": ("Mac", "bin/python3")}.get(sys.platform, ("Linux", "bin/python3"))
    exe = os.path.join(engine, "Binaries", "ThirdParty", "Python3", plat[0], plat[1])
    if not os.path.exists(exe):
        raise RuntimeError(f"Pillow is missing and the engine's Python was not found at {exe}")
    H.log(f"Pillow missing: installing into {target} with {exe}")
    subprocess.run([exe, "-m", "pip", "install", "--disable-pip-version-check", "--target", target, "Pillow"], check=True)
    importlib.invalidate_caches()
    import PIL  # noqa: F401,F811


def main():
    H.ensure_numpy()
    ensure_pillow()
    import ith_common as C
    import lutgen
    lutgen.generate(os.path.join(C.DATA_DIR, "grades.json"), os.path.join(C.DATA_DIR, "art_tokens.json"),
                    C.LUT_DIR, verbose=False)
    import ith_import_luts
    done = ith_import_luts.import_luts()
    H.log(f"ith_world_luts: {len(done)} LUT textures imported into {C.LUT_PATH}")
    print(f"ITH_WORLD_LUTS={len(done)}")


if __name__ == "__main__" and unreal is not None:
    main()
