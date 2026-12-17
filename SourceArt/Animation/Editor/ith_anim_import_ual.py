"""ith_anim_import_ual -- import Quaternius' Universal Animation Library (UAL1 and
UAL2, free Standard tier, CC0), split it into one clip per catalog row using
Data/Animation/ual_map.csv, and build the IK Rig and IK Retargeter that carry the
clips onto the MetaHuman body.

It's History, a game by Apoth/TP. Animation studio.
*** UNTESTED IN UE until the PC runner logs a pass.

Inputs: the UAL files in the folder given by $ITH_UAL_DIR, else the first line of
<ITH_RUNNER_OUT>/Animation/ual_dir.txt, else Game/Saved/ITH/Animation/ual_dir.txt
(the unzipped Standard downloads; see SourceArt/Animation/Docs/UAL.md). Each pack is
ONE file holding every take on one rig. The script looks through the folder for a
UAL1 and a UAL2 file (.fbx, the legacy importer we proved with Mixamo, scaled by
ITH_UAL_FBX_SCALE, default 100). ITH_UAL_FORMAT=glb exists but don't use it: Interchange
gives each pack its own skeleton, so UAL2 never binds to the proxy (PC run 2026-12-16).

Output, all under /Game/ItsHistory/Animation/Source/UAL:
  SK_IH_UALProxy (+ its skeleton), from the UAL1 file;
  _Takes/UAL1/*, _Takes/UAL2/*: every take, on the proxy's skeleton, as imported;
  AS_UAL_<row>__<role>: a copy of the mapped take for each ual_map.csv line
  (role a = UAL is the row's main source, role ual = an alternate to the Mixamo take,
  role block = adult blocking only, never a catalog clip, e.g. loco_crawl);
  IK_IH_UAL and RTG_IH_UAL_to_MetaHuman (helpers shared with the Mixamo importer).
Takes whose names carry a banned word (death, hit, sword, zombie...) are deleted
after they are listed. Report: logs\\Animation\\ual_import.json, with every take
name found in each file, so the map can be fixed after the first run (the first
run's list is kept in <UAL folder>/ual_takes_first_run.json for later runs).

Licence: CC0 (SourceArt/Animation/LICENSES.md, source id `ual`). Only the free
Standard tier is approved.
"""
from __future__ import annotations

import csv
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_anim_common as C  # noqa: E402
import ith_anim_import_mixamo as M  # noqa: E402  (shared import, rig and retargeter helpers)

unreal = C.unreal

DEST = C.CONTENT_ROOT + "/Source/UAL"
TAKES = DEST + "/_Takes"
PROXY_NAME = "SK_IH_UALProxy"
RIG_NAME = "IK_IH_UAL"
RTG_NAME = "RTG_IH_UAL_to_MetaHuman"
# ANM-04: a copy on GASP's UEFN mannequin, the visible ANM-10 body.
RTG_UEFN_NAME = "RTG_IH_UAL_to_UEFN"
MAP_PATH = os.path.join(C.DATA_DIR, "ual_map.csv")
PACKS = ("UAL1", "UAL2")
PROXY_PACK = "UAL1"
ROLES = ("a", "ual", "block")
# Roles whose retargeted clip takes a catalog name the game looks up (AS_IH_<row>[__b]).
FINAL_ROLES = ("a", "b")
# Extra words refused in UAL take names (on top of the Mixamo list), matched as
# case-insensitive substrings so CamelCase takes like HitReact are caught too.
UAL_BANNED = ("melee", "spell", "shield", "punch", "kick", "attack", "sword", "gun", "shoot", "die", "death", "hit")
SIDECAR = "ual_takes_first_run.json"
NOTE_TAGS = ("seen:", "official:", "guess:")
# Rows UAL never supplies: deaths, private moments, babies carried, aging, birth cutaways.
FORBIDDEN_ROW_PREFIXES = ("death_", "camera_moment_", "aging_", "carry_baby", "life_birth")
FORBIDDEN_ROW_WORDS = ("intimate", "toilet", "shower", "diaper")
MINOR_STAGES = {"baby", "toddler"}


# ---- Pure helpers (unit-tested offline) --------------------------------------

def load_map(path=MAP_PATH):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def parse_clip(text: str):
    """'UAL2:Farm_Harvest' -> ('UAL2', 'Farm_Harvest'); 'Idle_Loop' -> ('', 'Idle_Loop')."""
    text = (text or "").strip()
    if ":" in text:
        pack, clip = text.split(":", 1)
        return pack.strip().upper(), clip.strip()
    return "", text


