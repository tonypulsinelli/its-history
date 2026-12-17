"""ith_anim_import_mixamo -- import the Mixamo clips listed in
Data/Animation/mixamo_downloads.csv, and build the IK Rig and IK Retargeter
that carry them onto the MetaHuman body.

It's History, a game by Apoth/TP. Animation studio.
*** UNTESTED IN UE until the PC runner logs a pass.

Inputs: the FBX files named in the CSV's `file` column, in the folder given by
$ITH_MIXAMO_DIR, else the first line of <ITH_RUNNER_OUT>/Animation/mixamo_dir.txt,
else Game/Saved/ITH/Animation/mixamo_dir.txt. `mixamo_ybot.fbx` (Y Bot, With
Skin) must be there first: it becomes the proxy skeleton every clip uses.

Output, all under /Game/ItsHistory/Animation/Source/Mixamo:
  SK_IH_MixamoProxy (+ its skeleton), AS_MX_<row>__<role> per clip,
  IK_IH_Mixamo (auto retarget chains + full-body IK on the proxy),
  RTG_IH_Mixamo_to_MetaHuman (source IK_IH_Mixamo, target = the MetaHuman IK Rig
  named by $ITH_MH_IKRIG, else the first IK Rig whose name contains "metahuman").
Existing assets are kept; only missing ones are made. Report: migrate-style JSON
at logs\\Animation\\mixamo_import.json, listing files missing, imported, and any
API call this engine lacked.

UE 5.8 imports FBX through Interchange by default, which ignores FbxImportUI.
This script turns the legacy FBX importer on for its own run
(Interchange.FeatureFlags.Import.FBX 0) and restores it afterwards.

Licence: Mixamo, royalty-free for commercial games (SourceArt/Animation/LICENSES.md).
Only rows in the CSV are imported: never death, fall, fight or weapon clips.
"""
from __future__ import annotations

import csv
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_anim_common as C  # noqa: E402

unreal = C.unreal

DEST = C.CONTENT_ROOT + "/Source/Mixamo"
PROXY_FILE = "mixamo_ybot.fbx"
PROXY_NAME = "SK_IH_MixamoProxy"
RIG_NAME = "IK_IH_Mixamo"
RTG_NAME = "RTG_IH_Mixamo_to_MetaHuman"
# ANM-04: the ANM-10 body is GASP's UEFN mannequin, so everyday clips need a copy on it too.
RTG_UEFN_NAME = "RTG_IH_Mixamo_to_UEFN"
CSV_PATH = os.path.join(C.DATA_DIR, "mixamo_downloads.csv")

# Words that must never appear in a clip we import (content rules, ANIMATION.md 12.1).
BANNED_WORDS = ("dying", "death", "dead", "dies", "die", "kill", "killed", "fall", "falling", "knocked", "knockout",
                "injured", "hit", "faint", "collapse", "drunk", "slap", "boxing", "brawl", "blood", "knife", "shot",
                "grenade", "stabbed", "seductive", "pole", "rude", "middle", "finger", "fight", "punch", "kick", "gun", "rifle", "pistol",
                "sword", "stab", "shoot", "zombie", "twerk", "strip", "sexy", "melee", "spell", "shield", "attack")


# Exact phrases that name a banned word only to rule it out.
ALLOWED_PHRASES = ("no fall", "no obscene gestures")


# ---- Pure helpers (unit-tested offline) --------------------------------------

def load_downloads(path=CSV_PATH):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def validate_downloads(rows, known_rows):
    """Problems with the download list (empty = fine)."""
    out, files = [], set()
    if not rows or rows[0].get("file") != PROXY_FILE:
        out.append("first line must be the proxy %s" % PROXY_FILE)
    for r in rows:
        f = r.get("file", "")
        if f in files:
            out.append("duplicate file %s" % f)
        files.add(f)
        if r.get("row") != "_proxy":
            if r.get("row") not in known_rows:
                out.append("unknown row %s" % r.get("row"))
            if f != "%s__%s.fbx" % (r.get("row"), r.get("role")):
                out.append("file %s should be <row>__<role>.fbx" % f)
        bad = banned_word(" ".join([r.get("search", ""), r.get("alt_search", ""), r.get("picked_clip", "")]))
        if bad:
            out.append("%s: '%s' is not allowed (content rules)" % (f, bad))
    return out


def banned_word(text: str) -> str:
    """First banned word in `text` that isn't negated ("Push (no fall)" is fine); "" if none."""
    low = text.lower()
    for phrase in ALLOWED_PHRASES:
        low = low.replace(phrase, " ")
    for w in re.findall(r"[a-z]+", low):
        if w in BANNED_WORDS:
            return w
    return ""


