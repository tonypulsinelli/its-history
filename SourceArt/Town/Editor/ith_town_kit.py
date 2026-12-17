"""ith_town_kit -- place the district buildings made from World's kit (TWN-17).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

Called by ith_town_districts.py for each district level while it is open (it is not a runner
entry of its own). For the level's district it:
  * removes every actor an earlier run made (tag ITH_TownKit);
  * spawns one actor per (kit mesh, material set), "ITH_TownKit_<District>_<Mesh>_<n>",
    holding one HierarchicalInstancedStaticMeshComponent with all its instances in world space,
    in the outliner folder Town/Kit, tagged ITH_TownKit and ITH_TownKit:<district>;
  * per-instance custom data as World's street dressing: 0 = wear bias (added to the masters'
    Wear), 1 = tint, 2 = fails_below;
  * materials by slot name: the mesh's slot "Wall" (or "Wall_..." from the importer) gets the
    building's Wall instance, and so on; a slot with no entry keeps the mesh default.

The instances come from SourceArt/Town/Tools/kitdress.py (Data/Town/kit_buildings.json is the
committed list of buildings). Needs World's kit imported to /Game/ItsHistory/World/Kit and its
material instances in /Game/ItsHistory/World/Materials (Game/Scripts/ith_world_kit.py): a
missing mesh stops the run, because the district blockout no longer has these buildings.
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOWN = os.path.abspath(os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(TOWN, "Tools"))

import kitdress  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

TAG = "ITH_TownKit"
FOLDER = "Town/Kit"
CUSTOM_DATA = 3


def log(msg):
    (unreal.log if unreal else print)("[ith_town_kit] " + msg)


def camel(district):
    return "".join(w.capitalize() for w in district.split("_"))


def plan(kd=None):
    """{district: [group]} with group = {label, mesh, assets (paths to try), materials {slot: path},
    instances}. Pure, so the tests can check it without Unreal."""
    kd = kd or kitdress.KitDress()
    out = {}
    for did, groups in sorted(kd.instances().items()):
        rows, count = [], {}
        for (mesh, slots), inst in sorted(groups.items()):
            n = count[mesh] = count.get(mesh, 0) + 1
            rows.append({
                "label": "ITH_TownKit_%s_%s_%d" % (camel(did), mesh.replace("SM_", ""), n),
                "mesh": mesh,
                "assets": ["%s/%s" % (kitdress.KIT_PATH, mesh), "%s/%s/StaticMeshes/%s" % (kitdress.KIT_PATH, mesh, mesh)],
                "materials": {slot: "%s/%s" % (kitdress.MI_PATH, mi) for slot, mi in slots},
                "instances": inst,
            })
        out[did] = rows
    return out


def _load(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    return None


def find_meshes(groups):
    meshes = {}
    for g in groups:
        if g["mesh"] in meshes:
            continue
        for p in g["assets"]:
            m = _load(p)
            if isinstance(m, unreal.StaticMesh):
                meshes[g["mesh"]] = m
                break
        else:
            raise RuntimeError("%s is not in %s: run Game/Scripts/ith_world_kit.py first" % (g["mesh"], kitdress.KIT_PATH))
    return meshes


def clear(district=None):
    want = TAG if district is None else "%s:%s" % (TAG, district)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    n = 0
    for a in list(actors.get_all_level_actors()):
        if want in [str(t) for t in (a.get_editor_property("tags") or [])]:
            actors.destroy_actor(a)
            n += 1
    return n


def _add_hism(actor):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sds.k2_gather_subobject_data_for_instance(actor)
    handle, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(
        parent_handle=handles[0], new_class=unreal.HierarchicalInstancedStaticMeshComponent, blueprint_context=None))
    if not fail.is_empty():
        raise RuntimeError("add_new_subobject failed: %s" % fail)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    return lib.get_object(lib.get_data(handle))


def _transform(i):
    x, y, z = i["location"]
    pitch, yaw, roll = i["rotation"]
    return unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw), unreal.Vector(*i["scale"]))


def spawn(g, mesh, district, mis):
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actors.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
    if actor is None:
        raise RuntimeError("could not spawn %s: run in the full editor (run_script_editor)" % g["label"])
    actor.set_actor_label(g["label"])
    actor.set_folder_path(FOLDER)
    actor.set_editor_property("tags", [TAG, "%s:%s" % (TAG, district)])
    comp = _add_hism(actor)
    comp.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    comp.set_static_mesh(mesh)
    for m in mesh.get_editor_property("static_materials"):
        slot = str(m.get_editor_property("material_slot_name"))
        path = g["materials"].get(slot) or g["materials"].get(slot.split("_")[0])
        if not path:
            continue
        if path not in mis:
            mis[path] = _load(path)
            if mis[path] is None:
                log("WARNING %s missing: slot %s of %s keeps the mesh default" % (path, slot, g["mesh"]))
        if mis[path] is not None:
            comp.set_material_by_name(slot, mis[path])
    if hasattr(comp, "set_num_custom_data_floats"):
        comp.set_num_custom_data_floats(CUSTOM_DATA)
    else:
        comp.set_editor_property("num_custom_data_floats", CUSTOM_DATA)
    comp.add_instances([_transform(i) for i in g["instances"]], False, True)  # world space
    for idx, i in enumerate(g["instances"]):
        comp.set_custom_data(idx, i["custom"], mark_render_state_dirty=False)
    comp.mark_render_state_dirty()
    return len(g["instances"])


def place_district(district, groups, meshes, mis):
    """In the open level: replace this district's kit buildings. Returns instances placed."""
    removed = clear(district)
    n = 0
    with unreal.ScopedEditorTransaction("ITH town kit " + district):
        for g in groups:
            n += spawn(g, meshes[g["mesh"]], district, mis)
    log("%s: %d instances in %d actors (removed %d old)" % (district, n, len(groups), removed))
    return n
