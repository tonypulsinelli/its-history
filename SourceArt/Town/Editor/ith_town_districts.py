"""ith_town_districts -- one level per district with its blockout (TWN-07).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it only replaces its own assets and actors):
  1. Writes SM_ITH_Town_District_<Name>.glb with districts.py into SourceArt/Town/Generated/
     (Main Street's shopfronts, reserve-lot gardens/garages/sheds, St. Agnes, the Undertow,
     the water tower, the Rivoli, the Falls Mall, the Iron Bridge truss).
  2. Imports them under /Game/ItsHistory/Town/Meshes (Interchange layout,
     Meshes/<Name>/StaticMeshes/<Name>; slots WallA, WallB, WallC, Roof, Glass, Trim, Hedge,
     Screen) and saves everything there.
  3. For each district in Data/Town/levels.json, opens or creates its level (the "level"
     path, e.g. /Game/ItsHistory/Town/Levels/LI_Town_Downtown: a plain level, no World
     Partition, so Slice can stream it or wrap it in a Level Instance), places the mesh at
     the world origin labelled ITH_Town_District_<Name>, and saves.

Needs L_Town_Terrain built from the current plan (ith_town_terrain) so heights agree.
Prints, last:  ITH_TOWN_DISTRICTS=<count>
Run: Game/Scripts/ith_town_districts.py through the runner in the full editor (run_script_editor;
the commandlet has no editor world to place actors in).
"""
from __future__ import annotations

import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOWN = os.path.abspath(os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(TOWN, "Tools"))
sys.path.insert(0, HERE)

import districts  # noqa: E402
import ith_town_streets as streets  # noqa: E402
import ith_town_terrain as terrain  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

GENERATED = os.path.join(TOWN, "Generated")
LEVELS_JSON = os.path.join(TOWN, "..", "..", "Data", "Town", "levels.json")


def log(msg):
    (unreal.log if unreal else print)("[ith_town_districts] " + msg)


def district_levels():
    with open(LEVELS_JSON, encoding="utf-8") as f:
        return [(d["id"], d["level"]) for d in json.load(f)["districts"]]


def label(district):
    return "ITH_Town_District_" + "".join(w.capitalize() for w in district.split("_"))


def open_level(path, les):
    # Never switch away from someone's unsaved map; our own levels are saved as we go.
    dirty = [str(p.get_name()) for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()]
    dirty = [d for d in dirty if not d.split("/")[-1].startswith(("LI_Town_", "L_Town_"))]
    if dirty:
        raise RuntimeError("unsaved maps open (%s); save or discard them, then re-run" % ", ".join(dirty))
    ok = les.load_level(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else les.new_level(path)
    if not ok:
        raise RuntimeError("could not open or create " + path)


def main():
    if not unreal.EditorAssetLibrary.does_asset_exist(terrain.LEVEL):
        raise RuntimeError(terrain.LEVEL + " is missing; run ith_town_terrain first")
    streets.check_landscape_is_current()
    districts.main(["--out", GENERATED])
    meshes = {}
    for did, _ in district_levels():
        name = districts.Districts.mesh_name(did)
        meshes[did] = streets.import_mesh(name, os.path.join(GENERATED, name + ".glb"))
    streets.save_imports()
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    for did, path in district_levels():
        open_level(path, les)
        streets.place(meshes[did], label(did))
        if not les.save_current_level():
            raise RuntimeError("could not save " + path)
        log("built " + path)
    print("ITH_TOWN_DISTRICTS=%d" % len(meshes))


if __name__ == "__main__" and unreal:
    main()
