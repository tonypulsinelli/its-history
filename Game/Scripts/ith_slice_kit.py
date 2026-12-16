"""ith_slice_kit -- point the game at World art's buildings (card SLC-04, It's History,
a game by Apoth/TP).

Creates or updates /Game/ItsHistory/Slice/DA_ITH_BuildingKit (UIHBuildingKit) from
whatever BP_ITH_* building Blueprints exist under /Game/ItsHistory/World/Buildings:

  House      BP_ITH_House_*            (every match becomes a house variant)
  School     BP_ITH_School*
  TownHall   BP_ITH_TownHall*
  Cemetery   BP_ITH_Cemetery*
  Workplace  by the sim's workplace name, through Data/World/kit.json
             assembly.sim_kind_to_recipe (recipe 'storefront' -> BP_ITH_Storefront*)

A kind with no Blueprint yet keeps the slice's placeholder building, so this is safe
to re-run whenever World art adds one. DefaultGame.ini already names this asset.

Last line: ITH_SLICE_KIT=<houses>,<kinds>,<workplaces>
Run: runner run_script with Game/Scripts/ith_slice_kit.py.
"""
from __future__ import annotations

import json
import os

import unreal  # type: ignore

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
KIT_JSON = os.path.join(REPO, "Data", "World", "kit.json")

BUILDINGS_PATH = "/Game/ItsHistory/World/Buildings"
KIT_DIR = "/Game/ItsHistory/Slice"
KIT_NAME = "DA_ITH_BuildingKit"

# Recipe id (kit.json) -> Blueprint name prefix.
RECIPE_PREFIX = {
    "house": "BP_ITH_House",
    "school": "BP_ITH_School",
    "town_hall": "BP_ITH_TownHall",
    "cemetery": "BP_ITH_Cemetery",
    "storefront": "BP_ITH_Storefront",
    "diner": "BP_ITH_Diner",
    "workshop": "BP_ITH_Workshop",
}
KIND_ENUM = {
    "School": "SCHOOL",
    "TownHall": "TOWN_HALL",
    "Cemetery": "CEMETERY",
}


def log(msg):
    unreal.log("ITH_SLICE_KIT " + msg)


def blueprint_classes():
    """name -> generated class for every Blueprint in the buildings folder."""
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    out = {}
    for data in reg.get_assets_by_path(BUILDINGS_PATH, recursive=True):
        name = str(data.asset_name)
        if not name.startswith("BP_ITH_"):
            continue
        path = "%s.%s_C" % (str(data.package_name), name)
        cls = unreal.load_class(None, path)
        if cls is None:
            unreal.log_warning("ITH_SLICE_KIT could not load %s" % path)
            continue
        out[name] = cls
    return out


def pick(classes, recipe):
    prefix = RECIPE_PREFIX.get(recipe, "")
    names = sorted(n for n in classes if prefix and n.startswith(prefix))
    return [classes[n] for n in names]


def load_or_create_kit():
    path = "%s/%s" % (KIT_DIR, KIT_NAME)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    if not unreal.EditorAssetLibrary.does_directory_exist(KIT_DIR):
        unreal.EditorAssetLibrary.make_directory(KIT_DIR)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.IHBuildingKit)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(KIT_NAME, KIT_DIR, unreal.IHBuildingKit, factory)


def main():
    with open(KIT_JSON, "r", encoding="utf-8") as f:
        assembly = json.load(f)["assembly"]["sim_kind_to_recipe"]
    classes = blueprint_classes()
    log("found %d building blueprints: %s" % (len(classes), ", ".join(sorted(classes))))

    kit = load_or_create_kit()
    if kit is None:
        unreal.log_error("ITH_SLICE_KIT could not create %s/%s" % (KIT_DIR, KIT_NAME))
        print("ITH_SLICE_KIT=error")
        return 1

    houses = pick(classes, assembly["House"])
    kinds = {}
    for kind, enum_name in KIND_ENUM.items():
        found = pick(classes, assembly[kind])
        if found:
            kinds[getattr(unreal.IHBuildingKind, enum_name)] = found[0]
    if houses:
        kinds[unreal.IHBuildingKind.HOUSE] = houses[0]
    workplaces = {}
    for work_name, recipe in sorted(assembly["Workplace"].items()):
        found = pick(classes, recipe) or pick(classes, "storefront")
        if found:
            workplaces[work_name] = found[0]

    kit.set_editor_property("house_variants", houses)
    kit.set_editor_property("classes", kinds)
    kit.set_editor_property("workplaces_by_name", workplaces)
    unreal.EditorAssetLibrary.save_loaded_asset(kit, only_if_is_dirty=False)

    log("houses: %s" % [c.get_name() for c in houses])
    log("kinds: %s" % {str(k): v.get_name() for k, v in kinds.items()})
    log("workplaces: %s" % {k: v.get_name() for k, v in workplaces.items()})
    result = "ITH_SLICE_KIT=%d,%d,%d" % (len(houses), len(kinds), len(workplaces))
    unreal.log(result)
    print(result)
    return 0


main()