def asset_name_for(row: str, role: str) -> str:
    """('work_farm_harvest', 'a') -> AS_UAL_work_farm_harvest__a (the retarget job turns it into
    AS_IH_work_farm_harvest). Role block (AS_UAL_loco_crawl__block) never gets a catalog name."""
    return "AS_UAL_%s__%s" % (row, role)


def banned_take(name: str) -> str:
    """First banned word inside a take name, as a case-insensitive substring
    ('HitReact' -> 'hit'); '' if none."""
    low = (name or "").lower()
    for w in sorted(set(UAL_BANNED) | set(M.BANNED_WORDS)):
        if w in low:
            return w
    return ""


def validate_map(rows, sources, stages=None):
    """Problems with ual_map.csv (empty = fine). `sources` is sources.csv by id,
    `stages` maps row id -> set of life stages (Data/Characters/animations.csv)."""
    out, seen = [], set()
    stages = stages or {}
    for i, r in enumerate(rows):
        rid, role = r.get("row", ""), r.get("role", "")
        where = "%s__%s" % (rid, role) if rid else "line %d" % (i + 2)
        if (rid, role) in seen:
            out.append("%s: duplicate row/role" % where)
        seen.add((rid, role))
        src = sources.get(rid)
        if src is None:
            out.append("%s: unknown row" % where)
            continue
        if role not in ROLES:
            out.append("%s: role must be one of %s" % (where, "/".join(ROLES)))
        elif role == "a" and src.get("primary") != "ual":
            out.append("%s: role a is for rows whose primary source is ual" % where)
        elif role in ("ual", "block") and "ual" not in (src.get("primary"), src.get("fallback")):
            out.append("%s: sources.csv does not list ual for this row" % where)
        if rid.startswith(FORBIDDEN_ROW_PREFIXES) or any(w in rid for w in FORBIDDEN_ROW_WORDS):
            out.append("%s: this row is never taken from UAL (content rules)" % where)
        st = stages.get(rid)
        if st and st <= MINOR_STAGES and src.get("method") != "retarget":
            out.append("%s: baby/toddler-only row the studio keyframes in-house" % where)
        if st and st <= MINOR_STAGES and role in FINAL_ROLES and "blocking" not in (r.get("notes") or "").lower():
            out.append("%s: baby/toddler-only row with a final role; use role block (adult UAL as blocking only)" % where)
        if role == "block" and "blocking" not in (r.get("notes") or "").lower():
            out.append("%s: role block needs 'blocking' in its notes" % where)
        pack, clip = parse_clip(r.get("ual_clip", ""))
        if not clip:
            out.append("%s: empty ual_clip" % where)
        if pack and pack not in PACKS:
            out.append("%s: unknown pack %s (use %s)" % (where, pack, " or ".join(PACKS)))
        bad = banned_take(clip)
        if bad:
            out.append("%s: clip '%s' has the banned word '%s' (content rules)" % (where, clip, bad))
        if r.get("in_place") not in ("yes", "no"):
            out.append("%s: in_place must be yes or no" % where)
        if not (r.get("notes") or "").startswith(NOTE_TAGS):
            out.append("%s: notes must start with %s (how sure we are of the clip name)" % (where, "/".join(NOTE_TAGS)))
    return out


def _norm(text: str) -> str:
    return re.sub(r"[^a-z0-9]", "", text.lower())


def pack_of(file_name: str) -> str:
    """Which pack a downloaded file is: 'UAL2_Standard.glb' -> UAL2,
    'Universal Animation Library.fbx' -> UAL1, anything else -> ''."""
    n = _norm(os.path.basename(file_name))
    if "ual2" in n or "animationlibrary2" in n:
        return "UAL2"
    if "ual1" in n or "animationlibrary" in n or n.startswith("ual"):
        return "UAL1"
    return ""


def find_pack_files(paths, fmt="fbx"):
    """Pick one file per pack from the folder listing `paths`. Prefers the format
    `fmt`, then files without '_RM' (root-motion copies), then a path through an
    'unreal' folder, then the shortest path. Returns {pack: path}."""
    best = {}
    for p in paths:
        ext = os.path.splitext(p)[1].lower()
        if ext not in (".fbx", ".glb", ".gltf"):
            continue
        pack = pack_of(p)
        if not pack:
            continue
        base = os.path.splitext(os.path.basename(p))[0].lower()
        rank = (ext.lstrip(".") != fmt, base.endswith("_rm") or "_rm_" in base,
                "unreal" not in os.path.dirname(p).lower(), len(p), p)
        if pack not in best or rank < best[pack][0]:
            best[pack] = (rank, p)
    return {k: v[1] for k, v in sorted(best.items())}


