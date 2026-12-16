"""ith_anim_retarget -- batch-retarget free source clips (GASP, Mixamo, UAL,
100STYLE, MetaHuman templates) onto the It's History MetaHuman body, using the
jobs in retarget_manifest.json.

It's History, a game by Apoth/TP. Animation studio.
*** UNTESTED IN UE until the PC runner logs a pass.

Each job: every AnimSequence under `source` (optionally only names matching
`include`), retargeted with the IK Retargeter asset named `retargeter`, from
`source_mesh` to `target_mesh`, into `dest` (always under
/Game/ItsHistory/Animation/Retargeted). Existing outputs are kept unless
`overwrite` is true. Children use the same clips: their proportions come from
the character body bands at runtime, so there is one retarget per source.

Jobs with "enabled": false are skipped. Set ITH_ANM_JOBS=name1,name2 to run a subset.
Report: logs\\Animation\\retarget.json.
"""
from __future__ import annotations

import os
import re
import time

import ith_anim_common as C

unreal = C.unreal
ROOTS = ("/Game", "/MetaHumanCharacter", "/MetaHuman")


def _mesh(name_or_path: str):
    if not name_or_path:
        return None
    if name_or_path.startswith("/"):
        return unreal.load_asset(name_or_path)
    ad = C.find_by_name("/Script/Engine", "SkeletalMesh", name_or_path, ROOTS)
    return ad.get_asset() if ad else None


FROM_RETARGETER = "@retargeter"


def _mesh_from_retargeter(rtg, which: str):
    """The preview mesh of the retargeter's source/target side: first the
    retargeter's own preview mesh, then its IK rig's mesh."""
    side = getattr(unreal.RetargetSourceOrTarget, which.upper())
    ctl = unreal.IKRetargeterController.get_controller(rtg)
    for fn in ("get_preview_mesh",):
        if hasattr(ctl, fn):
            mesh = getattr(ctl, fn)(side)
            if mesh:
                return mesh
    rig = ctl.get_ik_rig(side) if hasattr(ctl, "get_ik_rig") else None
    C.log("retargeter %s side: ik rig %s" % (which, rig.get_path_name() if rig else None))
    if rig:
        rc = unreal.IKRigController.get_controller(rig)
        if hasattr(rc, "get_skeletal_mesh"):
            return rc.get_skeletal_mesh()
    return None


def pick_mesh_for_skeleton(candidates, want_skeleton: str) -> str:
    """candidates: [(mesh package path, Skeleton tag value)]. The best mesh on
    want_skeleton: a plain body mesh first, then anything not clothing, then
    clothing meshes (same skeleton, extra cloth). '' when none matches."""
    want = want_skeleton.split(".")[0]
    hits = [p for p, sk in candidates if skeleton_path_from_tag(sk) == want]

    def rank(p):
        leaf = p.rsplit("/", 1)[-1].lower()
        clothing = "combinedskelmesh" in leaf or "/clothing/" in p.lower() or p.startswith("/Game/Fab/")
        body = "body" in leaf
        medium = "_med_nrw" in leaf  # the skeleton's own build (Medium/NormalWeight) keeps its reference pose
        return (clothing, not body, not medium, len(p), p)
    hits.sort(key=rank)
    return hits[0] if hits else ""


def _mesh_on_skeleton(want_skeleton: str):
    rows = [(str(a.package_name), C.tag(a, "Skeleton")) for a in C.assets_of("/Script/Engine", "SkeletalMesh", ROOTS)]
    path = pick_mesh_for_skeleton(rows, want_skeleton)
    return (unreal.load_asset(path) if path else None), len(rows)


def skeleton_path_from_tag(tag_value: str) -> str:
    """Package path of a 'Skeleton' asset-registry tag ('' for None/empty)."""
    v = (tag_value or "").strip().strip('"')
    if "'" in v:  # /Script/Engine.Skeleton'/Path/Name.Name'
        v = v.split("'")[1]
    v = v.split(".")[0]
    return "" if v in ("", "None") else v


