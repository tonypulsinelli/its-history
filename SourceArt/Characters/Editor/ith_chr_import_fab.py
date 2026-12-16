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
Packages already imported are skipped: in our ledger
(Game/Saved/ITH/Characters/fab_imported.json), or the asset Epic's package is
known to create is under the destination (KNOWN_ASSETS). Writes fab_import.json (per file: what was imported,
seconds, problems; then every wardrobe item found under /Game). Only ITH_FAB_BATCH (default 3) new packages per run, and none is started while
Windows reports RAM in use at ITH_FAB_RAM_STOP percent (default 62) or more;
garbage is collected after each. Re-run until left=0. ITH_FAB_FORCE (package
keys such as yogapantsvariants, ';'-separated) re-imports those over what is
there, for a package left half-written. Unset it afterwards, or those
packages are re-imported on every run. Last line:
ITH_CHR_FAB=<imported so far>/<files listed> left=<for later runs> <report path>.
"""
from __future__ import annotations

import ctypes
import json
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


# Asset each package creates under DEST, from the first import on Tony's PC
# (16 Dec 2026): Epic's names don't follow the package names.
KNOWN_ASSETS = {
    "boots": "OA_Boots", "cargopants": "OA_Cargopants", "casualsneakers": "OA_CasualSneakers",
    "chelseaboots": "OA_Chelseaboots", "croptopvariants": "OA_TCrop3QSlv", "flats": "OA_Flats",
    "flipflops": "OA_Flipflops", "hightop": "OA_Hightop", "hightops": "OA_Hightop", "hoodie": "OA_Hoodie",
    "jeans": "OA_Jeans", "loafers": "OA_Loafers", "oxfords": "OA_Oxfords", "runningshoes": "OA_Runningshoes",
    "shorts": "OA_Shorts", "slimjeansvariants": "OA_Jeans_slm", "sweater": "OA_Sweater",
    "tuckedtshirtvariants": "OA_TshirtTk3QSlv", "tshirtvariants": "OA_Tshirt3QSlv",
    "yogapantsvariants": "OA_Yogaakn",
}


def already_imported(key: str, assets, ledger=None) -> bool:
    """True if this package was imported before: listed in our ledger, or the
    asset it is known to create (KNOWN_ASSETS) is under DEST, or an asset is
    named exactly after the package (OA_/WI_ prefix, case and underscores
    ignored, so 'jeans' never matches OA_Jeans_slm). assets: object or package
    paths under DEST."""
    if ledger and key in ledger:
        return True
    names = set()
    for a in assets:
        n = M.leaf(a).lower()
        names.add(n)
        for pre in ("wi_", "oa_", "wi_oa_"):
            if n.startswith(pre):
                names.add(n[len(pre):])
    known = KNOWN_ASSETS.get(key)
    if known and known.lower() in names:
        return True
    flat = key.replace("_", "").replace(" ", "")
    return any(n.replace("_", "") == flat for n in names if not n.startswith(("wi_", "oa_")))


def ledger_path():
    return os.path.join(C.SAVED_DIR, "fab_imported.json")


def read_ledger():
    try:
        with open(ledger_path(), "r", encoding="utf-8") as f:
            return dict(json.load(f))
    except Exception:  # noqa: BLE001
        return {}


def write_ledger(ledger):
    try:
        os.makedirs(C.SAVED_DIR, exist_ok=True)
        with open(ledger_path(), "w", encoding="utf-8", newline="\n") as f:
            json.dump(ledger, f, indent=2, sort_keys=True)
    except Exception as exc:  # noqa: BLE001
        C.warn("ledger: %s" % exc)


def env_int(name, default):
    try:
        return int(os.environ.get(name, default))
    except ValueError:
        C.warn("%s is not a number; using %s" % (name, default))
        return int(default)


def memory_load():
    """Windows physical memory in use, percent (None elsewhere or on error)."""
    try:
        class MemStatus(ctypes.Structure):
            _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong),
                        ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                        ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong),
                        ("ullTotalVirtual", ctypes.c_ulonglong), ("ullAvailVirtual", ctypes.c_ulonglong),
                        ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]
        st = MemStatus()
        st.dwLength = ctypes.sizeof(MemStatus)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(st)):
            return int(st.dwMemoryLoad)
    except Exception:  # noqa: BLE001
        pass
    return None


def batch_plan(paths, done_keys, batch):
    """Split the list: (to import this run, already done, left for later runs).
    Only `batch` new packages per run, so one editor never holds many GB of
    imports (Tony's PC limit: stay under 75% RAM)."""
    todo, done, later = [], [], []
    for p in paths:
        if package_key(p) in done_keys:
            done.append(p)
        elif len(todo) < batch:
            todo.append(p)
        else:
            later.append(p)
    return todo, done, later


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


def import_one(path, replace=False):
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
    task.set_editor_property("replace_existing", bool(replace))
    task.set_editor_property("factory", unreal.MetaHumanPackageFactory())
    tools.import_asset_tasks([task])
    got = [str(p) for p in (task.get_editor_property("imported_object_paths") or [])]
    new = sorted(assets_under() - before)
    how = "AssetImportTask+MetaHumanPackageFactory"
    if not got and not new and not replace:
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
    if replace:  # a re-import over existing assets may report no paths and add nothing new
        unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=True, recursive=True)
        return ["(re-imported over existing assets; no paths reported)"], how + " replace"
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
        before = sorted(assets_under(DEST))
    except Exception as exc:  # noqa: BLE001
        C.warn("asset scan: %s" % exc)
        before = []
    ledger = read_ledger()
    batch = max(1, env_int("ITH_FAB_BATCH", "3"))
    ram_stop = env_int("ITH_FAB_RAM_STOP", "62")  # don't start a package at or above this
    # ITH_FAB_FORCE=key1;key2 re-imports those packages over what is there
    # (e.g. one half-written when the editor was ended: "Invalid PACKAGE_FILE_TAG").
    force = set(parse_package_list(os.environ.get("ITH_FAB_FORCE", "")))
    done_keys = {package_key(p) for p in paths
                 if package_key(p) not in force and already_imported(package_key(p), before, ledger)}
    todo, skipped, later = batch_plan(paths, done_keys, batch)
    C.log("batch %d: %d to import, %d already imported, %d left for later runs" %
          (batch, len(todo), len(skipped), len(later)))
    results = [{"file": p, "key": package_key(p), "skipped": "already imported"} for p in skipped]
    done = len(skipped)
    for p in todo:
        r = {"file": p, "key": package_key(p)}
        load = memory_load()
        if load is not None and load >= ram_stop:
            C.warn("RAM at %d%% (stop at %d%%): %s left for the next run" % (load, ram_stop, p))
            r["deferred"] = "ram %d%%" % load
            later.append(p)
            results.append(r)
            continue
        if not os.path.isfile(p):
            C.warn("missing file %s" % p)
            r["error"] = "missing"
        else:
            t0 = time.time()
            try:
                got, how = import_one(p, replace=r["key"] in force)
                r.update({"imported": got, "how": how})
                if got:
                    done += 1
                    if not got[0].startswith("("):   # a forced re-import with no paths isn't proof
                        ledger[r["key"]] = got
                        write_ledger(ledger)
                else:
                    C.warn("%s: nothing imported" % p)
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: %s" % (p, exc))
                r["error"] = str(exc)
            r["seconds"] = round(time.time() - t0, 1)
            try:  # free what the import loaded before the next one
                unreal.SystemLibrary.collect_garbage()
            except Exception as exc:  # noqa: BLE001
                C.warn("collect_garbage: %s" % exc)
            r["ramAfter"] = memory_load()
        results.append(r)
        C.log("%s -> %s" % (r["key"], {k: v for k, v in r.items() if k not in ("file", "key")}))
    results += [{"file": p, "key": package_key(p), "later": True} for p in later if not any(x["file"] == p for x in results)]
    try:
        after = wardrobe_items("/Game")
    except Exception as exc:  # noqa: BLE001
        C.warn("wardrobe scan: %s" % exc)
        after = []
    path = C.write_report("fab_import.json", {"script": "ith_chr_import_fab", "source": source,
                                              "batch": batch, "left": len(later),
                                              "results": results, "wardrobeItemsUnderGame": after,
                                              "problems": C.problems()})
    line = "ITH_CHR_FAB=%d/%d left=%d %s" % (done, len(paths), len(later), path)
    print(line)
    C.log(line)
    return 0 if paths and done + len(later) == len(paths) else 1


if __name__ == "__main__":
    main()