def take_names(asset_names, stem: str):
    """Imported asset names -> {take name: asset name}. Legacy FBX names a take
    '<stem>_<take>' or '<stem>_Anim_<take>'; Interchange may keep the bare take."""
    out = {}
    for a in sorted(asset_names):
        take = a
        for p in (stem + "_Anim_", stem + "_"):
            if a.lower().startswith(p.lower()) and len(a) > len(p):
                take = a[len(p):]
                break
        out[take] = a
    return out


def shared_prefix(takes) -> str:
    """A prefix every take carries, cut at its last '_' or '|' ('Armature_'), so it
    can be stripped before matching; '' for fewer than two takes or none shared."""
    takes = list(takes)
    if len(takes) < 2:
        return ""
    pre = os.path.commonprefix([t.lower() for t in takes])
    cut = max(pre.rfind("_"), pre.rfind("|"))
    if cut < 0:
        return ""
    pre = pre[:cut + 1]
    if any(len(t) <= len(pre) for t in takes):
        return ""
    return pre


def match_take(clip: str, takes):
    """The take that is `clip` (case-insensitive) once a prefix shared by every take
    (Armature_) is stripped; else, of the takes ending in '_<clip>' or '|<clip>', the
    shortest; '' if none, or if two shortest tie."""
    low = clip.lower()
    takes = sorted(takes)
    pre = shared_prefix(takes)
    bare = {t: t.lower()[len(pre):] for t in takes}
    exact = [t for t in takes if t.lower() == low] or [t for t in takes if bare[t] == low]
    if exact:
        return exact[0]
    ends = [t for t in takes if bare[t].endswith("_" + low) or bare[t].endswith("|" + low)]
    if not ends:
        return ""
    ends.sort(key=lambda t: (len(bare[t]), t))
    if len(ends) > 1 and len(bare[ends[0]]) == len(bare[ends[1]]):
        return ""
    return ends[0]


def merge_first_run(folder: str, takes_by_pack: dict) -> dict:
    """Keep the first run's full take list: read <folder>/ual_takes_first_run.json,
    add any pack not yet in it from `takes_by_pack` (lists of take names, taken
    BEFORE banned takes are deleted), write it back and return {pack: sorted takes}
    (saved names plus any new ones)."""
    path = os.path.join(folder, SIDECAR)
    saved = {}
    try:
        with open(path, "r", encoding="utf-8") as f:
            saved = json.load(f).get("takes", {})
    except (OSError, ValueError):
        saved = {}
    out = {}
    for pack in sorted(set(saved) | set(takes_by_pack)):
        out[pack] = sorted(set(saved.get(pack, [])) | set(takes_by_pack.get(pack, [])))
    if out != saved:
        try:
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"about": "Every UAL take name seen, kept across re-runs (banned ones are deleted "
                                    "from the project after the first run).", "takes": out}, f, indent=2, sort_keys=True)
        except OSError:
            pass
    return out


def resolve(rows, takes_by_pack):
    """Map lines -> ({asset name: (pack, take)}, {asset name: why missing})."""
    got, missing = {}, {}
    for r in rows:
        name = asset_name_for(r["row"], r["role"])
        pack, clip = parse_clip(r["ual_clip"])
        hits = []
        for p in ([pack] if pack else list(PACKS)):
            t = match_take(clip, takes_by_pack.get(p, {}))
            if t:
                hits.append((p, t))
        if len(hits) == 1:
            got[name] = hits[0]
        elif hits:
            missing[name] = "%s is in %s; write %s in ual_map.csv" % (
                clip, " and ".join(h[0] for h in hits), " or ".join("%s:%s" % (h[0], clip) for h in hits))
        else:
            missing[name] = "no take named %s in %s" % (clip, pack or " or ".join(PACKS))
    return got, missing


def ual_dir():
    return M.source_dir("ITH_UAL_DIR", "ual_dir.txt")


def list_files(folder):
    out = []
    for root, dirs, files in os.walk(folder):
        dirs.sort()
        for f in sorted(files):
            out.append(os.path.join(root, f))
    return out


# ---- Editor ---------------------------------------------------------------------