def _skeleton_of(obj):
    """The Skeleton of a SkeletalMesh or AnimSequence, or None. Tries the
    property, get_skeleton() and the asset-registry tag, and logs what each saw,
    so a failed read can't silently pass for 'no skeleton'."""
    if obj is None:
        return None
    seen = []
    for label, read in (("property", lambda o: o.get_editor_property("skeleton")),
                        ("get_skeleton", lambda o: o.get_skeleton())):
        try:
            got = read(obj)
        except Exception as exc:  # noqa: BLE001
            seen.append("%s: %s" % (label, exc))
            continue
        if got is not None:
            return got
        seen.append("%s: None" % label)
    try:
        pkg = obj.get_outermost().get_name() if hasattr(obj, "get_outermost") else obj.get_path_name().split(".")[0]
        for ad in C.registry().get_assets_by_package_name(pkg) or []:
            path = skeleton_path_from_tag(C.tag(ad, "Skeleton"))
            if path:
                skel = unreal.load_asset(path)
                if skel is not None:
                    C.log("skeleton of %s came from its registry tag: %s" % (obj.get_path_name(), path))
                    return skel
                seen.append("tag %s did not load" % path)
            else:
                seen.append("tag: none")
    except Exception as exc:  # noqa: BLE001
        seen.append("tag: %s" % exc)
    C.warn("no skeleton on %s [%s] (%s)" % (obj.get_path_name(), obj.get_class().get_name(), "; ".join(seen)))
    return None


skeleton_of = _skeleton_of
_skeleton_of_anim = _skeleton_of


# Roles that are never catalog clips: their retargeted copy keeps its source tag
# (AS_IH_AS_UAL_loco_crawl__block), so the game's FindClip can never pick it up.
NON_CATALOG_ROLES = ("__block",)


def catalog_name(name: str, prefix: str, strip: str) -> str:
    """AS_IH_AS_MX_<row>__a -> AS_IH_<row>; other roles keep their __<role>
    (AS_IH_<row>__b). The catalog (UIHAnimCatalogSubsystem::FindClip) looks up
    AS_IH_<row>__<stage> / AS_IH_<row> for role a (Initiator) and
    AS_IH_<row>__b__<stage> / AS_IH_<row>__b for role b (Partner) of a
    paired/group row; side b never falls back to side a's clip. Blocking-only
    roles (__block) are not renamed at all."""
    if not name.startswith(prefix + strip) or name.endswith(NON_CATALOG_ROLES):
        return name
    rest = name[len(prefix + strip):]
    if rest.endswith("__a"):
        rest = rest[:-3]
    return prefix + rest


def _rename_to_rows(created, prefix, strip, overwrite):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    batch, clashes, n = [], [], 0
    for ad in created:
        old = str(ad.asset_name)
        new = catalog_name(old, prefix, strip)
        if new == old:
            continue
        folder = str(ad.package_path)
        if unreal.EditorAssetLibrary.does_asset_exist(folder + "/" + new):
            if not (overwrite and unreal.EditorAssetLibrary.delete_asset(folder + "/" + new)):
                clashes.append(new)
                continue
        batch.append(unreal.AssetRenameData(ad.get_asset(), folder, new))
    if overwrite:
        unreal.SystemLibrary.collect_garbage()  # a deleted, still-loaded asset blocks a rename onto its path
    for i in range(0, len(batch), 50):
        tools.rename_assets(batch[i:i + 50])
    missing = []
    for d in batch:
        path = str(d.get_editor_property("new_package_path")) + "/" + str(d.get_editor_property("new_name"))
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            n += 1
        else:
            missing.append(path)
    if missing:
        C.warn("%d clips did not get their catalog name: %s" % (len(missing), ", ".join(missing[:10])))
        clashes = clashes + missing
    if clashes:
        C.warn("%d retargeted clips already had a catalog-named twin (kept the old one): %s" % (len(clashes), ", ".join(clashes[:10])))
    return n, clashes


