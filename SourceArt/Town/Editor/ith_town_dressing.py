"""ith_town_dressing -- walks, driveways and wild land beyond Wren Street (TWN-10/11/12, TWN-16).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it only replaces its own assets and actors):
  1. Writes the grey-box meshes into SourceArt/Town/Generated/ with streetdress.py, yards.py
     and wild.py (in that order: yards keep off the street pieces, trees off both). Since
     TWN-16 only what no other studio places is baked:
       SM_ITH_Town_Yard_<District>    front walks and driveways (paving, ramped to the sidewalks)
       SM_ITH_Town_Wild_<Zone>        woods, riverbank, fields, orchard, Founders' Green
     Not baked (their rows stay in the JSON as measured position hints): signs, poles and wires,
     hydrants, bus stops, fences, mailboxes and yard props (World's runtime dressing,
     AIHStreetDressing), lamps and street trees (Slice's town director), cars (Vehicles). So no
     SM_ITH_Town_Street_<District> is made, and an earlier run's Street actors are removed.
  2. Imports them under /Game/ItsHistory/Town/Meshes (Interchange layout,
     Meshes/<Name>/StaticMeshes/<Name>) and saves everything there.
  3. Places each district's Yard mesh in that district's level from Data/Town/levels.json
     (LI_Town_<District>, made by ith_town_districts), and the Wild meshes in L_Town_Terrain, all
     at the world origin, labelled ITH_Town_Yard_<District> and ITH_Town_Wild_<Zone>; then saves
     the levels.

The instance lists (Data/Town/street_dressing.json, yard_dressing.json, wild.json) are the
contract other studios read for positions (heights measured on the built street mesh).

Needs L_Town_Terrain built from the current plan (ith_town_terrain) and the district levels
(ith_town_districts; a missing district level is created empty).
Prints, last:  ITH_TOWN_DRESSING=<meshes placed>
Run: Game/Scripts/ith_town_dressing.py through the runner in the full editor (run_script_editor;
the commandlet has no editor world to place actors in).
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOWN = os.path.abspath(os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(TOWN, "Tools"))
sys.path.insert(0, HERE)

import streetdress  # noqa: E402
import wild  # noqa: E402
import yards  # noqa: E402
import ith_town_districts as districts_ed  # noqa: E402
import ith_town_streets as streets  # noqa: E402
import ith_town_terrain as terrain  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

GENERATED = os.path.join(TOWN, "Generated")


def log(msg):
    (unreal.log if unreal else print)("[ith_town_dressing] " + msg)


def label(mesh_name):
    return mesh_name.replace("SM_ITH_", "ITH_", 1)


def remove(lbl):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in actors.get_all_level_actors():
        if a.get_actor_label() == lbl:
            actors.destroy_actor(a)


def plan():
    """[(level path, [mesh names])]: districts' Street + Yard meshes, then the Wild zones."""
    out = []
    for did, path in districts_ed.district_levels():
        out.append((path, [streetdress.mesh_name(did), yards.mesh_name(did)]))
    out.append((terrain.LEVEL, [wild.mesh_name(z) for z in wild.ZONES]))
    return out


def write_meshes():
    """Fresh .glb files only (the Data/Town JSON is the committed contract; never rewritten
    here). Old copies go first, so a mesh a generator stops writing is not imported stale."""
    for _, names in plan():
        for n in names:
            path = os.path.join(GENERATED, n + ".glb")
            if os.path.exists(path):
                os.remove(path)
    for mod in (streetdress, yards, wild):
        if mod.main(["--out", GENERATED, "--meshes-only"]) != 0:
            raise RuntimeError(mod.__name__ + " failed")


def main():
    if not unreal.EditorAssetLibrary.does_asset_exist(terrain.LEVEL):
        raise RuntimeError(terrain.LEVEL + " is missing; run ith_town_terrain first")
    streets.check_landscape_is_current()
    write_meshes()
    levels = plan()
    meshes = {}
    for _, names in levels:
        for n in names:
            glb = os.path.join(GENERATED, n + ".glb")
            if not os.path.exists(glb):
                log("no %s (nothing to dress there); skipped" % n)
                continue
            meshes[n] = streets.import_mesh(n, glb)
    streets.save_imports()
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    placed = 0
    for path, names in levels:
        districts_ed.open_level(path, les)
        for n in names:
            if n in meshes:
                streets.place(meshes[n], label(n))
                placed += 1
            else:
                remove(label(n))  # an earlier run's, for a mesh that is no longer made
        if not les.save_current_level():
            raise RuntimeError("could not save " + path)
        log("dressed " + path)
    print("ITH_TOWN_DRESSING=%d" % placed)


if __name__ == "__main__" and unreal:
    main()
