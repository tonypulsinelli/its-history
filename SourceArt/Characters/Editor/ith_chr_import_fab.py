"""ith_chr_import_fab -- import Epic's free MetaHuman clothing packages (.mhpkg,
downloaded by Tony's Epic Games Launcher from his Fab library) into
/Game/Fab/MetaHumans, where ith_chr_cast finds wardrobe items (card CHR-06,
It's History, a game by Apoth/TP). Licence: Fab Standard License, $0, logged in
SourceArt/Characters/LICENSES.md.

*** UNTESTED IN UE until the PC runner logs a pass. Run it in the full editor
*** (runner step run_script_editor): package import may need Slate.

Package list, one path per line ('#' comments allowed), from the first that exists:
  $ITH_FAB_PACKAGES (paths separated by ';'),
  $ITH_RUNNER_OUT/Characters/fab_packages.txt,
  Game/Saved/ITH/Characters/fab_packages.txt.
Each file goes through an automated AssetImportTask with the MetaHuman SDK's
MetaHumanPackageFactory (UE 5.8 Python API: "import MetaHuman asset group
packages"). Only if nothing new appears under the destination does it try
AssetTools.import_assets_automated (factory_name). Only the destination folder
is saved; nothing is deleted or replaced.
Packages already imported (a wardrobe item named after them under the
destination) are skipped. Writes fab_import.json (per file: what was imported,
seconds, problems; then every wardrobe item found under /Game). Last line:
ITH_CHR_FAB=<files imported>/<files listed> <report path>.
"""
from __future__ import annotations

import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_chr_common as C  # noqa: E402
import ith_chr_mapping as M  # noqa: E402

unreal = C.unreal
DEST = "/Game/Fab/MetaHumans"


def parse_package_list(text: str):
    """Paths from a list file or env value: one per line or ';'-separated,
    blank lines and '#' comments ignored, surrounding quotes stripped, order
    kept, duplicates dropped."""
    out = []
    for line in text.replace(";", "\n").splitlines():
        p = line.split("#", 1)[0].strip().strip('"').strip("'").strip()
        if p and p not in out:
            out.append(p)
    return out


def package_key(path: str) -> str:
    """'...\\oa_tshirtvariants.mhpkg' -> 'tshirtvariants' (for the skip check)."""
    name = str(path).replace("\\", "/").rsplit("/", 1)[-1]
    name = name.rsplit(".", 1)[0].lower()
    return name[3:] if name.startswith("oa_") else name


def already_imported(key: str, items) -> bool:
    """True if a wardrobe item is named exactly after the package (WI_ prefix,
    case and underscores ignored), so 'jeans' doesn't match WI_SlimJeans."""
    flat = key.replace("_", "").replace(" ", "")
    for i in items:
        name = M.leaf(i).lower()
        if name.startswith("wi_"):
            name = name[3:]
        if name.replace("_", "") == flat:
            return True
    return False


def package_list():
    env = os.environ.get("ITH_FAB_PACKAGES")
    if env:
        return parse_package_list(env), "ITH_FAB_PACKAGES"
    cands = []
    if os.environ.get("ITH_RUNNER_OUT"):
        cands.append(os.path.join(os.environ["ITH_RUNNER_OUT"], "Characters", "fab_packages.txt"))
    cands.append(os.path.join(C.SAVED_DIR, "fab_packages.txt"))
    for c in cands:
        if os.path.isfile(c):
            with open(c, "r", encoding="utf-8-sig") as f:
                return parse_package_list(f.read()), c
    return [], " or ".join(cands)


def wardrobe_items(path="/Game"):
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    try:
        reg.scan_paths_synchronous([path], True)
    except Exception as exc:  # noqa: BLE001
        C.warn("scan %s: %s" % (path, exc))
    flt = unreal.ARFilter(package_paths=[path], recursive_paths=True,
                          class_paths=[unreal.MetaHumanWardrobeItem.static_class().get_class_path_name()])
    return sorted("%s.%s" % (a.package_name, a.asset_name) for a in reg.get_assets(flt))


def assets_under(path=DEST):
    """Every asset package under path (any class), after a fresh scan."""
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    try:
        reg.scan_paths_synchronous([path], True)
    except Exception:  # noqa: BLE001
        pass
    return {str(a.package_name) for a in reg.get_assets_by_path(path, recursive=True)}


def import_one(path):
    """Returns (imported object or package paths, how). The fallback only runs
    if the first try left nothing new under DEST, so a big package is never
    imported twice. Saves only what is under DEST."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    before = assets_under()
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("factory", unreal.MetaHumanPackageFactory())
    tools.import_asset_tasks([task])
    got = [str(p) for p in (task.get_editor_property("imported_object_paths") or [])]
    new = sorted(assets_under() - before)
    how = "AssetImportTask+MetaHumanPackageFactory"
    if not got and not new:
        data = unreal.AutomatedAssetImportData()
        data.set_editor_property("filenames", [path])
        data.set_editor_property("destination_path", DEST)
        data.set_editor_property("factory_name", "MetaHumanPackageFactory")
        objs = tools.import_assets_automated(data) or []
        got = [o.get_path_name() for o in objs if o is not None]
        new = sorted(assets_under() - before)
        how = "import_assets_automated"
    if got or new:
        unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=True, recursive=True)
        return got or new, how
    return [], "none"


def main():
    if unreal is None:
        print("ith_chr_import_fab needs the Unreal Editor (runner run_script_editor).")
        return 2
    if getattr(unreal, "MetaHumanPackageFactory", None) is None:
        C.warn("MetaHumanPackageFactory missing: is the MetaHuman SDK plugin enabled?")
        print("ITH_CHR_FAB=0/0 factory-missing")
        return 1
    try:
        C.log("MetaHumanPackageFactory formats: %s" % list(unreal.MetaHumanPackageFactory().get_editor_property("formats")))
    except Exception as exc:  # noqa: BLE001
        C.warn("factory formats: %s" % exc)
    paths, source = package_list()
    C.log("%d packages from %s" % (len(paths), source))
    try:
        before = wardrobe_items(DEST)
    except Exception as exc:  # noqa: BLE001
        C.warn("wardrobe scan: %s" % exc)
        before = []
    results, done = [], 0
    for p in paths:
        r = {"file": p, "key": package_key(p)}
        if not os.path.isfile(p):
            C.warn("missing file %s" % p)
            r["error"] = "missing"
        elif already_imported(r["key"], before):
            r["skipped"] = "already imported"
            done += 1
        else:
            t0 = time.time()
            try:
                got, how = import_one(p)
                r.update({"imported": got, "how": how})
                if got:
                    done += 1
                else:
                    C.warn("%s: nothing imported" % p)
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: %s" % (p, exc))
                r["error"] = str(exc)
            r["seconds"] = round(time.time() - t0, 1)
        results.append(r)
        C.log("%s -> %s" % (r["key"], {k: v for k, v in r.items() if k not in ("file", "key")}))
    try:
        after = wardrobe_items("/Game")
    except Exception as exc:  # noqa: BLE001
        C.warn("wardrobe scan: %s" % exc)
        after = []
    path = C.write_report("fab_import.json", {"script": "ith_chr_import_fab", "source": source,
                                              "results": results, "wardrobeItemsUnderGame": after,
                                              "problems": C.problems()})
    line = "ITH_CHR_FAB=%d/%d %s" % (done, len(paths), path)
    print(line)
    C.log(line)
    return 0 if paths and done == len(paths) else 1


if __name__ == "__main__":
    main()
