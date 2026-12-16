"""ith_world_kit -- import World art's whole kit (A game by Apoth/TP).

Runner launcher: imports every module family of Data/World/kit.json and its module_files
(building, build-mode pieces, street props, interior pieces, trees) into
/Game/ItsHistory/World/Kit with their slot materials. ith_world_house.py imports only the
building kit the house needs; Build mode's catalog (SM_Stairs_1x1, SM_GardenBed_1x1, ...),
the street dressing and Interiors need the rest.

Same preparation as ith_world_trees.py (meshes, MPC, M_ITH_Foliage, palette instances); an
existing master is kept. Safe to re-run: already imported meshes are re-imported in place.

Run: runner run_script step, or the Output Log: py "<repo>/Game/Scripts/ith_world_kit.py"
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_world_trees as T  # noqa: E402  (sets up the SourceArt/World paths via ith_world_house)

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None


def main():
    T.prepare()
    import ith_import_kit
    done = ith_import_kit.import_kit(None)
    T.H.log(f"ith_world_kit: {len(done)} kit meshes imported")
    print(f"ITH_WORLD_KIT={len(done)}")


if __name__ == "__main__" and unreal is not None:
    main()
