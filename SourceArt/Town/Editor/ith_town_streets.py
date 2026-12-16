"""ith_town_streets -- lay Marrow Falls' streets, the river and the Falls on the terrain (TWN-09).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it only replaces its own assets and actors):
  1. Writes SM_ITH_Town_Streets.glb and SM_ITH_Town_Water.glb with townmesh.py into
     SourceArt/Town/Generated/ (gitignored).
  2. Imports them to /Game/ItsHistory/Town/Meshes/<Name>. Interchange imports a .glb as a
     scene (mesh at <dest>/<Name>/StaticMeshes/<Name>); the mesh is moved up to
     <dest>/<Name> and its glTF placeholder materials stay in <dest>/<Name>/Materials.
     Material slots: Road, Curb, Sidewalk, Verge, Path, BridgeDeck, Water, Falls.
  3. Opens the Town level /Game/ItsHistory/Town/Levels/L_Town_Terrain (built by
     ith_town_terrain.py; run that first) and places both meshes at the world origin,
     labelled ITH_Town_Streets and ITH_Town_Water, replacing any earlier ones. Saves.

Prints, last:  ITH_TOWN_STREETS=/Game/ItsHistory/Town/Meshes/SM_ITH_Town_Streets
Run: Game/Scripts/ith_town_streets.py through the runner (run_script).
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOWN = os.path.abspath(os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(TOWN, "Tools"))
sys.path.insert(0, HERE)

import townmesh  # noqa: E402
import ith_town_terrain as terrain  # noqa: E402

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


def import_mesh(name, glb):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", glb)
    task.set_editor_property("destination_path", MESH_PATH)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wanted = MESH_PATH + "/" + name
    for obj_path in list(task.get_editor_property("imported_object_paths") or []):
        asset = unreal.EditorAssetLibrary.load_asset(str(obj_path))
        if isinstance(asset, unreal.StaticMesh):
            src = str(obj_path).split(".")[0]
            if src != wanted:
                if unreal.EditorAssetLibrary.does_asset_exist(wanted):
                    unreal.EditorAssetLibrary.delete_asset(wanted)
                if not unreal.EditorAssetLibrary.rename_asset(src, wanted):
                    raise RuntimeError("could not move %s to %s" % (src, wanted))
            mesh = unreal.EditorAssetLibrary.load_asset(wanted)
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
            return mesh
    raise RuntimeError("no StaticMesh imported from " + glb)


def place(mesh, label):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in actors.get_all_level_actors():
        if a.get_actor_label() == label:
            actors.destroy_actor(a)
    a = actors.spawn_actor_from_object(mesh, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    a.set_actor_label(label)
    comp = a.get_component_by_class(unreal.StaticMeshComponent)
    if comp:
        comp.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    return a


def main():
    glbs = write_meshes()
    meshes = {n: import_mesh(n, p) for n, p in glbs.items()}
    if not unreal.EditorAssetLibrary.does_asset_exist(terrain.LEVEL):
        raise RuntimeError(terrain.LEVEL + " is missing; run ith_town_terrain first")
    les = terrain.open_level()
    for n, m in meshes.items():
        place(m, LABELS[n])
        log("placed " + LABELS[n])
    les.save_current_level()
    print(f"ITH_TOWN_STREETS={MESH_PATH}/SM_ITH_Town_Streets")


if __name__ == "__main__" and unreal:
    main()
