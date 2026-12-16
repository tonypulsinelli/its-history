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
    if rig:
        rc = unreal.IKRigController.get_controller(rig)
        if hasattr(rc, "get_skeletal_mesh"):
            return rc.get_skeletal_mesh()
    return None


def _skeleton_of(mesh):
    try:
        return mesh.get_editor_property("skeleton") if mesh else None
    except Exception:  # noqa: BLE001
        return None


def _skeleton_of_anim(anim):
    try:
        return anim.get_editor_property("skeleton")
    except Exception:  # noqa: BLE001
        return None


def catalog_name(name: str, prefix: str, strip: str) -> str:
    """AS_IH_AS_MX_<row>__a -> AS_IH_<row>; other roles keep their __<role>
    (the catalog looks up AS_IH_<row> and AS_IH_<row>__<stage>)."""
    if not name.startswith(prefix + strip):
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
    for i in range(0, len(batch), 50):
        if tools.rename_assets(batch[i:i + 50]):
            n += len(batch[i:i + 50])
    if clashes:
        C.warn("%d retargeted clips already had a catalog-named twin (kept the old one): %s" % (len(clashes), ", ".join(clashes[:10])))
    return n, clashes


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
    if not dst_mesh:
        C.warn("%s: target mesh %s not found" % (name, want_dst))
        return out
    dst_skel = _skeleton_of(dst_mesh)
    out["target_mesh"] = dst_mesh.get_path_name()
    out["target_skeleton"] = dst_skel.get_path_name() if dst_skel else None
    if dst_skel is None:
        # Every output would be a clip with no skeleton (it can't compress or play).
        C.warn("%s: target mesh %s has no skeleton; refusing to retarget" % (name, out["target_mesh"]))
        return out
    if src_mesh is not None and _skeleton_of(src_mesh) is None:
        C.warn("%s: source mesh %s has no skeleton; refusing to retarget" % (name, src_mesh.get_path_name()))
        return out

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
    if not hasattr(unreal.IKRetargetBatchOperation, "run_batch_retarget"):
        C.warn("%s: this engine has no IKRetargetBatchOperation.run_batch_retarget (needs UE 5.6+)" % name)
        return out
    created = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    out["created"] = len(created or [])
    out["first"] = [str(a.package_name) for a in list(created or [])[:10]]
    created = list(created or [])
    no_skel = [str(a.package_name) for a in created if _skeleton_of_anim(a.get_asset()) is None]
    if no_skel:
        C.warn("%s: %d created clips have no skeleton (e.g. %s)" % (name, len(no_skel), no_skel[0]))
    out["no_skeleton"] = len(no_skel)
    out["ok"] = out["created"] > 0 and not no_skel
    if out["ok"] and job.get("rename_to_rows"):
        out["renamed"], out["rename_clashes"] = _rename_to_rows(created, job.get("prefix", "AS_IH_"), job["rename_to_rows"],
                                                               bool(job.get("overwrite", False)))
    if out["ok"]:
        unreal.EditorAssetLibrary.save_directory(job["dest"], only_if_is_dirty=True, recursive=True)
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
