"""ith_town_terrain -- build the Marrow Falls valley Landscape (Town studio, TWN-05).

A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it only replaces its own level and actor):
  1. Writes SourceArt/Town/Generated/marrow_falls.r16 (+ .json) with towngen.py,
     unless the existing one was made from the same plan (planHash).
  2. Opens /Game/ItsHistory/Town/Levels/L_Town_Terrain, creating it if missing.
     Town owns this level; Slice streams it under its own map (two studios never
     edit one .umap). Z 0 is Wren Street, so Slice's hand-built street sits on it.
  3. Builds the landscape with UIHTownEditorLibrary.BuildTownLandscape (C++,
     ItsHistoryTown): 2017 x 2017 vertices, 100 cm apart, label ITH_Town_Landscape,
     material = World art's ground instance if it exists (else engine default).
  4. Saves the level.

Prints, last:  ITH_TOWN_TERRAIN_LEVEL=/Game/ItsHistory/Town/Levels/L_Town_Terrain
Run: Game/Scripts/ith_town_terrain.py through the runner (run_script).
"""
from __future__ import annotations

import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOWN = os.path.abspath(os.path.join(HERE, ".."))
REPO = os.path.abspath(os.path.join(TOWN, "..", ".."))
sys.path.insert(0, os.path.join(TOWN, "Tools"))

import towngen  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

LEVEL = "/Game/ItsHistory/Town/Levels/L_Town_Terrain"
LABEL = "ITH_Town_Landscape"
GENERATED = os.path.join(TOWN, "Generated")
HEIGHTMAP = os.path.join(GENERATED, "marrow_falls.r16")
GROUND_MATERIAL_DIR = "/Game/ItsHistory/World/Materials"


def log(msg):
    (unreal.log if unreal else print)("[ith_town_terrain] " + msg)


def ensure_heightmap():
    meta_path = os.path.splitext(HEIGHTMAP)[0] + ".json"
    if os.path.exists(HEIGHTMAP) and os.path.exists(meta_path):
        with open(meta_path, encoding="utf-8") as f:
            meta = json.load(f)
        if meta.get("planHash") == towngen.plan_hash():
            log("heightmap up to date")
            return meta
    os.makedirs(GENERATED, exist_ok=True)
    log("writing heightmap (about a minute)")
    return towngen.write_heightmap(towngen.generate(), HEIGHTMAP)


def ground_material():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    found = reg.get_assets_by_path(GROUND_MATERIAL_DIR, recursive=True)
    names = sorted(str(a.asset_name) for a in found if str(a.asset_name).startswith("MI_ITH_Ground"))
    for pick in [n for n in names if "Grass" in n] + names:
        mat = unreal.load_asset(GROUND_MATERIAL_DIR + "/" + pick)
        if mat is None:
            for a in found:
                if str(a.asset_name) == pick:
                    mat = unreal.load_asset(str(a.package_name))
                    break
        if mat:
            log("ground material " + pick)
            return mat
    log("no MI_ITH_Ground* yet; engine default material")
    return None


def open_level():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL):
        les.load_level(LEVEL)
    else:
        les.new_level(LEVEL)
    return les


def main():
    meta = ensure_heightmap()
    les = open_level()
    loc = meta["landscapeLocation_cm"]
    scale = meta["landscapeScale"]
    land = unreal.IHTownEditorLibrary.build_town_landscape(
        HEIGHTMAP, int(meta["size"]), unreal.Vector(*loc), unreal.Vector(*scale), ground_material(), LABEL)
    if not land:
        raise RuntimeError("BuildTownLandscape failed; see LogIHTownEditor")
    les.save_current_level()
    out = os.environ.get("ITH_RUNNER_OUT")
    if out:
        dest = os.path.join(out, "Town")
        os.makedirs(dest, exist_ok=True)
        shutil.copy(os.path.splitext(HEIGHTMAP)[0] + ".json", os.path.join(dest, "terrain.json"))
    print(f"ITH_TOWN_TERRAIN_LEVEL={LEVEL}")


if __name__ == "__main__" and unreal:
    main()
