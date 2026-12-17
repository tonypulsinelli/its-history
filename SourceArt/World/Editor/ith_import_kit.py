"""ith_import_kit -- import the kitgen placeholder meshes into Unreal
(A game by Apoth/TP).

*** UNTESTED IN UE: written against the UE 5.4+ Python API in a cloud
*** container that cannot run Unreal. Check the Output Log on first run.

Prerequisites
  1. python3 SourceArt/World/Tools/kitgen.py   (writes SourceArt/World/Generated/Meshes/*.glb)
  2. (recommended) ith_make_materials.py so MI_ITH_<Slot> exist.

Run from the editor Output Log (Python mode):
    py "<repo>/SourceArt/World/Editor/ith_import_kit.py"            # all meshes
    py "<repo>/SourceArt/World/Editor/ith_import_kit.py" SM_Chimney # some meshes
or headless:
    UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript
        -script="<repo>/SourceArt/World/Editor/ith_import_kit.py"

What it does
  * imports every .glb listed in kit_manifest.json into
    /Game/ItsHistory/World/Kit/<name> (replacing existing assets, so the
    hand-made Nanite meshes can later be swapped in under the same names);
  * glTF is metres/Y-up/right-handed; UE's glTF importer (Interchange in 5.4)
    converts to cm/Z-up/left-handed, giving back the kit.json pivot
    (bottom-left-back) and +X facade. If a mesh comes in 100x too small/large
    or mirrored, check the Interchange glTF pipeline settings, not kitgen;
  * assigns MI_ITH_<Slot> to every material slot by slot name (the glTF
    material names are the kit slot names), or the module's kit 'materials'
    override for that slot (WLD-09: tree bark/species foliage, evergreen
    hedge), so a tree spawned as a plain mesh already has the right look;
    importer-created materials are left in place but unused -- delete them if you like;
  * enables Nanite (ENABLE_NANITE). Nanite only supports opaque/masked
    materials: M_ITH_Glass must be Opaque or Masked (the miniature look uses
    opaque glossy glass anyway), otherwise set ENABLE_NANITE = False.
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

ENABLE_NANITE = True


def read_manifest():
    path = os.path.join(C.MESH_DIR, "kit_manifest.json")
    if not os.path.exists(path):
        raise RuntimeError(f"{path} missing -- run python3 SourceArt/World/Tools/kitgen.py first")
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)["meshes"]


def _slot_names(sm):
    return [str(m.get_editor_property("material_slot_name")) for m in sm.get_editor_property("static_materials")]


def slot_material_name(slot: str, overrides=None) -> str:
    """MI for a mesh slot: the module's kit 'materials' override (e.g. trees: bark and species foliage,
    the hedge: evergreen foliage), else MI_ITH_<Slot>."""
    base = slot.split("_")[0]   # kit slot names have no '_'; strip any suffix an importer may add
    return (overrides or {}).get(base) or C.slot_mi_name(base)


def module_material_overrides() -> dict:
    """module id -> {slot: MI name} from the merged kit ('materials' key, optional)."""
    try:
        return {m["id"]: dict(m.get("materials", {})) for m in C.load_data("kit")["modules"]}
    except (OSError, KeyError, ValueError):
        return {}


def assign_slot_materials(sm, overrides=None) -> int:
    """Put MI_ITH_<Slot> (or the module's override) on every slot whose name matches a kit slot."""
    mats = list(sm.get_editor_property("static_materials"))
    changed = 0
    for i, sm_mat in enumerate(mats):
        slot = str(sm_mat.get_editor_property("material_slot_name"))
        name = slot_material_name(slot, overrides)
        mi = C.load_asset_or_none(C.asset_path(C.MATERIALS_PATH, name))
        if mi is None and name != C.slot_mi_name(slot.split("_")[0]):
            C.warn(f"{sm.get_name()}: override {name} missing for slot '{slot}', using the slot default")
            mi = C.load_asset_or_none(C.asset_path(C.MATERIALS_PATH, C.slot_mi_name(slot.split("_")[0])))
        if mi is None:
            C.warn(f"{sm.get_name()}: no {name} for slot '{slot}' (run ith_make_materials.py)")
            continue
        sm.set_material(i, mi)
        changed += 1
    return changed


def enable_nanite(sm) -> None:
    sub = None
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    except Exception:  # pragma: no cover - older API
        sub = None
    settings = sm.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", True)
    if sub is not None and hasattr(sub, "set_nanite_settings"):
        sub.set_nanite_settings(sm, settings, apply_changes=True)
    else:
        sm.set_editor_property("nanite_settings", settings)



def _adopt_scene_import(task, wanted_path: str, name: str):
    """Interchange imports a .glb as a scene: the mesh lands at
    Kit/<Name>/StaticMeshes/<Name> with its glTF materials in Kit/<Name>/Materials
    (seen on UE 5.8, 16 Dec). Move the StaticMesh to Kit/<Name>."""
    for obj_path in list(task.get_editor_property("imported_object_paths") or []):
        obj_path = str(obj_path)
        asset = unreal.EditorAssetLibrary.load_asset(obj_path)
        if isinstance(asset, unreal.StaticMesh):
            src = obj_path.split(".")[0]
            if src != wanted_path and unreal.EditorAssetLibrary.rename_asset(src, wanted_path):
                C.log(f"moved {src} -> {wanted_path}")
                return C.load_asset_or_none(wanted_path)
            return asset
    return None


def _drop_scene_folder(name: str) -> None:
    """Remove Kit/<Name>/ (leftover glTF materials and redirectors) once the mesh
    lives at Kit/<Name> and uses our material instances."""
    folder = f"{C.KIT_PATH}/{name}"
    if unreal.EditorAssetLibrary.does_directory_exist(folder):
        if not unreal.EditorAssetLibrary.delete_directory(folder):
            C.warn(f"could not delete {folder}")


def import_kit(names=None, save: bool = True):
    entries = read_manifest()
    if names:
        wanted = set(names)
        entries = [e for e in entries if e["name"] in wanted or e["module"] in wanted]
    C.ensure_directory(C.KIT_PATH)
    overrides = module_material_overrides()
    tasks = []
    for e in entries:
        glb = os.path.join(C.MESH_DIR, e["file"])
        if not os.path.exists(glb):
            C.warn(f"missing {glb}")
            continue
        tasks.append((e, C.make_import_task(glb, C.KIT_PATH, e["name"])))
    C.log(f"importing {len(tasks)} meshes into {C.KIT_PATH}")
    C.run_import_tasks([t for _, t in tasks])
    done = []
    for e, task in tasks:
        path = C.asset_path(C.KIT_PATH, e["name"])
        sm = C.load_asset_or_none(path)
        if sm is None or not isinstance(sm, unreal.StaticMesh):
            sm = _adopt_scene_import(task, path, e["name"])
        if sm is None or not isinstance(sm, unreal.StaticMesh):
            # Interchange can name the asset after the glTF mesh/node; both are e['name'].
            C.warn(f"{path} not found after import (imported: {list(task.get_editor_property('imported_object_paths'))})")
            continue
        got = set(_slot_names(sm))
        if not set(e["slots"]).issubset({s.split("_")[0] for s in got}):
            C.warn(f"{e['name']}: slots {sorted(got)} != expected {e['slots']}")
        assigned = assign_slot_materials(sm, overrides.get(e["module"]))
        if ENABLE_NANITE:
            enable_nanite(sm)
        if save:
            unreal.EditorAssetLibrary.save_loaded_asset(sm)
        if assigned >= len(_slot_names(sm)):
            _drop_scene_folder(e["name"])  # only once no slot still uses an imported glTF material
        else:
            C.warn(f"{e['name']}: {assigned}/{len(_slot_names(sm))} slots assigned; kept Kit/{e['name']}/ materials")
        done.append(e["name"])
    C.log(f"ith_import_kit: {len(done)}/{len(tasks)} meshes imported and set up")
    return done


if __name__ == "__main__":
    if unreal is None:
        print("ith_import_kit must run inside Unreal Editor; manifest has",
              len(read_manifest()), "meshes")
    else:
        import_kit(C.script_args() or None)
