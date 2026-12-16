"""ith_dress_street -- spawn the dressgen placements into the current level as
instanced static meshes (A game by Apoth/TP).

*** UNTESTED IN UE: written against the UE 5.4+ Python API in a cloud
*** container that cannot run Unreal. Check the Output Log on first run.

Prerequisites
  1. python3 SourceArt/World/Tools/kitgen.py      (street kit meshes)
  2. ith_make_materials.py, then ith_import_kit.py (meshes in /Game/ItsHistory/World/Kit)
  3. python3 SourceArt/World/Tools/dressgen.py    (-> Generated/Dressing/wren_street.json;
     --all for town.json)

Run from the editor Output Log (Python mode), with the target level open:
    py "<repo>/SourceArt/World/Editor/ith_dress_street.py"                      # Wren Street
    py "<repo>/SourceArt/World/Editor/ith_dress_street.py" town upkeep=0.3 wear=60
    py "<repo>/SourceArt/World/Editor/ith_dress_street.py" wren_street layers=furniture,lighting
    py "<repo>/SourceArt/World/Editor/ith_dress_street.py" wren_street skip=surface   # Slice built curbs/slabs
    py "<repo>/SourceArt/World/Editor/ith_dress_street.py" clear                 # remove our actors

What it does
  * reads Generated/Dressing/<scope>.json and keeps the placements visible at
    the chosen state (upkeep 0..1, lot wear 0..100; default = the file's
    'preview' state). Every state is in the file; pick another and re-run;
  * removes every actor this script made before (tag ITH_Dressing, plus
    ITH_Dressing:<scope>) -- nothing else in the level is touched;
  * spawns one actor per kit mesh, "ITH_Dress_<scope>_<Mesh>", holding one
    HierarchicalInstancedStaticMeshComponent with all its instances, in the
    outliner folder World/Dressing/<scope>;
  * per-instance custom data: 0 = wear bias, 1 = tint, 2 = fails_below
    (Materials read them with PerInstanceCustomData; see StreetDressing.md);
  * kit_street.json 'materials' overrides are set on the component (e.g.
    hydrants red, tyres asphalt), falling back to the mesh's own slots.
"""
from __future__ import annotations

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ith_common as C  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:
    unreal = None

DRESSING_DIR = os.path.join(C.GENERATED_DIR, "Dressing")
TAG = "ITH_Dressing"
FOLDER = "World/Dressing"
CUSTOM_DATA = ("wear_bias", "tint", "fails_below")


# ---- pure planning (unit-tested with a stub `unreal`) ---------------------------
def read_placements(scope: str = "wren_street") -> dict:
    path = os.path.join(DRESSING_DIR, scope + ".json")
    if not os.path.exists(path):
        raise RuntimeError(f"{path} missing -- run python3 SourceArt/World/Tools/dressgen.py first")
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def visible(p: dict, upkeep: float, lot_wear: float) -> bool:
    """Same rule as dressgen.visible: show bands are [lo, hi), null = open."""
    show = p.get("show") or {}
    for key, val in (("upkeep", upkeep), ("lot_wear", lot_wear)):
        band = show.get(key)
        if not band:
            continue
        lo, hi = band
        if lo is not None and val < lo:
            return False
        if hi is not None and val >= hi:
            return False
    return True


def plan_spawn(doc: dict, kit: dict = None, upkeep: float = None, lot_wear: float = None,
               layers=None, skip_layers=None) -> dict:
    """Group the visible placements by mesh.

    Returns {"scope", "upkeep", "lot_wear", "groups": [{"mesh", "module", "asset", "label",
    "materials": {slot: MI path}, "instances": [{"location", "rotation", "scale", "custom"}]}]},
    groups sorted by mesh name, instances in file order.
    """
    kit = kit or C.load_data("kit")
    mods = {m["id"]: m for m in kit["modules"]}
    prev = doc.get("preview", {})
    up = float(prev.get("upkeep", 1.0) if upkeep is None else upkeep)
    lw = float(prev.get("lot_wear", 0.0) if lot_wear is None else lot_wear)
    scope = doc.get("scope", {}).get("name", "dressing")
    layers = set(layers) if layers else None
    skip = set(skip_layers or ())
    groups = {}
    for p in doc["placements"]:
        if not visible(p, up, lw):
            continue
        if layers is not None and p.get("layer") not in layers:
            continue
        if p.get("layer") in skip:
            continue
        mesh = p["mesh"]
        g = groups.get(mesh)
        if g is None:
            mod = mods.get(p["module"], {})
            mats = {slot: C.asset_path(C.MATERIALS_PATH, mi) for slot, mi in sorted(mod.get("materials", {}).items())}
            g = groups[mesh] = {"mesh": mesh, "module": p["module"], "asset": C.asset_path(C.KIT_PATH, mesh),
                                "label": f"ITH_Dress_{scope}_{mesh}", "materials": mats, "slots": list(mod.get("slots", [])),
                                "instances": []}
        g["instances"].append({"location": list(p["location"]), "rotation": list(p["rotation"]),
                               "scale": list(p.get("scale", [1, 1, 1])),
                               "custom": [float(p.get(k, 0.0)) for k in CUSTOM_DATA]})
    return {"scope": scope, "upkeep": up, "lot_wear": lw,
            "groups": [groups[k] for k in sorted(groups)]}