def asset_name_for(file_name: str) -> str:
    """social_hug__a.fbx -> AS_MX_social_hug__a"""
    base = os.path.splitext(os.path.basename(file_name))[0]
    return "AS_MX_" + base


def mixamo_dir():
    return source_dir("ITH_MIXAMO_DIR", "mixamo_dir.txt")


def source_dir(env_name: str, txt_name: str) -> str:
    """Download folder: $<env_name>, else the first line of <ITH_RUNNER_OUT>/Animation/<txt_name>,
    else Game/Saved/ITH/Animation/<txt_name>. Shared with the UAL importer."""
    env = os.environ.get(env_name, "").strip().strip('"')
    if env:
        return env
    cands = []
    extra = os.environ.get("ITH_RUNNER_OUT")
    if extra:
        cands.append(os.path.join(extra, "Animation", txt_name))
    cands.append(os.path.join(C.SAVED_DIR, txt_name))
    for p in cands:
        try:
            with open(p, "r", encoding="utf-8-sig") as f:
                line = f.readline().strip().strip('"')
            if line:
                return line
        except OSError:
            pass
    return ""


# ---- Editor ---------------------------------------------------------------------

def _cvar(cmd: str):
    unreal.SystemLibrary.execute_console_command(None, cmd)


def _import(fbx_path: str, name: str, skeleton=None, dest=DEST, scale: float = 1.0):
    """Legacy FBX import. scale: uniform import scale for mesh and animation alike
    (UAL's Unity FBX is authored in metres at 0.01: 100 brings it to centimetres)."""
    ui = unreal.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type", False)
    if skeleton is None:  # the proxy: mesh + skeleton, no animation
        ui.set_editor_property("import_mesh", True)
        ui.set_editor_property("import_as_skeletal", True)
        ui.set_editor_property("import_animations", False)
        ui.set_editor_property("import_materials", False)
        ui.set_editor_property("import_textures", False)
        ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    else:
        ui.set_editor_property("import_mesh", False)
        ui.set_editor_property("import_as_skeletal", True)
        ui.set_editor_property("import_animations", True)
        ui.set_editor_property("skeleton", skeleton)
        ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
        ui.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
        ui.anim_sequence_import_data.set_editor_property("remove_redundant_keys", False)
    if scale != 1.0:
        ui.skeletal_mesh_import_data.set_editor_property("import_uniform_scale", float(scale))
        ui.anim_sequence_import_data.set_editor_property("import_uniform_scale", float(scale))
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", fbx_path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p) for p in (task.get_editor_property("imported_object_paths") or [])]


def _load(path):
    return unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None


def _call(obj, name, *args, report=None):
    fn = getattr(obj, name, None)
    if fn is None:
        if report is not None:
            report.setdefault("missing_api", []).append(name)
        C.warn("this engine has no %s.%s" % (type(obj).__name__, name))
        return None
    return fn(*args)


def _ensure_rig(mesh, report, dest=DEST, name=RIG_NAME):
    path = dest + "/" + name
    rig = _load(path)
    if rig is None:
        rig = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, dest, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
        if rig is None:
            C.warn("could not create %s" % path)
            return None
        ctl = unreal.IKRigController.get_controller(rig)
        _call(ctl, "set_skeletal_mesh", mesh, report=report)
        _call(ctl, "apply_auto_generated_retarget_definition", report=report)
        _call(ctl, "apply_auto_fbik", report=report)
        unreal.EditorAssetLibrary.save_loaded_asset(rig)
        report["ik_rig_created"] = path
    return rig


def _metahuman_rig():
    want = os.environ.get("ITH_MH_IKRIG", "").strip()
    rigs = C.assets_of("/Script/IKRig", "IKRigDefinition", ("/Game", "/MetaHumanCharacter", "/MetaHuman"))
    if want:
        hits = [a for a in rigs if str(a.asset_name) == want or str(a.package_name) == want]
    else:
        hits = [a for a in rigs if "metahuman" in str(a.asset_name).lower()]
    hits.sort(key=lambda a: str(a.package_name))
    return hits, (hits[0].get_asset() if hits else None)


def uefn_rig_pick(names_and_packages, want=""):
    """Pure: the UEFN mannequin IK rig among (asset_name, package) pairs. `want` (env
    ITH_UEFN_IKRIG) matches a name or package exactly; else names with 'uefn' win, then
    'mannequin', packages under GASP first, shortest name next. Returns the package or ''."""
    if want:
        hits = [p for n, p in names_and_packages if n == want or p == want]
        return sorted(hits)[0] if hits else ""
    def score(item):
        n, p = item[0].lower(), item[1]
        if "uefn" in n:
            tier = 0
        elif "mannequin" in n or "manny" in n:
            tier = 1
        else:
            return None
        return (tier, 0 if "/GASP/" in p else 1, len(n), p)
    ranked = sorted((score(i), i[1]) for i in names_and_packages if score(i) is not None)
    return ranked[0][1] if ranked else ""


