"""ith_anim_common -- shared helpers for the Animation studio's Unreal Editor
scripts (It's History, a game by Apoth/TP).

*** UNTESTED IN UE until the PC runner logs a pass (see SourceArt/Animation/README.md).

Works with or without `unreal` so the pure parts are unit-tested outside the
editor. Repo root: $ITH_REPO_ROOT, else three folders up from this file.
"""
from __future__ import annotations

import json
import os

try:  # inside the editor
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.environ.get("ITH_REPO_ROOT") or os.path.join(HERE, "..", "..", ".."))
DATA_DIR = os.path.join(REPO_ROOT, "Data", "Animation")
SAVED_DIR = os.path.join(REPO_ROOT, "Game", "Saved", "ITH", "Animation")

CONTENT_ROOT = "/Game/ItsHistory/Animation"
RETARGET_ROOT = CONTENT_ROOT + "/Retargeted"

_problems = []


def log(msg: str) -> None:
    if unreal is not None:
        unreal.log("[ITH-ANM] " + msg)
    else:
        print("[ITH-ANM] " + msg)


def warn(msg: str) -> None:
    _problems.append(msg)
    if unreal is not None:
        unreal.log_warning("[ITH-ANM] " + msg)
    else:
        print("[ITH-ANM] WARNING: " + msg)


def problems():
    return list(_problems)


def reset_problems():
    del _problems[:]


def load_manifest(path=None):
    path = path or os.path.join(HERE, "retarget_manifest.json")
    with open(path, "r", encoding="utf-8") as f:
        doc = json.load(f)
    return doc


def validate_manifest(doc):
    """Pure check, returns a list of problems (empty = fine)."""
    out = []
    jobs = doc.get("jobs")
    if not isinstance(jobs, list) or not jobs:
        return ["manifest has no jobs"]
    seen = set()
    for i, j in enumerate(jobs):
        name = j.get("name") or "#%d" % i
        if name in seen:
            out.append("duplicate job name %s" % name)
        seen.add(name)
        for key in ("source", "retargeter", "source_ids", "dest"):
            if key not in j:
                out.append("%s: missing %s" % (name, key))
        if j.get("source_ids") and not set(j["source_ids"]) <= {"gasp", "mh_template", "mixamo", "ual", "style100", "cmu"}:
            out.append("%s: unknown source id in %s" % (name, j["source_ids"]))
        if j.get("enabled") and not j.get("target_mesh"):
            out.append("%s: enabled but target_mesh is empty (name the MetaHuman body mesh)" % name)
        dest = j.get("dest", "")
        if not dest.startswith(RETARGET_ROOT + "/"):
            out.append("%s: dest must be under %s (Animation studio's own folder)" % (name, RETARGET_ROOT))
    return out


def out_dirs():
    """Game/Saved/ITH/Animation, plus <ITH_RUNNER_OUT>/Animation when the PC
    runner sets ITH_RUNNER_OUT (a folder Claude can read back)."""
    dirs = [SAVED_DIR]
    extra = os.environ.get("ITH_RUNNER_OUT")
    if extra:
        dirs.append(os.path.join(extra, "Animation"))
    return dirs


def write_report(name: str, doc) -> str:
    paths = []
    for d in out_dirs():
        try:
            os.makedirs(d, exist_ok=True)
            path = os.path.join(d, name)
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                json.dump(doc, f, indent=2, sort_keys=True, default=str)
                f.write("\n")
            paths.append(path)
        except OSError as exc:
            warn("write %s in %s: %s" % (name, d, exc))
    return paths[0] if paths else "<not written>"


# ---- Asset registry (editor only) -------------------------------------------

def registry():
    return unreal.AssetRegistryHelpers.get_asset_registry()


def scan(paths=("/Game",)):
    """Commandlets start with an empty registry: scan before querying."""
    try:
        registry().scan_paths_synchronous(list(paths), True)
    except Exception as exc:  # noqa: BLE001 -- the editor API raises plain Exception
        warn("scan %s: %s" % (paths, exc))


def class_path(module: str, name: str):
    return unreal.TopLevelAssetPath(module, name)


def assets_of(module: str, cls: str, roots=("/Game",)):
    flt = unreal.ARFilter(
        class_paths=[class_path(module, cls)],
        package_paths=list(roots),
        recursive_paths=True,
        recursive_classes=True,
    )
    return list(registry().get_assets(flt))


def find_by_name(module: str, cls: str, name: str, roots=("/Game",)):
    """First asset of that class whose asset name matches; None if missing."""
    hits = [a for a in assets_of(module, cls, roots) if str(a.asset_name) == name]
    hits.sort(key=lambda a: str(a.package_name))
    if len(hits) > 1:
        warn("%d assets named %s; using %s" % (len(hits), name, hits[0].package_name))
    return hits[0] if hits else None


def tag(asset_data, key: str) -> str:
    try:
        v = asset_data.get_tag_value(key)
        return str(v) if v is not None else ""
    except Exception:  # noqa: BLE001
        return ""
