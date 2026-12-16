"""ith_anim_migrate -- bring Epic's Game Animation Sample (GASP) clips, Motion
Matching data and MetaHuman retargeters into the It's History project, under
/Game/ItsHistory/Animation/GASP only.

It's History, a game by Apoth/TP. Animation studio.
*** UNTESTED IN UE until the PC runner logs a pass.

Why two phases: GASP assets reference each other by path (/Game/Characters/...).
Copying files into another folder breaks those references, so we first move
them inside a throwaway GASP project (Unreal rewrites every reference), then
copy the moved files into ItsHistory. The phase is picked by which project the
editor has open.

Phase 1, "prepare" -- run inside the GASP project (a fresh copy made only for
this; it is changed):
    UnrealEditor-Cmd.exe <GASP>\\<Name>.uproject -run=pythonscript
        -script="<repo>\\SourceArt\\Animation\\Editor\\ith_anim_migrate.py"
  Picks the roots (clips and Pose Search data under the UEFN mannequin, the
  Chooser tables that pick databases, every IK Retargeter and IK Rig), adds
  everything under /Game they hard-depend on, and moves the lot to
  /Game/ItsHistory/Animation/GASP/<old path>. Saves. Writes migrate_prepare.json.

Phase 2, "copy" -- run inside ItsHistory (runner: run_script ith_anim_migrate):
  Copies <GASP>/Content/ItsHistory/Animation/GASP to
  Game/Content/ItsHistory/Animation/GASP, then rescans. Never writes anywhere
  else. Refuses to overwrite unless ITH_ANM_OVERWRITE=1 in a commandlet run.
  Refuses to copy until ItsHistory.uproject enables every plugin GASP's assets
  need (Chooser, PoseSearch, MotionWarping, AnimationWarping, IKRig, plus any
  GASP enables); the report lists the missing ones. Writes migrate_copy.json.

Where the GASP project is: $ITH_GASP_PROJECT (folder holding the .uproject),
else the first line of <ITH_RUNNER_OUT>/Animation/gasp_project.txt, else
Game/Saved/ITH/Animation/gasp_project.txt. Both projects must be on the same
engine version (5.8).

Licence: GASP is free on Fab (Standard License, "Allows usage with AI: No").
It may ship in the game. Never feed its clips to AI generation or training.
"""
from __future__ import annotations

import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:  # run directly with -script=, not through a runner entry
    sys.path.insert(0, HERE)

import ith_anim_common as C  # noqa: E402

unreal = C.unreal

DEST_ROOT = C.CONTENT_ROOT + "/GASP"           # /Game/ItsHistory/Animation/GASP
DEST_REL = os.path.join("ItsHistory", "Animation", "GASP")

# Phase 1 roots: (folder, class module, class name). Folders are GASP's own layout.
ROOT_RULES = [
    ("/Game/Characters/UEFN_Mannequin/Animations", "/Script/Engine", "AnimSequence"),
    ("/Game/Characters/UEFN_Mannequin/Animations", "/Script/Engine", "AnimMontage"),
    ("/Game/Characters/UEFN_Mannequin/Animations", "/Script/Engine", "BlendSpace"),
    ("/Game", "/Script/PoseSearch", "PoseSearchDatabase"),
    ("/Game", "/Script/PoseSearch", "PoseSearchSchema"),
    ("/Game", "/Script/Chooser", "ChooserTable"),
    ("/Game", "/Script/IKRig", "IKRetargeter"),
    ("/Game", "/Script/IKRig", "IKRigDefinition"),
]

MAX_PACKAGES = 6000  # GASP has ~1,000 clips; far more means the closure pulled in the whole sample


# ---- Pure helpers (unit-tested offline) --------------------------------------

def dest_path_for(package_name: str) -> str:
    """/Game/Characters/X/AS_Walk -> /Game/ItsHistory/Animation/GASP/Characters/X/AS_Walk."""
    if not package_name.startswith("/Game/"):
        raise ValueError("not a /Game package: " + package_name)
    return DEST_ROOT + package_name[len("/Game"):]


def closure(roots, deps_of, limit=MAX_PACKAGES):
    """Every /Game package reachable from `roots` through `deps_of(pkg)`.
    Engine, plugin and script packages are left where they are. Already-moved
    packages (under DEST_ROOT) are skipped. Sorted, deterministic.
    Returns (packages, truncated)."""
    seen = set()
    todo = sorted(set(r for r in roots if _movable(r)))
    while todo:
        p = todo.pop()
        if p in seen:
            continue
        seen.add(p)
        if len(seen) > limit:
            return sorted(seen), True
        for d in sorted(set(deps_of(p) or [])):
            if _movable(d) and d not in seen:
                todo.append(d)
    return sorted(seen), False


