"""ith_town_landmarks -- lay the landmark blockouts on the town terrain (TWN-08).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it only replaces its own assets and actors):
  1. Writes SM_ITH_Town_Landmark_{Falls,School,Cemetery}.glb with landmarks.py into
     SourceArt/Town/Generated/ (gitignored). Data/Town/landmarks.json is not touched.
  2. Imports them under /Game/ItsHistory/Town/Meshes (Interchange layout:
     Meshes/<Name>/StaticMeshes/<Name>, placeholder materials in Meshes/<Name>/Materials;
     slots Rock, Stone, Metal, Wood, Turf, Path) and saves everything there.
  3. Opens /Game/ItsHistory/Town/Levels/L_Town_Terrain and places each mesh at the world
     origin, labelled ITH_Town_Landmark_Falls / _School / _Cemetery. Saves.

Refuses to run if L_Town_Terrain is missing or was built from an older plan (the Falls'
cave, its stair trench and the Pikes' field are cut into the terrain, so run
ith_town_terrain first after any plan or towngen change).
Prints, last:  ITH_TOWN_LANDMARKS=<count>
Run: Game/Scripts/ith_town_landmarks.py through the runner in the full editor (run_script_editor;
the commandlet has no editor world to place actors in).
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOWN = os.path.abspath(os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(TOWN, "Tools"))
sys.path.insert(0, HERE)

import landmarks  # noqa: E402
import ith_town_streets as streets  # noqa: E402
import ith_town_terrain as terrain  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

GENERATED = os.path.join(TOWN, "Generated")
MESHES = ("SM_ITH_Town_Landmark_Falls", "SM_ITH_Town_Landmark_School", "SM_ITH_Town_Landmark_Cemetery")


def log(msg):
    (unreal.log if unreal else print)("[ith_town_landmarks] " + msg)


def label(name):
    return "ITH_Town_Landmark_" + name.rsplit("_", 1)[1]


def main():
    if not unreal.EditorAssetLibrary.does_asset_exist(terrain.LEVEL):
        raise RuntimeError(terrain.LEVEL + " is missing; run ith_town_terrain first")
    streets.check_landscape_is_current()
    landmarks.main(["--out", GENERATED, "--meshes-only"])
    meshes = {n: streets.import_mesh(n, os.path.join(GENERATED, n + ".glb")) for n in MESHES}
    streets.save_imports()
    les = terrain.open_level()
    for n, m in meshes.items():
        streets.place(m, label(n))
        log("placed " + label(n))
    if not les.save_current_level():
        raise RuntimeError("could not save " + terrain.LEVEL)
    print("ITH_TOWN_LANDMARKS=%d" % len(meshes))


if __name__ == "__main__" and unreal:
    main()
