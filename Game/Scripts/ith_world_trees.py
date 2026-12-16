"""ith_world_trees -- import World art's seasonal kit trees (WLD-09) for the town director (A game by Apoth/TP).

Runner launcher (run_script takes a script name only, so the tree list lives here):
imports the street/yard tree modules of Data/World/kit_street.json into
/Game/ItsHistory/World/Kit with their slot materials (MI_ITH_Wood_Foliage_Bark*,
MI_ITH_Foliage_*). Every variant of a module comes with it, e.g. SM_StreetTree_Maple
(iron grate) and SM_StreetTree_Maple_Lawn. AIHTownDirector::BuildGround loads
/Game/ItsHistory/World/Kit/SM_StreetTree_Maple and falls back to primitives without it.

Safe on its own or after ith_world_house.py: it regenerates the kit meshes, makes sure
MPC_ITH_World and M_ITH_Foliage exist (an existing master is kept) and the palette
instances are made, then imports only the trees.

Run: runner run_script step, or the Output Log: py "<repo>/Game/Scripts/ith_world_trees.py"
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_world_house as H  # noqa: E402  (sets up the SourceArt/World paths)

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

TREE_MODULES = ("SM_StreetTree_Maple", "SM_StreetTree_Oak", "SM_YardTree_Birch", "SM_Tree_Conifer")
FOLIAGE_MASTER = "M_ITH_Foliage"


def prepare():
    """Kit meshes, MPC, M_ITH_Foliage (kept if present) and the palette instances."""
    H.ensure_numpy()
    H.generate_meshes()
    H.ensure_mpc()
    colour, rough, kind = H.MASTERS[FOLIAGE_MASTER]
    H.make_master(FOLIAGE_MASTER, colour, rough, kind)
    import ith_make_materials
    ith_make_materials.make_materials()


def main():
    prepare()
    import ith_import_kit
    done = ith_import_kit.import_kit(list(TREE_MODULES))
    H.log(f"ith_world_trees: {len(done)} tree meshes: {', '.join(sorted(done))}")
    print(f"ITH_WORLD_TREES={len(done)}")


if __name__ == "__main__" and unreal is not None:
    main()
