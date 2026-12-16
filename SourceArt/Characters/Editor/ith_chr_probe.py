"""ith_chr_probe -- find out what this engine's MetaHuman Character plugin
offers, so the cast builder can be written against the real API instead of
guesses (card CHR-01, It's History, a game by Apoth/TP).

*** UNTESTED IN UE until the PC runner logs a pass.

Read-only except for one scratch asset (/Game/ItsHistory/Characters/MetaHumans/
Probe/MHC_ITH_Probe), which it deletes again. Writes
Game/Saved/ITH/Characters/probe.json, copies Epic's MetaHuman Python examples
to Game/Saved/ITH/Characters/examples/ (both also into $ITH_RUNNER_OUT/Characters/ when set), and repeats the report in the log as
'ITH_CHR_PROBE_JSON <chunk>' lines (loggrep can read those back).

Last line: ITH_CHR_PROBE=<path to probe.json>
Run: runner run_script with Game/Scripts/ith_chr_probe.py.
"""
from __future__ import annotations

import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_chr_common as C  # noqa: E402

unreal = C.unreal
PROBE_PATH = C.CONTENT_ROOT + "/MetaHumans/Probe"
CONTENT_ROOTS = ["/MetaHumanCharacter", "/MetaHuman", "/MetaHumanCoreTechLib", "/MetaHumanSDK",
                 "/Game/MetaHumans", "/Game/Characters", "/Game/ItsHistory/Characters"]
INTERESTING_CLASSES = ("MetaHumanWardrobeItem", "MetaHumanCharacter", "GroomAsset", "GroomBindingAsset",
                       "SkeletalMesh", "Skeleton", "MetaHumanCollection", "MetaHumanCharacterPalette",
                       "Blueprint", "ChaosOutfitAsset", "ChaosClothAsset")


def _try(report, key, fn):
    try:
        report[key] = fn()
    except Exception as exc:  # noqa: BLE001 - a probe reports, never stops
        report[key] = "<error %s: %s>" % (type(exc).__name__, str(exc)[:300])
        C.warn("%s failed: %s" % (key, exc))


def class_name(data):
    for attr in ("asset_class_path", "asset_class"):
        v = getattr(data, attr, None)
        if v is not None:
            return str(getattr(v, "asset_name", v))
    return "?"


def list_assets():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    out = {}
    for root in CONTENT_ROOTS:
        try:
            reg.scan_paths_synchronous([root], True)  # a commandlet starts unscanned
        except Exception as exc:  # noqa: BLE001
            C.warn("scan %s: %s" % (root, exc))
        try:
            assets = reg.get_assets_by_path(root, recursive=True)
        except Exception as exc:  # noqa: BLE001
            out[root] = "<error %s>" % exc
            continue
        by_class = {}
        for a in assets:
            cls = class_name(a)
            by_class.setdefault(cls, []).append(str(a.package_name))
        summary = {cls: (sorted(paths) if cls in INTERESTING_CLASSES else len(paths))
                   for cls, paths in sorted(by_class.items())}
        out[root] = summary
    return out


def copy_examples():
    """Copy every .py under the MetaHuman plugins' Content/Python into Saved."""
    eng = unreal.Paths.convert_relative_path_to_full(unreal.Paths.engine_plugins_dir())
    copied = []
    dest_roots = [os.path.join(d, "examples") for d in C.out_dirs()]
    for base in ("MetaHuman", "Experimental/MetaHuman", "Runtime/MetaHuman"):
        root = os.path.join(eng, base)
        if not os.path.isdir(root):
            continue
        for dirpath, _dirs, files in os.walk(root):
            if "Python" not in dirpath.replace("\\", "/").split("/"):
                continue
            for fn in files:
                if fn.endswith(".py"):
                    src = os.path.join(dirpath, fn)
                    rel = os.path.relpath(src, eng)
                    for dest_root in dest_roots:
                        dst = os.path.join(dest_root, rel)
                        try:
                            os.makedirs(os.path.dirname(dst), exist_ok=True)
                            shutil.copyfile(src, dst)
                        except OSError as exc:
                            C.warn("copy %s: %s" % (rel, exc))
                    copied.append(rel.replace("\\", "/"))
    return sorted(copied)


