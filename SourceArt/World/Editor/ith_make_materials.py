"""ith_make_materials -- create the It's History material instances from
Data/World/kit.json + art_tokens.json (A game by Apoth/TP).

*** UNTESTED IN UE: written against the UE 5.4+ Python API in a cloud
*** container that cannot run Unreal. Check the Output Log on first run.

Run from the editor Output Log (Python mode):
    py "<repo>/SourceArt/World/Editor/ith_make_materials.py"
or headless:
    UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript
        -script="<repo>/SourceArt/World/Editor/ith_make_materials.py"

What it makes (in /Game/ItsHistory/World/Materials):
  * MI_ITH_<Slot> for every kit material slot (Wall, Trim, Roof, Glass, Metal,
    Ground, Sign, and the build-and-buy slots Floor, Wood, Fabric, Foliage,
    Water, Decal from kit_build.json, and the interior slot Plaster from
    kit_interior.json), parented to the slot's master from kit.json. These are the
    defaults ith_import_kit.py assigns.
  * MI_ITH_<Slot>_<Group>_<Colour> palette variants (e.g.
    MI_ITH_Wall_Siding_Cream, MI_ITH_Roof_Roof_Slate), one per relevant
    art_tokens colour, so builders can pick a seeded colour without dynamic
    instances.
  * Named presets with scalar parameters (SLOT_PRESETS, WLD-09): the foliage
    instances MI_ITH_Foliage_<Maple|Oak|Birch|Deciduous|Conifer|Hedge|Ivy>
    (Evergreen, LeafHue, LeafHueVariation on M_ITH_Foliage).

Masters are hand-authored (lead's spec) and looked up at
/Game/ItsHistory/World/Materials/Masters/<M_ITH_*>. A missing master is
reported and its instances are skipped -- re-run after authoring it.
Parameters set: vector 'BaseColor' (linear) and scalar 'LayerIndex' (see
ith_common.LAYER_INDEX). A parameter the master doesn't expose is logged,
not fatal. Re-running updates existing instances in place.
"""
from __future__ import annotations

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ith_common as C  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:
    unreal = None

# Slot -> (default palette colour, list of palette groups/keys for variants, layer per group)
SLOT_DEFAULTS = {
    "Wall": ("siding", "cream"),
    "Trim": ("trim", "white"),
    "Roof": ("roof", "slate"),
    "Glass": ("glass", "day"),
    "Metal": ("accent_80s", "chrome"),
    "Ground": ("ground", "grass"),
    "Sign": ("accent_80s", "awning_red"),
    # build-and-buy slots (Data/World/kit_build.json, BLD-04)
    "Floor": ("masonry", "concrete"),
    "Wood": ("wood", "fresh"),
    "Fabric": ("siding", "sage"),
    "Foliage": ("foliage", "summer"),
    "Water": ("glass", "day"),
    "Decal": ("decay", "soot"),
    # interior slot (Data/World/kit_interior.json, WLD-08): painted drywall / plaster walls and ceilings
    "Plaster": ("trim", "white"),
}
# (group, [keys or None for all], layer name or None)
SLOT_VARIANTS = {
    "Wall": [("siding", None, "siding"), ("masonry", ["brick", "brick_dark"], "brick"),
             ("masonry", ["stone", "concrete"], "stone"), ("wood", ["fresh", "weathered"], "siding"),
             ("cemetery", ["headstone", "headstone_new"], "stone")],
    "Trim": [("trim", None, "paint"), ("wood", ["fence_white", "fresh"], "paint")],
    "Roof": [("roof", None, None)],
    "Glass": [("glass", None, None)],
    "Metal": [("accent_80s", ["chrome", "diner_teal", "awning_red"], "metal"), ("cemetery", ["iron"], "metal")],
    "Ground": [("ground", None, None), ("street", ["asphalt", "asphalt_new"], "street_asphalt"),
               ("street", ["sidewalk", "curb"], "street_sidewalk"), ("street", ["line_paint"], None)],
    "Sign": [("accent_80s", None, None)],
    "Floor": [("masonry", ["concrete", "stone", "brick"], "stone"), ("street", ["sidewalk", "asphalt"], "stone")],
    "Wood": [("wood", None, "siding"), ("foliage", ["bark", "bark_birch"], "siding")],   # bark: street/yard trees
    "Fabric": [("siding", None, "paint"), ("trim", ["navy", "oxblood", "forest"], "paint")],
    # Foliage colours come from the season (M_ITH_Foliage reads MPC_ITH_World.Season), so there are no
    # per-season palette variants: one instance per plant type, see FOLIAGE_PRESETS.
    "Plaster": [("siding", None, "paint"), ("trim", ["white"], "paint")],
}

