"""ith_common -- shared paths and Data/*.json access for the It's History
Unreal Editor scripts (A game by Apoth/TP).

*** UNTESTED IN UE: written against the UE 5.4+ Python API in a cloud
*** container that cannot run Unreal. Read the log the first time you run it.

Import from the other ith_*.py scripts; works with or without `unreal`
(the pure helpers are unit-tested outside the editor with a stub module).

Repo location: $ITH_REPO_ROOT if set, otherwise three folders up from this
file (SourceArt/World/Editor/ -> repo root).
"""
from __future__ import annotations

import json
import os
import sys

try:  # inside the editor
    import unreal  # type: ignore
except ImportError:  # outside the editor (tests, linting)
    unreal = None

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

REPO_ROOT = os.path.abspath(os.environ.get("ITH_REPO_ROOT") or os.path.join(HERE, "..", "..", ".."))
WORLDART_DIR = os.path.join(REPO_ROOT, "SourceArt", "World")
DATA_DIR = os.path.join(REPO_ROOT, "Data", "World")
GENERATED_DIR = os.path.join(WORLDART_DIR, "Generated")
MESH_DIR = os.path.join(GENERATED_DIR, "Meshes")
LUT_DIR = os.path.join(GENERATED_DIR, "LUTs")

# Content-browser paths (long package paths, no asset name suffix).
CONTENT_ROOT = "/Game/ItsHistory/World"
KIT_PATH = CONTENT_ROOT + "/Kit"
MATERIALS_PATH = CONTENT_ROOT + "/Materials"
MASTERS_PATH = MATERIALS_PATH + "/Masters"     # hand-authored M_ITH_* masters live here
LUT_PATH = CONTENT_ROOT + "/LUTs"

# Material interface the masters are expected to expose (see Tools/README.md).
PARAM_BASE_COLOR = "BaseColor"      # vector, linear colour
PARAM_LAYER = "LayerIndex"          # scalar, see LAYER_INDEX
PARAM_WEAR = "Wear"                 # material scalar 0..1 (= Wear/100), engine contract
WEAR_CPD_INDEX = 0
LAYER_INDEX = {"siding": 0, "brick": 1, "stone": 2, "stucco": 3, "paint": 4, "metal": 5,
               # M_ITH_Ground's own layers (0 = lawn by default)
               "street_asphalt": 1, "street_sidewalk": 2}


def log(msg: str) -> None:
    if unreal is not None:
        unreal.log("[ITH] " + msg)
    else:
        print("[ITH] " + msg)


def warn(msg: str) -> None:
    if unreal is not None:
        unreal.log_warning("[ITH] " + msg)
    else:
        print("[ITH] WARNING: " + msg)


def load_data(name: str) -> dict:
    """Read Data/World/<name>(.json)."""
    if not name.endswith(".json"):
        name += ".json"
    with open(os.path.join(DATA_DIR, name), "r", encoding="utf-8") as f:
        data = json.load(f)
    # kit.json splits its modules across "module_files" (see kitgen.merge_module_files)
    for fname in data.get("module_files", []):
        with open(os.path.join(DATA_DIR, fname), "r", encoding="utf-8") as f:
            extra = json.load(f)
        data["modules"] = data["modules"] + extra.get("modules", [])
        for slot, spec in extra.get("material_slots", {}).items():
            data.setdefault("material_slots", {}).setdefault(slot, spec)
    return data


def srgb_hex_to_linear(hexstr: str):
    """'#RRGGBB' (sRGB) -> (r, g, b) linear floats, what material params expect."""
    h = hexstr.lstrip("#")
    out = []
    for i in range(3):
        c = int(h[2 * i:2 * i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return tuple(out)


def linear_color(hexstr: str):
    r, g, b = srgb_hex_to_linear(hexstr)
    return unreal.LinearColor(r, g, b, 1.0)


def asset_path(package_path: str, name: str) -> str:
    return f"{package_path}/{name}"


def object_path(package_path: str, name: str) -> str:
    return f"{package_path}/{name}.{name}"


def master_path(master_name: str) -> str:
    return asset_path(MASTERS_PATH, master_name)


def slot_mi_name(slot: str) -> str:
    return f"MI_ITH_{slot}"


def wear_from_condition(condition: float) -> float:
    """Sim condition (0..100, 100 = pristine) -> Wear (0..100); materials get Wear/100."""
    c = max(0.0, min(100.0, float(condition)))
    return 100.0 - c


def wear_stage(wear: float, stages=None) -> dict:
    """Stage dict for a Wear value.

    Stage ranges are [wear_min, wear_max) (the last stage also includes its
    wear_max, 100): a value exactly on a boundary belongs to the HIGHER stage,
    the rule of Build's ihb::wearStage (Libs/Build/Private/Plan.cpp), so Wear
    80 is a ruin. (Sim Building::stage() keeps condition 20.0 exactly in
    Derelict; only exact edges differ.)
    """
    stages = stages or load_data("wear_stages")["stages"]
    w = max(0.0, min(100.0, float(wear)))
    for i, s in enumerate(stages):
        if s["wear_min"] <= w < s["wear_max"] or (i == len(stages) - 1 and w == s["wear_max"]):
            return s
    raise ValueError(f"no wear stage for {wear}")


# ---- editor-only helpers ---------------------------------------------------
def asset_tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


def ensure_directory(package_path: str) -> None:
    if not unreal.EditorAssetLibrary.does_directory_exist(package_path):
        unreal.EditorAssetLibrary.make_directory(package_path)


def load_asset_or_none(path: str):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    return None


def run_import_tasks(tasks) -> None:
    asset_tools().import_asset_tasks(tasks)


def make_import_task(filename: str, destination_path: str, destination_name: str, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", filename)
    task.set_editor_property("destination_path", destination_path)
    task.set_editor_property("destination_name", destination_name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    if options is not None:
        task.set_editor_property("options", options)
    return task


def script_args(argv=None):
    """Arguments after the script path. Works for `py "script.py" a b` in the
    Output Log and for -run=pythonscript -script="script.py a b"."""
    argv = list(sys.argv if argv is None else argv)
    if argv and argv[0].endswith(".py"):
        argv = argv[1:]
    return argv