def factory_candidates():
    return sorted(n for n in dir(unreal) if "MetaHuman" in n and "Factory" in n)


def make_scratch_character(report):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if unreal.EditorAssetLibrary.does_asset_exist(PROBE_PATH + "/MHC_ITH_Probe"):
        unreal.EditorAssetLibrary.delete_asset(PROBE_PATH + "/MHC_ITH_Probe")
    for fname in report.get("factories", []):
        try:
            factory = getattr(unreal, fname)()
            asset = tools.create_asset("MHC_ITH_Probe", PROBE_PATH, unreal.MetaHumanCharacter, factory)
            if asset:
                report["createdWith"] = fname
                return asset
        except Exception as exc:  # noqa: BLE001
            report.setdefault("factoryErrors", {})[fname] = str(exc)[:300]
    asset = tools.create_asset("MHC_ITH_Probe", PROBE_PATH, unreal.MetaHumanCharacter, None)
    report["createdWith"] = "None"
    return asset


def probe_character(report):
    sub_cls = getattr(unreal, "MetaHumanCharacterEditorSubsystem", None)
    if sub_cls is None:
        report["character"] = "MetaHumanCharacterEditorSubsystem missing: enable the MetaHuman Character plugin"
        return
    sub = unreal.get_editor_subsystem(sub_cls)
    report["subsystemMethods"] = C.methods(sub)
    character = make_scratch_character(report)
    if not character:
        report["character"] = "could not create a MetaHumanCharacter asset"
        return
    info = {"methods": C.methods(character)}
    _try(info, "properties", lambda: C.describe(character, depth=3))
    _try(info, "addedForEditing", lambda: sub.try_add_object_to_edit(character))
    _try(info, "bodyConstraints", lambda: [{"name": str(c.name), "min": c.min_measurement, "max": c.max_measurement,
                                             "default": c.target_measurement}
                                            for c in sub.get_body_constraints(character)])
    for attr in ("skin_settings", "eyes_settings", "head_model_settings", "makeup_settings",
                 "face_evaluation_settings", "internal_collection"):
        _try(info, attr, lambda a=attr: C.describe(getattr(character, a), depth=3))
    _try(info, "faceModelCoefficients", lambda: len(sub.get_face_model_coefficients(character)))
    _try(info, "removeFromEditing", lambda: sub.remove_object_to_edit(character))
    report["character"] = info
    _try(report, "scratchDeleted", lambda: unreal.EditorAssetLibrary.delete_asset(PROBE_PATH + "/MHC_ITH_Probe"))


def main():
    report = {"script": "ith_chr_probe", "version": 1}
    if unreal is None:
        print("ith_chr_probe needs the Unreal Editor (runner run_script).")
        return 2
    _try(report, "engine", lambda: unreal.SystemLibrary.get_engine_version())
    _try(report, "python", lambda: sys.version)
    _try(report, "metahumanNames", lambda: sorted(n for n in dir(unreal) if "MetaHuman" in n))
    _try(report, "factories", factory_candidates)
    _try(report, "assets", list_assets)
    _try(report, "examples", copy_examples)
    _try(report, "probeCharacter", lambda: probe_character(report) or "done")
    report["problems"] = C.problems()
    path = C.write_report("probe.json", report)
    text = json.dumps(report, sort_keys=True, default=str)
    for i in range(0, len(text), 900):
        C.log("ITH_CHR_PROBE_JSON %s" % text[i:i + 900])
    print("ITH_CHR_PROBE=" + path)
    C.log("ITH_CHR_PROBE=" + path)
    return 0


if __name__ == "__main__":
    main()