def _retarget(job, rtg, clips, src_mesh, dst_mesh):
    inputs = unreal.IKRetargetBatchOperationInputs()
    inputs.set_editor_property("assets_to_retarget", clips)
    inputs.set_editor_property("ik_retarget_asset", rtg)
    if src_mesh:
        inputs.set_editor_property("source_mesh", src_mesh)
    inputs.set_editor_property("target_mesh", dst_mesh)
    inputs.set_editor_property("target_path", job["dest"])
    inputs.set_editor_property("use_source_path", False)
    inputs.set_editor_property("include_referenced_assets", False)
    inputs.set_editor_property("overwrite_existing_files", bool(job.get("overwrite", False)))
    inputs.set_editor_property("prefix", job.get("prefix", "AS_IH_"))
    inputs.set_editor_property("retain_additive_flags", True)
    return unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)


def run_job(job) -> dict:
    name = job["name"]
    out = {"name": name, "ok": False, "created": 0}
    rtg_ad = C.find_by_name("/Script/IKRig", "IKRetargeter", job["retargeter"], ROOTS)
    if not rtg_ad:
        C.warn("%s: retargeter %s not found (claim/migrate its source first)" % (name, job["retargeter"]))
        return out
    clips = C.assets_of("/Script/Engine", "AnimSequence", (job["source"],))
    inc = job.get("include")
    if inc:
        rx = re.compile(inc)
        clips = [a for a in clips if rx.search(str(a.asset_name))]
    clips.sort(key=lambda a: str(a.package_name))
    limit = int(job.get("limit", 0) or 0)
    if limit:
        clips = clips[:limit]
    out["source_clips"] = len(clips)
    if not clips:
        C.warn("%s: no AnimSequence under %s" % (name, job["source"]))
        return out
    rtg = rtg_ad.get_asset()
    want_src, want_dst = job.get("source_mesh", ""), job.get("target_mesh", "")
    src_mesh = _mesh_from_retargeter(rtg, "source") if want_src == FROM_RETARGETER else _mesh(want_src)
    dst_mesh = _mesh_from_retargeter(rtg, "target") if want_dst == FROM_RETARGETER else _mesh(want_dst)
    if not dst_mesh and job.get("expect_skeleton"):
        # The retargeter (or the named mesh) gave no mesh: take any body mesh on the
        # characters' skeleton instead.
        dst_mesh, seen = _mesh_on_skeleton(job["expect_skeleton"])
        out["target_mesh_fallback"] = True
        C.warn("%s: target mesh %s not found; picked %s from %d skeletal meshes by skeleton (name it in the manifest)"
               % (name, want_dst, dst_mesh.get_path_name() if dst_mesh else None, seen))
    if not dst_mesh:
        C.warn("%s: target mesh %s not found (and no mesh on %s)" % (name, want_dst, job.get("expect_skeleton")))
        return out
    dst_skel = _skeleton_of(dst_mesh)
    out["target_mesh"] = dst_mesh.get_path_name()
    out["target_skeleton"] = dst_skel.get_path_name() if dst_skel else None
    if dst_skel is None:
        # Every output would be a clip with no skeleton (it can't compress or play).
        C.warn("%s: target mesh %s has no skeleton; refusing to retarget" % (name, out["target_mesh"]))
        return out
    want_skel = job.get("expect_skeleton", "")
    if want_skel and out["target_skeleton"].split(".")[0] != want_skel.split(".")[0]:
        # Clips made on another skeleton asset won't play on the character unless the
        # two skeletons are marked compatible. Keep going (Slice can mark them) but say so.
        C.warn("%s: target skeleton is %s, the game's characters use %s (mark compatible or pick another mesh)"
               % (name, out["target_skeleton"], want_skel))
    if want_src == FROM_RETARGETER and src_mesh is None:
        C.warn("%s: the retargeter has no source preview mesh; retargeting without one" % name)
    if src_mesh is not None and _skeleton_of(src_mesh) is None:
        # The clips carry their own skeleton; a source mesh is only the preview.
        clip_skel = _skeleton_of(clips[0].get_asset())
        out["source_clip_skeleton"] = clip_skel.get_path_name() if clip_skel else None
        if clip_skel is None:
            C.warn("%s: neither the source mesh %s nor the clip %s has a skeleton; reimport the source"
                   % (name, src_mesh.get_path_name(), clips[0].package_name))
            return out
        alt, _n = _mesh_on_skeleton(clip_skel.get_path_name())
        # Keep the proxy unless a mesh on the clips' skeleton turned up: the batch
        # retarget needs a source mesh to initialise.
        C.warn("%s: source mesh %s (%s) reads no skeleton; using %s (clips' skeleton %s)"
               % (name, src_mesh.get_path_name(), src_mesh.get_class().get_name(),
                  (alt or src_mesh).get_path_name(), clip_skel.get_path_name()))
        src_mesh = alt or src_mesh

    if not hasattr(unreal.IKRetargetBatchOperation, "run_batch_retarget"):
        C.warn("%s: this engine has no IKRetargetBatchOperation.run_batch_retarget (needs UE 5.6+)" % name)
        return out
    created, timings = [], []
    step = int(job.get("chunk", 10) or 10)
    for i in range(0, len(clips), step):
        t0 = time.time()
        got = list(_retarget(job, rtg, clips[i:i + step], src_mesh, dst_mesh) or [])
        created += got
        if got and _skeleton_of(got[0].get_asset()) is None:
            C.warn("%s: the first chunk came out without a skeleton; stopping early" % name)
            break
        unreal.EditorAssetLibrary.save_directory(job["dest"], only_if_is_dirty=True, recursive=True)
        timings.append(round(time.time() - t0, 1))
        C.log("%s: %d/%d clips done (%.1f s for this chunk)" % (name, min(i + step, len(clips)), len(clips), timings[-1]))
    out["seconds_per_chunk"] = timings
    out["created"] = len(created)
    no_skel = [str(a.package_name) for a in created if _skeleton_of_anim(a.get_asset()) is None]
    if no_skel:
        C.warn("%s: %d created clips have no skeleton (e.g. %s)" % (name, len(no_skel), no_skel[0]))
    out["no_skeleton"] = len(no_skel)
    out["ok"] = out["created"] > 0 and not no_skel
    if out["ok"] and job.get("rename_to_rows"):
        out["renamed"], out["rename_clashes"] = _rename_to_rows(created, job.get("prefix", "AS_IH_"), job["rename_to_rows"],
                                                               bool(job.get("overwrite", False)))
        out["ok"] = not out["rename_clashes"]
    if out["created"]:
        unreal.EditorAssetLibrary.save_directory(job["dest"], only_if_is_dirty=True, recursive=True)
    out["first"] = sorted(str(a.asset_name) for a in C.assets_of("/Script/Engine", "AnimSequence", (job["dest"],)))[:10]
    C.log("%s: %d clips -> %d created in %s" % (name, len(clips), out["created"], job["dest"]))
    return out


def main():
    C.reset_problems()
    C.scan(ROOTS)
    manifest = C.load_manifest()
    bad = C.validate_manifest(manifest)
    for p in bad:
        C.warn("manifest: " + p)
    only = [s for s in os.environ.get("ITH_ANM_JOBS", "").split(",") if s]
    results = []
    if not bad:
        for job in manifest["jobs"]:
            if only and job["name"] not in only:
                continue
            if not only and not job.get("enabled", False):
                results.append({"name": job["name"], "skipped": "disabled"})
                continue
            try:
                results.append(run_job(job))
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: %s" % (job["name"], exc))
                results.append({"name": job["name"], "ok": False, "error": str(exc)})
    report = {"about": "Retarget run. A game by Apoth/TP.", "jobs": results, "problems": C.problems()}
    path = C.write_report("retarget.json", report)
    C.log("retarget report: %s" % path)


if __name__ == "__main__":
    main()
