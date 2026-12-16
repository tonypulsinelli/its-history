"""ith_town_terrain -- build the Marrow Falls valley Landscape (Town studio, TWN-05).

A game by Apoth/TP. Proven on Tony's PC (UE 5.8.4) through the runner, 16 Dec 2026.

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
    reg.scan_paths_synchronous([GROUND_MATERIAL_DIR], True)  # headless runs may not have scanned yet
    found = [a for a in reg.get_assets_by_path(GROUND_MATERIAL_DIR, recursive=True)
             if str(a.asset_name).startswith("MI_ITH_Ground")]
    found.sort(key=lambda a: ("Grass" not in str(a.asset_name), str(a.asset_name)))
    for a in found:
        mat = unreal.load_asset(str(a.package_name))
        if mat:
            log("ground material " + str(a.asset_name))
            return mat
    log("no MI_ITH_Ground* yet; engine default material")
    return None


def open_level():
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    # Never switch away from someone's unsaved map in an interactive editor.
    dirty = [str(p.get_name()) for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()]
    dirty = [d for d in dirty if not d.endswith("L_Town_Terrain")]
    if dirty:
        raise RuntimeError("unsaved maps open (%s); save or discard them, then re-run" % ", ".join(dirty))
    # A plain level (no World Partition): Slice streams it as a sublevel, or wraps it
    # in a Level Instance if its map is partitioned.
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL):
        ok = les.load_level(LEVEL)
    else:
        ok = les.new_level(LEVEL)
    if not ok:
        raise RuntimeError("could not open or create " + LEVEL)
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