def _set(obj, dotted: str, value, report) -> bool:
    """obj.a.b = value through editor properties; records a missing property instead of raising."""
    parts = dotted.split(".")
    try:
        for p in parts[:-1]:
            obj = obj.get_editor_property(p)
        obj.set_editor_property(parts[-1], value)
        return True
    except Exception:  # noqa: BLE001 -- property names move between engine versions
        report.setdefault("missing_api", []).append("InterchangeGenericAssetsPipeline." + dotted)
        return False


def _interchange_import(path, dest, skeleton, report):
    """glTF/GLB through Interchange (5.8's default). With a skeleton, animations only, onto it."""
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", True)
    pipe_cls = getattr(unreal, "InterchangeGenericAssetsPipeline", None)
    if pipe_cls is None:
        report.setdefault("missing_api", []).append("InterchangeGenericAssetsPipeline")
    else:
        pipe = pipe_cls()
        _set(pipe, "material_pipeline.import_materials", False, report)
        if skeleton is not None:
            _set(pipe, "common_skeletal_meshes_and_animations_properties.skeleton", skeleton, report)
            _set(pipe, "common_skeletal_meshes_and_animations_properties.import_only_animations", True, report)
        task.set_editor_property("options", pipe)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p) for p in (task.get_editor_property("imported_object_paths") or [])]


def _anims_in(folder):
    return C.assets_of("/Script/Engine", "AnimSequence", (folder,))


def _proxy_height(mesh):
    try:
        b = mesh.get_bounds()
        return round(float(b.box_extent.z) * 2.0, 1)
    except Exception:  # noqa: BLE001
        return None


def fbx_scale() -> float:
    """UAL's Unity FBX imports at 1.8 cm (metres at 0.01): scale mesh and takes by 100.
    ITH_UAL_FBX_SCALE overrides. (The .glb route gives each pack its own skeleton, so
    UAL2's takes don't bind to the UAL1 proxy: keep FBX.)"""
    try:
        v = float(os.environ.get("ITH_UAL_FBX_SCALE", "100") or "100")
    except ValueError:
        v = 100.0
    return v if v > 0 else 100.0


def _import_proxy(path, report):
    if path.lower().endswith(".fbx"):
        M._import(path, PROXY_NAME, dest=DEST, scale=fbx_scale())
    else:
        # Interchange brings mesh, skeleton and every take together; move the mesh to its proxy name.
        _interchange_import(path, TAKES + "/" + PROXY_PACK, None, report)
        meshes = C.assets_of("/Script/Engine", "SkeletalMesh", (TAKES + "/" + PROXY_PACK,))
        if meshes:
            unreal.EditorAssetLibrary.rename_asset(str(meshes[0].package_name), DEST + "/" + PROXY_NAME)
    M._save_all(dest=DEST)
    mesh = M._load(DEST + "/" + PROXY_NAME)
    if mesh is None:
        C.warn("proxy import made no %s from %s" % (PROXY_NAME, os.path.basename(path)))
    return mesh