def parse_args(argv):
    """['town', 'upkeep=0.3', 'wear=60', 'layers=a,b', 'skip=surface'] -> dict."""
    out = {"scope": "wren_street", "upkeep": None, "lot_wear": None, "layers": None, "skip": None, "clear": False}
    for a in argv:
        if a == "clear":
            out["clear"] = True
        elif a.startswith("upkeep="):
            out["upkeep"] = float(a.split("=", 1)[1])
        elif a.startswith("wear="):
            out["lot_wear"] = float(a.split("=", 1)[1])
        elif a.startswith("layers="):
            out["layers"] = [s for s in a.split("=", 1)[1].split(",") if s]
        elif a.startswith("skip="):
            out["skip"] = [s for s in a.split("=", 1)[1].split(",") if s]
        else:
            out["scope"] = a
    return out


# ---- editor ---------------------------------------------------------------------------
def _actor_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def clear_dressing(scope: str = None) -> int:
    """Destroy actors this script spawned (by tag). scope=None removes every scope."""
    want = TAG if scope is None else f"{TAG}:{scope}"
    n = 0
    for a in list(_actor_sub().get_all_level_actors()):
        tags = [str(t) for t in (a.get_editor_property("tags") or [])]
        if want in tags:
            a.destroy_actor()
            n += 1
    C.log(f"ith_dress_street: removed {n} dressing actors ({want})")
    return n


def _transform(inst):
    x, y, z = inst["location"]
    pitch, yaw, roll = inst["rotation"]
    sx, sy, sz = inst["scale"]
    return unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw),
                            unreal.Vector(sx, sy, sz))


def _add_hism(actor):
    """Add a HISM component to a spawned (empty) actor via SubobjectDataSubsystem (UE 5.1+)."""
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    handles = sds.k2_gather_subobject_data_for_instance(actor)
    params = unreal.AddNewSubobjectParams(parent_handle=handles[0],
                                          new_class=unreal.HierarchicalInstancedStaticMeshComponent,
                                          blueprint_context=None)
    handle, fail = sds.add_new_subobject(params)
    if not fail.is_empty():
        raise RuntimeError(f"add_new_subobject failed: {fail}")
    data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
    return unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)


def spawn_group(g: dict, scope: str):
    mesh = C.load_asset_or_none(g["asset"])
    if mesh is None:
        C.warn(f"{g['asset']} missing (run ith_import_kit.py) -- {len(g['instances'])} instances skipped")
        return None
    actor = _actor_sub().spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0))
    actor.set_actor_label(g["label"])
    actor.set_folder_path(f"{FOLDER}/{scope}")
    actor.set_editor_property("tags", [TAG, f"{TAG}:{scope}"])
    comp = _add_hism(actor)
    comp.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
    comp.set_static_mesh(mesh)
    for slot, mi_path in g["materials"].items():
        mi = C.load_asset_or_none(mi_path)
        if mi is None:
            C.warn(f"{g['mesh']}: {mi_path} missing, slot {slot} keeps the mesh default")
            continue
        comp.set_material_by_name(slot, mi)
    if hasattr(comp, "set_num_custom_data_floats"):
        comp.set_num_custom_data_floats(len(CUSTOM_DATA))
    else:
        comp.set_editor_property("num_custom_data_floats", len(CUSTOM_DATA))
    transforms = [_transform(i) for i in g["instances"]]
    comp.add_instances(transforms, False, True)   # world space
    for idx, inst in enumerate(g["instances"]):
        comp.set_custom_data(idx, inst["custom"], mark_render_state_dirty=False)
    comp.mark_render_state_dirty()
    return actor


def dress(scope="wren_street", upkeep=None, lot_wear=None, layers=None, skip=None):
    doc = read_placements(scope)
    plan = plan_spawn(doc, upkeep=upkeep, lot_wear=lot_wear, layers=layers, skip_layers=skip)
    clear_dressing(plan["scope"])
    n_inst, n_act = 0, 0
    with unreal.ScopedEditorTransaction(f"ITH dress {plan['scope']}"):
        for g in plan["groups"]:
            if spawn_group(g, plan["scope"]) is not None:
                n_act += 1
                n_inst += len(g["instances"])
    C.log(f"ith_dress_street: {plan['scope']} at upkeep {plan['upkeep']:.2f}, lot wear {plan['lot_wear']:.0f}: "
          f"{n_inst} instances in {n_act} HISM actors under {FOLDER}/{plan['scope']}")
    return plan


if __name__ == "__main__":
    args = parse_args(C.script_args())
    if unreal is None:
        plan = plan_spawn(read_placements(args["scope"]), upkeep=args["upkeep"], lot_wear=args["lot_wear"],
                          layers=args["layers"], skip_layers=args["skip"])
        for g in plan["groups"]:
            print(f"{g['mesh']:32s} {len(g['instances']):5d}")
    elif args["clear"]:
        clear_dressing(None)
    else:
        dress(args["scope"], args["upkeep"], args["lot_wear"], args["layers"], args["skip"])
