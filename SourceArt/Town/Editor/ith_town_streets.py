"""ith_town_streets -- lay Marrow Falls' streets, the river and the Falls on the terrain (TWN-09).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it only replaces its own assets and actors):
  1. Writes SM_ITH_Town_Streets.glb and SM_ITH_Town_Water.glb with townmesh.py into
     SourceArt/Town/Generated/ (gitignored).
  2. Imports them under /Game/ItsHistory/Town/Meshes. Interchange imports a .glb as a
     scene, so each mesh lives at Meshes/<Name>/StaticMeshes/<Name> with its glTF
     placeholder materials in Meshes/<Name>/Materials. It stays there, so re-runs import
     over the same asset. Everything under Meshes is saved.
     Material slots: Road, Curb, Sidewalk, Verge, Path, BridgeDeck, Water, Falls.
  3. Opens the Town level /Game/ItsHistory/Town/Levels/L_Town_Terrain (built by
     ith_town_terrain.py; run that first) and places both meshes at the world origin,
     labelled ITH_Town_Streets and ITH_Town_Water, replacing any earlier ones. Saves.
  4. Sets M_ITH_Town_River / M_ITH_Town_Falls on the water mesh if ith_town_water has
     built them (TWN-13), since each re-import resets the slots.

Refuses to run if L_Town_Terrain is missing or was built from an older plan.
Prints, last:  ITH_TOWN_STREETS=/Game/ItsHistory/Town/Meshes/SM_ITH_Town_Streets/StaticMeshes/SM_ITH_Town_Streets
Run: Game/Scripts/ith_town_streets.py through the runner in the full editor (run_script_editor;
the commandlet has no editor world to place actors in).
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOWN = os.path.abspath(os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(TOWN, "Tools"))
sys.path.insert(0, HERE)

import json  # noqa: E402

import townmesh  # noqa: E402
import towngen  # noqa: E402
import ith_town_terrain as terrain  # noqa: E402
import ith_town_water as water  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

MESH_PATH = "/Game/ItsHistory/Town/Meshes"
GENERATED = os.path.join(TOWN, "Generated")
MESHES = ("SM_ITH_Town_Streets", "SM_ITH_Town_Water")
LABELS = {"SM_ITH_Town_Streets": "ITH_Town_Streets", "SM_ITH_Town_Water": "ITH_Town_Water"}


def log(msg):
    (unreal.log if unreal else print)("[ith_town_streets] " + msg)


def write_meshes():
    townmesh.main(["--out", GENERATED])
    return {n: os.path.join(GENERATED, n + ".glb") for n in MESHES}


def check_landscape_is_current():
    """The meshes drape on the plan's terrain, so the landscape must come from the same plan."""
    meta_path = os.path.splitext(terrain.HEIGHTMAP)[0] + ".json"
    if not os.path.exists(meta_path):
        raise RuntimeError("no heightmap sidecar at %s; run ith_town_terrain first" % meta_path)
    with open(meta_path, encoding="utf-8") as f:
        built = json.load(f).get("planHash")
    if built != towngen.plan_hash():
        raise RuntimeError("the landscape was built from an older town plan; run ith_town_terrain first")


def import_mesh(name, glb):
    """Imports into <MESH_PATH>/<name>/ (Interchange's scene layout) and keeps the mesh at
    <MESH_PATH>/<name>/StaticMeshes/<name>, so a re-run re-imports over the same asset and
    the level's reference never breaks (no delete, no rename, no redirectors)."""
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", glb)
    task.set_editor_property("destination_path", MESH_PATH)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    for obj_path in list(task.get_editor_property("imported_object_paths") or []):
        asset = unreal.EditorAssetLibrary.load_asset(str(obj_path))
        if isinstance(asset, unreal.StaticMesh):
            log("imported " + str(obj_path))
            return asset
    raise RuntimeError("no StaticMesh imported from " + glb)


def save_imports():
    # Mesh, placeholder materials and the Interchange scene asset all get saved, or a
    # headless run would leave the mesh pointing at materials that were never written.
    if not unreal.EditorAssetLibrary.save_directory(MESH_PATH, only_if_is_dirty=False, recursive=True):
        raise RuntimeError("could not save " + MESH_PATH)


def place(mesh, label):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in actors.get_all_level_actors():
        if a.get_actor_label() == label:
            actors.destroy_actor(a)
    a = actors.spawn_actor_from_object(mesh, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    if a is None:
        # A commandlet (UnrealEditor-Cmd -run=pythonscript) has no editor world to spawn into.
        raise RuntimeError("could not spawn %s: run this in the full editor (runner step run_script_editor)" % label)
    a.set_actor_label(label)
    comp = a.get_component_by_class(unreal.StaticMeshComponent)
    if comp:
        comp.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    return a


def main():
    if not unreal.EditorAssetLibrary.does_asset_exist(terrain.LEVEL):
        raise RuntimeError(terrain.LEVEL + " is missing; run ith_town_terrain first")
    check_landscape_is_current()
    glbs = write_meshes()
    meshes = {n: import_mesh(n, p) for n, p in glbs.items()}
    save_imports()
    # a re-import puts glTF placeholder materials back: set the water ones again (TWN-13)
    water.apply_to(meshes["SM_ITH_Town_Water"])
    les = terrain.open_level()
    for n, m in meshes.items():
        place(m, LABELS[n])
        log("placed " + LABELS[n])
    if not les.save_current_level():
        raise RuntimeError("could not save " + terrain.LEVEL)
    print("ITH_TOWN_STREETS=" + meshes["SM_ITH_Town_Streets"].get_path_name().split(".")[0])


if __name__ == "__main__" and unreal:
    main()