def _movable(pkg: str) -> bool:
    return pkg.startswith("/Game/") and not pkg.startswith(DEST_ROOT + "/") and pkg != DEST_ROOT


def gasp_project_dir():
    env = os.environ.get("ITH_GASP_PROJECT", "").strip().strip('"')
    if env:
        return env
    candidates = []
    extra = os.environ.get("ITH_RUNNER_OUT")
    if extra:
        candidates.append(os.path.join(extra, "Animation", "gasp_project.txt"))
    candidates.append(os.path.join(C.SAVED_DIR, "gasp_project.txt"))
    for path in candidates:
        try:
            with open(path, "r", encoding="utf-8-sig") as f:
                line = f.readline().strip().strip('"')
            if line:
                return line
        except OSError:
            pass
    return ""


def copy_tree(src: str, dst: str, overwrite: bool):
    """Copies src -> dst. Returns (files_copied, problem or "")."""
    if not os.path.isdir(src):
        return 0, "nothing to copy: %s does not exist (run phase 1 in the GASP project first)" % src
    if os.path.exists(dst) and os.listdir(dst) and not overwrite:
        return 0, "%s already has files; set ITH_ANM_OVERWRITE=1 to replace them" % dst
    n = 0
    for base, _dirs, files in os.walk(src):
        rel = os.path.relpath(base, src)
        out = os.path.normpath(os.path.join(dst, rel))
        os.makedirs(out, exist_ok=True)
        for name in sorted(files):
            if not name.endswith((".uasset", ".uexp", ".ubulk", ".umap")):
                continue
            shutil.copy2(os.path.join(base, name), os.path.join(out, name))
            n += 1
    return n, ""


def enabled_plugins(uproject_path: str):
    """Names of plugins a .uproject enables (sorted). [] if unreadable."""
    import json
    try:
        with open(uproject_path, "r", encoding="utf-8-sig") as f:
            doc = json.load(f)
    except (OSError, ValueError):
        return []
    return sorted(p.get("Name", "") for p in doc.get("Plugins", []) if p.get("Enabled") and p.get("Name"))


def find_uproject(folder: str) -> str:
    try:
        names = sorted(n for n in os.listdir(folder) if n.endswith(".uproject"))
    except OSError:
        return ""
    return os.path.join(folder, names[0]) if names else ""


# Plugins every GASP asset type we copy needs, whether or not GASP's .uproject lists
# them (some are on by default there). Their content can't load in ItsHistory without them.
REQUIRED_PLUGINS = ["Chooser", "PoseSearch", "MotionWarping", "AnimationWarping", "IKRig"]


def missing_plugins(gasp_plugins, ours, required=REQUIRED_PLUGINS):
    want = set(required) | set(gasp_plugins)
    have = set(ours)
    return sorted(want - have)


# ---- Editor phases ---------------------------------------------------------------

def _is_its_history() -> bool:
    path = str(unreal.Paths.get_project_file_path() or "")
    return os.path.basename(path).lower() == "itshistory.uproject"


def _deps_of(pkg: str, soft: bool = False):
    opts = unreal.AssetRegistryDependencyOptions(
        include_soft_package_references=soft,
        include_hard_package_references=not soft,
        include_searchable_names=False,
        include_soft_management_references=False,
        include_hard_management_references=False,
    )
    try:
        return [str(d) for d in (C.registry().get_dependencies(pkg, opts) or [])]
    except Exception as exc:  # noqa: BLE001
        C.warn("dependencies of %s: %s" % (pkg, exc))
        return []