def _uefn_rig():
    rigs = C.assets_of("/Script/IKRig", "IKRigDefinition", ("/Game",))
    pairs = [(str(a.asset_name), str(a.package_name)) for a in rigs]
    pick = uefn_rig_pick(pairs, os.environ.get("ITH_UEFN_IKRIG", "").strip())
    hits = [a for a in rigs if str(a.package_name) == pick]
    return hits, (hits[0].get_asset() if hits else None)


def _ensure_retargeter(src_rig, report, dest=DEST, name=RTG_NAME, target=_metahuman_rig, label="metahuman"):
    path = dest + "/" + name
    rtg = _load(path)
    if rtg is not None:
        return rtg
    cands, mh = target()
    report[label + "_ik_rig_candidates"] = [str(a.package_name) for a in cands]
    if mh is None:
        C.warn("no %s IK Rig found (set ITH_MH_IKRIG / ITH_UEFN_IKRIG, or run the GASP migrate first)" % label)
        return None
    rtg = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, dest, unreal.IKRetargeter, unreal.IKRetargetFactory())
    if rtg is None:
        C.warn("could not create %s" % path)
        return None
    ctl = unreal.IKRetargeterController.get_controller(rtg)
    if hasattr(ctl, "add_default_ops"):  # 5.6+ op stack
        ctl.add_default_ops()
    _call(ctl, "set_ik_rig", unreal.RetargetSourceOrTarget.SOURCE, src_rig, report=report)
    _call(ctl, "set_ik_rig", unreal.RetargetSourceOrTarget.TARGET, mh, report=report)
    if hasattr(ctl, "assign_ik_rig_to_all_ops"):
        ctl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
        ctl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, mh)
    _call(ctl, "auto_map_chains", unreal.AutoMapChainType.FUZZY, True, report=report)
    # Mixamo (and UAL) are T-poses, MetaHuman an A-pose: align the retarget poses or the arms come out offset.
    _call(ctl, "auto_align_all_bones", unreal.RetargetSourceOrTarget.SOURCE, report=report)
    _call(ctl, "auto_align_all_bones", unreal.RetargetSourceOrTarget.TARGET, report=report)
    unreal.EditorAssetLibrary.save_loaded_asset(rtg)
    suffix = "" if label == "metahuman" else "_" + label
    report["retargeter_created" + suffix] = path
    report["retargeter_target_rig" + suffix] = str(cands[0].package_name)
    return rtg


def main():
    C.reset_problems()
    report = {"about": "Mixamo import. A game by Apoth/TP.", "imported": [], "missing_files": [], "kept": []}
    rows = load_downloads()
    known = set()
    with open(os.path.join(C.REPO_ROOT, "Data", "Characters", "animations.csv"), newline="", encoding="utf-8") as f:
        known = {r["id"] for r in csv.DictReader(f)}
    for p in validate_downloads(rows, known):
        C.warn("download list: " + p)
    folder = mixamo_dir()
    report["folder"] = folder
    if not folder or not os.path.isdir(folder):
        C.warn("Mixamo folder not found: set ITH_MIXAMO_DIR or write it to logs\\Animation\\mixamo_dir.txt")
    elif not C.problems():
        try:
            before = unreal.SystemLibrary.get_console_variable_bool_value("Interchange.FeatureFlags.Import.FBX")
        except Exception:  # noqa: BLE001 -- engine without the cvar
            before = True
        _cvar("Interchange.FeatureFlags.Import.FBX 0")
        try:
            run(rows, folder, report)
        except Exception as exc:  # noqa: BLE001 -- keep the report even when the editor API throws
            C.warn("import stopped: %s" % exc)
        finally:
            _cvar("Interchange.FeatureFlags.Import.FBX %d" % (1 if before else 0))
    report["problems"] = C.problems()
    path = C.write_report("mixamo_import.json", report)
    C.log("mixamo import report: %s" % path)


def _proxy_skeleton_missing() -> str:
    """The proxy's Skeleton tag path when that package is not on disk, else ''.
    Reads the registry only, so probing a broken proxy raises no problem."""
    import ith_anim_retarget as R
    for ad in C.registry().get_assets_by_package_name(DEST + "/" + PROXY_NAME) or []:
        path = R.skeleton_path_from_tag(C.tag(ad, "Skeleton"))
        if path and not unreal.EditorAssetLibrary.does_asset_exist(path):
            return path
    return ""


