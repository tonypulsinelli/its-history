"""ith_town_districts -- one level per district with its blockout (TWN-07).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it only replaces its own assets and actors):
  1. Writes SM_ITH_Town_District_<Name>.glb with districts.py into SourceArt/Town/Generated/:
     since TWN-17 only what World's kit has no recipe for (the Undertow, the water tower, the
     Rivoli, the Falls Mall, the Iron Bridge truss).
  2. Imports them under /Game/ItsHistory/Town/Meshes (Interchange layout,
     Meshes/<Name>/StaticMeshes/<Name>; slots WallB, WallC, Roof, Glass, Trim, Screen and, in old
     kit=False runs, WallA, Hedge) and saves everything there.
  3. For each district in Data/Town/levels.json, opens or creates its level (the "level"
     path, e.g. /Game/ItsHistory/Town/Levels/LI_Town_Downtown: a plain level, no World
     Partition, so Slice can stream it or wrap it in a Level Instance), places the mesh at
     the world origin labelled ITH_Town_District_<Name>, then (TWN-17, ith_town_kit.py) the
     district's kit buildings as HISM actors tagged ITH_TownKit (Main Street's shopfronts,
     reserve-lot garages, sheds and garden hedges, St. Agnes), and saves.

Needs World's kit and material instances imported (Game/Scripts/ith_world_kit.py); a missing
kit mesh stops the run before any level is touched.
Needs L_Town_Terrain built from the current plan (ith_town_terrain) so heights agree.
Prints:  ITH_TOWN_KIT=<module instances placed>, then last  ITH_TOWN_DISTRICTS=<count>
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
import ith_town_kit as kit  # noqa: E402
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


def remove_label(lbl):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in actors.get_all_level_actors():
        if a.get_actor_label() == lbl:
            actors.destroy_actor(a)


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
    kit_plan = kit.plan()
    kit_meshes = kit.find_meshes([g for groups in kit_plan.values() for g in groups])
    kit_mis, kit_n = {}, 0
    districts.main(["--out", GENERATED])
    meshes = {}
    for did, _ in district_levels():
        name = districts.Districts.mesh_name(did)
        glb = os.path.join(GENERATED, name + ".glb")
        if os.path.exists(glb):  # a district whose buildings are all kit-built has no blockout mesh
            meshes[did] = streets.import_mesh(name, glb)
    streets.save_imports()
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    for did, path in district_levels():
        open_level(path, les)
        if did in meshes:
            streets.place(meshes[did], label(did))
        else:
            remove_label(label(did))  # an earlier run's blockout
        kit_n += kit.place_district(did, kit_plan.get(did, []), kit_meshes, kit_mis)
        if not les.save_current_level():
            raise RuntimeError("could not save " + path)
        log("built " + path)
    print("ITH_TOWN_KIT=%d" % kit_n)
    print("ITH_TOWN_DISTRICTS=%d" % len(district_levels()))


if __name__ == "__main__" and unreal:
    main()