def prepare():
    C.scan(("/Game",))
    roots = []
    for folder, module, cls in ROOT_RULES:
        try:
            found = C.assets_of(module, cls, (folder,))
        except Exception as exc:  # noqa: BLE001 -- a class whose plugin is off
            C.warn("query %s in %s: %s" % (cls, folder, exc))
            continue
        roots += [str(a.package_name) for a in found]
        C.log("%s in %s: %d" % (cls, folder, len(found)))
    packages, truncated = closure(roots, _deps_of)
    report = {"phase": "prepare", "roots": len(set(roots)), "packages": len(packages), "truncated": truncated}
    if truncated:
        C.warn("closure passed %d packages; stopping without moving anything" % MAX_PACKAGES)
        return report
    if not packages:
        C.warn("no GASP assets found: is this the Game Animation Sample project?")
        return report

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    batch, skipped, by_class, by_folder = [], [], {}, {}
    for pkg in packages:
        datas = list(C.registry().get_assets_by_package_name(pkg) or [])
        cls = str(datas[0].asset_class_path.asset_name) if datas else "?"
        if cls == "ObjectRedirector":
            continue  # load_asset would follow it and queue its target twice
        by_class[cls] = by_class.get(cls, 0) + 1
        top = "/".join(pkg.split("/")[:3])
        by_folder[top] = by_folder.get(top, 0) + 1
        asset = unreal.EditorAssetLibrary.load_asset(pkg)
        if asset is None:
            skipped.append(pkg)  # stays behind: moved assets that use it will break
            continue
        new_pkg = dest_path_for(pkg)
        batch.append(unreal.AssetRenameData(asset, new_pkg.rsplit("/", 1)[0], new_pkg.rsplit("/", 1)[1]))
    report.update({"by_class": by_class, "by_folder": by_folder, "skipped": skipped})
    if skipped:
        C.warn("%d packages could not be loaded and stay behind; anything that uses them will break" % len(skipped))
    soft, moving = set(), set(packages)
    for pkg in packages:
        for d in _deps_of(pkg, soft=True):
            if _movable(d) and d not in moving:
                soft.add(d)
    report["soft_refs_left_behind"] = sorted(soft)[:200]
    if soft:
        C.warn("%d soft references point at /Game assets that are not moved (listed in the report)" % len(soft))
    gasp_uproject = str(unreal.Paths.get_project_file_path() or "")
    report["gasp_plugins"] = enabled_plugins(gasp_uproject)
    ok = tools.rename_assets(batch)
    unreal.EditorAssetLibrary.save_directory(DEST_ROOT, only_if_is_dirty=False, recursive=True)
    report.update({"moved": len(batch), "rename_ok": bool(ok), "dest": DEST_ROOT,
                   "sample": [dest_path_for(p) for p in packages[:20]]})
    C.log("prepare: moved %d packages to %s (ok=%s)" % (len(batch), DEST_ROOT, ok))
    return report


def copy():
    gasp = gasp_project_dir()
    report = {"phase": "copy", "gasp_project": gasp}
    if not gasp:
        C.warn("GASP project folder unknown: set ITH_GASP_PROJECT or write it to logs\\Animation\\gasp_project.txt")
        return report
    src = os.path.join(gasp, "Content", DEST_REL)
    dst = os.path.join(str(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())), DEST_REL)
    if os.path.realpath(src) == os.path.realpath(dst):
        C.warn("source and destination are the same folder: run 'copy' inside ItsHistory, not GASP")
        return report
    ours = enabled_plugins(str(unreal.Paths.convert_relative_path_to_full(unreal.Paths.get_project_file_path())))
    missing = missing_plugins(enabled_plugins(find_uproject(gasp)), ours)
    report["missing_plugins"] = missing
    if missing:
        C.warn("ItsHistory.uproject must enable these plugins first (Slice): " + ", ".join(missing))
        return report
    overwrite = os.environ.get("ITH_ANM_OVERWRITE") == "1"
    is_cmdlet = getattr(unreal, "is_running_commandlet", None)
    if overwrite and is_cmdlet is not None and not is_cmdlet():
        C.warn("ITH_ANM_OVERWRITE needs a commandlet run (no open editor holding these assets)")
        return report
    n, problem = copy_tree(src, dst, overwrite)
    if problem:
        C.warn(problem)
    report.update({"src": src, "dst": dst, "files": n})
    if n:
        C.scan((DEST_ROOT,))
        report["anim_sequences"] = len(C.assets_of("/Script/Engine", "AnimSequence", (DEST_ROOT,)))
        report["retargeters"] = sorted(str(a.asset_name) for a in C.assets_of("/Script/IKRig", "IKRetargeter", (DEST_ROOT,)))
    C.log("copy: %d files into %s" % (n, dst))
    return report


def main():
    C.reset_problems()
    phase = os.environ.get("ITH_ANM_MIGRATE_PHASE") or ("copy" if _is_its_history() else "prepare")
    if phase not in ("prepare", "copy"):
        C.warn("ITH_ANM_MIGRATE_PHASE must be 'prepare' or 'copy', not %r" % phase)
        report = {"phase": phase}
    elif phase == "prepare" and _is_its_history():
        C.warn("refusing to run 'prepare' inside ItsHistory: it moves assets")
        report = {"phase": phase}
    else:
        report = prepare() if phase == "prepare" else copy()
    report["problems"] = C.problems()
    path = C.write_report("migrate_%s.json" % phase, report)
    C.log("migrate report: %s" % path)


if __name__ == "__main__":
    main()