# WLD-09: M_ITH_Foliage presets. name -> (palette group, key = summer BaseColor, scalar params).
# LeafHue = where the autumn gradient sits (0 yellow .. 0.5 orange .. 1 red), LeafHueVariation = per-clump
# spread around it, Evergreen = 1 keeps the leaves all year (darker, greyer in winter).
FOLIAGE_PRESETS = {
    "MI_ITH_Foliage_Deciduous": ("foliage", "summer", {"Evergreen": 0.0, "LeafHue": 0.5, "LeafHueVariation": 0.6}),
    "MI_ITH_Foliage_Maple": ("foliage", "summer", {"Evergreen": 0.0, "LeafHue": 0.75, "LeafHueVariation": 0.6}),
    "MI_ITH_Foliage_Oak": ("foliage", "oak", {"Evergreen": 0.0, "LeafHue": 0.45, "LeafHueVariation": 0.35}),
    "MI_ITH_Foliage_Birch": ("foliage", "birch", {"Evergreen": 0.0, "LeafHue": 0.05, "LeafHueVariation": 0.25}),
    "MI_ITH_Foliage_Conifer": ("foliage", "conifer", {"Evergreen": 1.0}),
    "MI_ITH_Foliage_Hedge": ("foliage", "hedge", {"Evergreen": 1.0}),
    "MI_ITH_Foliage_Ivy": ("foliage", "ivy", {"Evergreen": 1.0}),
}
SLOT_PRESETS = {"Foliage": FOLIAGE_PRESETS}


def pascal(s: str) -> str:
    return "".join(p.capitalize() for p in s.split("_"))


def plan_instances(kit: dict, tokens: dict):
    """Pure planning step (unit-testable): list of dicts describing each MI."""
    pal = tokens["palette"]
    slots = kit["material_slots"]
    plans = []
    for slot, info in slots.items():
        master = info["master"]
        layer_default = (info.get("layer") or "").split("|")[0] or None
        grp, key = SLOT_DEFAULTS.get(slot, (None, None))
        colour = pal.get(grp, {}).get(key) if grp else None
        plans.append({"name": C.slot_mi_name(slot), "slot": slot, "master": master,
                      "color": colour, "layer": layer_default})
        for (group, keys, layer) in SLOT_VARIANTS.get(slot, []):
            colours = pal.get(group, {})
            for k in (keys or list(colours.keys())):
                if k not in colours:
                    continue
                plans.append({"name": f"MI_ITH_{slot}_{pascal(group)}_{pascal(k)}", "slot": slot,
                              "master": master, "color": colours[k], "layer": layer or layer_default})
        for name, (group, key, scalars) in SLOT_PRESETS.get(slot, {}).items():
            plans.append({"name": name, "slot": slot, "master": master, "color": pal.get(group, {}).get(key),
                          "layer": layer_default, "scalars": dict(scalars)})
    return plans


def _create_or_load_mi(name: str):
    path = C.asset_path(C.MATERIALS_PATH, name)
    existing = C.load_asset_or_none(path)
    if existing is not None:
        return existing
    factory = unreal.MaterialInstanceConstantFactoryNew()
    return C.asset_tools().create_asset(name, C.MATERIALS_PATH, unreal.MaterialInstanceConstant, factory)


def make_materials(save: bool = True):
    kit = C.load_data("kit")
    tokens = C.load_data("art_tokens")
    C.ensure_directory(C.MATERIALS_PATH)
    mel = unreal.MaterialEditingLibrary
    masters = {}
    made, skipped = [], []
    warned = set()
    for plan in plan_instances(kit, tokens):
        mname = plan["master"]
        if mname not in masters:
            masters[mname] = C.load_asset_or_none(C.master_path(mname))
            if masters[mname] is None:
                C.warn(f"master {C.master_path(mname)} not found -- skipping its instances "
                       f"(author it from the master spec, then re-run)")
        parent = masters[mname]
        if parent is None:
            skipped.append(plan["name"])
            continue
        mi = _create_or_load_mi(plan["name"])
        if mi is None:
            C.warn(f"could not create {plan['name']}")
            skipped.append(plan["name"])
            continue
        mel.set_material_instance_parent(mi, parent)
        # Judge success by the parent's parameter list, not the setter's return
        # value (which varies by engine version).
        vec_names = {str(n) for n in (mel.get_vector_parameter_names(parent) or [])}
        sca_names = {str(n) for n in (mel.get_scalar_parameter_names(parent) or [])}
        if plan["color"]:
            if C.PARAM_BASE_COLOR in vec_names:
                mel.set_material_instance_vector_parameter_value(mi, C.PARAM_BASE_COLOR, C.linear_color(plan["color"]))
            elif mname not in warned:
                warned.add(mname)
                C.warn(f"{mname} exposes no vector param '{C.PARAM_BASE_COLOR}' (vectors: {sorted(vec_names)}, scalars: {sorted(sca_names)})")
        if plan["layer"] in C.LAYER_INDEX and C.PARAM_LAYER in sca_names:
            mel.set_material_instance_scalar_parameter_value(mi, C.PARAM_LAYER, float(C.LAYER_INDEX[plan["layer"]]))
        for pname, val in sorted(plan.get("scalars", {}).items()):
            if pname in sca_names:
                mel.set_material_instance_scalar_parameter_value(mi, pname, float(val))
            else:
                C.warn(f"{plan['name']}: {mname} exposes no scalar '{pname}'")
        mel.update_material_instance(mi)
        if save:
            unreal.EditorAssetLibrary.save_loaded_asset(mi)
        made.append(plan["name"])
    C.log(f"ith_make_materials: {len(made)} instances made/updated, {len(skipped)} skipped (missing masters)")
    return made, skipped


if __name__ == "__main__":
    if unreal is None:
        for p in plan_instances(C.load_data("kit"), C.load_data("art_tokens")):
            print(p)
    else:
        make_materials()