def _missing_sources(rows, folder):
    return [r["file"] for r in rows if not os.path.isfile(os.path.join(folder, r["file"]))]


def _save_all(dirty_only=False, dest=DEST):
    # import_asset_tasks(save=True) saved the mesh but not its new Skeleton package on
    # the PC (16 Dec): the proxy came back with a dangling skeleton. Save the folder.
    unreal.EditorAssetLibrary.save_directory(dest, only_if_is_dirty=dirty_only, recursive=True)


def _proxy_file_missing(folder) -> bool:
    return not os.path.isfile(os.path.join(folder, PROXY_FILE))


def _import_proxy(folder):
    proxy = os.path.join(folder, PROXY_FILE)
    if not os.path.isfile(proxy):
        C.warn("download %s (Y Bot, With Skin, T-pose) first" % PROXY_FILE)
        return None
    got = _import(proxy, PROXY_NAME)
    _save_all()
    mesh = _load(DEST + "/" + PROXY_NAME)
    if mesh is None:
        C.warn("proxy import made no %s (got %s)" % (PROXY_NAME, got[:3]))
    return mesh


def run(rows, folder, report):
    import importlib
    import ith_anim_retarget as R  # same robust skeleton read (property, get_skeleton, registry tag)
    importlib.reload(R)  # an editor session may hold an older copy

    mesh = _load(DEST + "/" + PROXY_NAME)
    lost = _proxy_skeleton_missing() if mesh is not None else ""
    if lost:
        # A proxy whose skeleton package is gone makes every clip under it useless
        # ("Invalid USkeleton supplied"). DEST is ours and rebuilt from the FBX files,
        # but only start it over when every file it came from is still on disk.
        gone = _missing_sources(rows, folder)
        imported_before = {str(a.asset_name) for a in C.assets_of("/Script/Engine", "AnimSequence", (DEST,))}
        unrecoverable = [f for f in gone if asset_name_for(f) in imported_before]
        if _proxy_file_missing(folder) or unrecoverable:
            C.warn("%s lost its skeleton %s, but %s are not on disk to rebuild from; not deleting anything"
                   % (PROXY_NAME, lost, ", ".join(([PROXY_FILE] if _proxy_file_missing(folder) else []) + unrecoverable[:10])))
            return
        C.log("%s lost its skeleton %s: deleting %s and importing everything again" % (PROXY_NAME, lost, DEST))
        report["reimported_folder"] = True
        mesh = None
        unreal.SystemLibrary.collect_garbage()
        if not unreal.EditorAssetLibrary.delete_directory(DEST) or unreal.EditorAssetLibrary.does_directory_have_assets(DEST):
            C.warn("could not delete %s (files locked?); stopping" % DEST)
            return
        unreal.SystemLibrary.collect_garbage()
    if mesh is None:
        mesh = _import_proxy(folder)
        if mesh is None:
            return
    skeleton = R.skeleton_of(mesh)
    report["proxy_skeleton"] = skeleton.get_path_name() if skeleton else None
    if skeleton is None:
        # Importing clips with skeleton=None would import them as skeletal meshes.
        C.warn("%s has no skeleton even after import: check the proxy FBX (With Skin)" % PROXY_NAME)
        return
    for r in rows:
        if r["row"] == "_proxy":
            continue
        name = asset_name_for(r["file"])
        if _load(DEST + "/" + name) is not None:
            report["kept"].append(name)
            continue
        src = os.path.join(folder, r["file"])
        if not os.path.isfile(src):
            report["missing_files"].append(r["file"])
            continue
        got = _import(src, name, skeleton)
        if not got:
            report.setdefault("failed", []).append(name)
        elif _load(DEST + "/" + name) is None:
            report.setdefault("unexpected_paths", {})[name] = got
            C.warn("%s imported somewhere else (%s): Interchange may have handled it" % (name, got[:2]))
        else:
            report["imported"].append(name)
    _save_all(dirty_only=True)
    rig = _ensure_rig(mesh, report)
    if rig is not None:
        _ensure_retargeter(rig, report)
        _ensure_retargeter(rig, report, name=RTG_UEFN_NAME, target=_uefn_rig, label="uefn")
    _save_all(dirty_only=True)
    clips = C.assets_of("/Script/Engine", "AnimSequence", (DEST,))
    bad = [str(a.asset_name) for a in clips if R.skeleton_of(a.get_asset()) is None]
    report["clips_without_skeleton"] = bad
    if bad:
        C.warn("%d imported clips have no skeleton (e.g. %s)" % (len(bad), bad[0]))
    C.log("mixamo: %d imported, %d kept, %d files missing" % (
        len(report["imported"]), len(report["kept"]), len(report["missing_files"])))


if __name__ == "__main__":
    main()