def run(files, report):
    import importlib
    import ith_anim_retarget as R
    importlib.reload(R)

    mesh = M._load(DEST + "/" + PROXY_NAME)
    if mesh is None:
        mesh = _import_proxy(files[PROXY_PACK], report)
        if mesh is None:
            return
    skeleton = R.skeleton_of(mesh)
    report["proxy_skeleton"] = skeleton.get_path_name() if skeleton else None
    report["proxy_height_cm"] = h = _proxy_height(mesh)
    if h is not None and not 100 <= h <= 250:
        C.warn("%s is %s cm tall: the file's scale is off (wipe Source/UAL and re-run; ITH_UAL_FBX_SCALE sets the FBX scale, now %s)"
               % (PROXY_NAME, h, fbx_scale()))
    if skeleton is None:
        C.warn("%s has no skeleton even after import" % PROXY_NAME)
        return

    takes_by_pack = {}
    for pack, path in sorted(files.items()):
        folder = TAKES + "/" + pack
        if not _anims_in(folder):
            if path.lower().endswith(".fbx"):
                M._import(path, pack, skeleton, dest=folder, scale=fbx_scale())
            else:
                _interchange_import(path, folder, skeleton, report)
            M._save_all(dest=folder)
        ads = _anims_in(folder)
        by_take = take_names([str(a.asset_name) for a in ads], pack)
        # Every take, before banned ones go; kept across re-runs in a sidecar json.
        report["takes"][pack] = merge_first_run(report["folder"], {pack: sorted(by_take)})[pack]
        off = []
        for a in ads:
            sk = R.skeleton_of(a.get_asset())
            if sk is not None and sk.get_path_name() != skeleton.get_path_name():
                off.append(str(a.asset_name))
        if off:
            report.setdefault("takes_on_other_skeleton", {})[pack] = off
            C.warn("%s: %d takes are not on the proxy's skeleton (e.g. %s)" % (pack, len(off), off[0]))
        banned = [t for t in sorted(by_take) if banned_take(t)]
        for t in banned:
            unreal.EditorAssetLibrary.delete_asset(folder + "/" + by_take[t])
        report["deleted_banned"][pack] = banned
        takes_by_pack[pack] = {t: folder + "/" + a for t, a in by_take.items() if t not in banned}

    got, missing = resolve(report["_rows"], takes_by_pack)
    report["missing_clips"] = missing
    for name, (pack, take) in sorted(got.items()):
        if M._load(DEST + "/" + name) is not None:
            report["kept"].append(name)
        elif unreal.EditorAssetLibrary.duplicate_asset(takes_by_pack[pack][take], DEST + "/" + name):
            report["mapped"][name] = "%s:%s" % (pack, take)
        else:
            report.setdefault("failed", []).append(name)
    M._save_all(dirty_only=True, dest=DEST)
    rig = M._ensure_rig(mesh, report, dest=DEST, name=RIG_NAME)
    if rig is not None:
        M._ensure_retargeter(rig, report, dest=DEST, name=RTG_NAME)
        M._ensure_retargeter(rig, report, dest=DEST, name=RTG_UEFN_NAME, target=M._uefn_rig, label="uefn")
    M._save_all(dirty_only=True, dest=DEST)
    bad = [str(a.asset_name) for a in _anims_in(DEST) if str(a.asset_name).startswith("AS_UAL_")
           and R.skeleton_of(a.get_asset()) is None]
    report["clips_without_skeleton"] = bad
    if bad:
        C.warn("%d mapped clips have no skeleton (e.g. %s)" % (len(bad), bad[0]))
    C.log("ual: %d mapped, %d kept, %d map lines without a take" % (len(report["mapped"]), len(report["kept"]), len(missing)))


def _sources_and_stages():
    with open(os.path.join(C.DATA_DIR, "sources.csv"), newline="", encoding="utf-8") as f:
        sources = {r["id"]: r for r in csv.DictReader(f)}
    with open(os.path.join(C.REPO_ROOT, "Data", "Characters", "animations.csv"), newline="", encoding="utf-8") as f:
        stages = {r["id"]: set(r["stages"].split("|")) for r in csv.DictReader(f)}
    return sources, stages


def main():
    C.reset_problems()
    report = {"about": "UAL (Quaternius, CC0) import. A game by Apoth/TP.", "takes": {}, "deleted_banned": {},
              "mapped": {}, "kept": [], "missing_clips": {}}
    rows = load_map()
    sources, stages = _sources_and_stages()
    for p in validate_map(rows, sources, stages):
        C.warn("ual_map.csv: " + p)
    folder = ual_dir()
    report["folder"] = folder
    fmt = os.environ.get("ITH_UAL_FORMAT", "fbx").strip().lower() or "fbx"
    if not folder or not os.path.isdir(folder):
        C.warn("UAL folder not found: set ITH_UAL_DIR or write it to logs\\Animation\\ual_dir.txt")
    elif not C.problems():
        listing = list_files(folder)
        report["files_in_folder"] = [os.path.relpath(p, folder) for p in listing][:200]
        files = find_pack_files(listing, fmt)
        report["files"] = files
        if PROXY_PACK not in files:
            C.warn("no UAL1 .fbx/.glb in %s (unzip Universal Animation Library[Standard].zip there)" % folder)
        else:
            if "UAL2" not in files:
                C.warn("no UAL2 file: the farming, carry and phone rows stay unmapped")
            legacy = any(p.lower().endswith(".fbx") for p in files.values())
            try:
                before = unreal.SystemLibrary.get_console_variable_bool_value("Interchange.FeatureFlags.Import.FBX")
            except Exception:  # noqa: BLE001
                before = True
            if legacy:
                M._cvar("Interchange.FeatureFlags.Import.FBX 0")
            report["_rows"] = rows
            try:
                run(files, report)
            except Exception as exc:  # noqa: BLE001 -- keep the report even when the editor API throws
                C.warn("import stopped: %s" % exc)
            finally:
                if legacy:
                    M._cvar("Interchange.FeatureFlags.Import.FBX %d" % (1 if before else 0))
    report.pop("_rows", None)
    report["problems"] = C.problems()
    path = C.write_report("ual_import.json", report)
    C.log("ual import report: %s" % path)


if __name__ == "__main__":
    main()
