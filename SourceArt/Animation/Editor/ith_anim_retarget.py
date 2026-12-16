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
    src_mesh = _mesh(job.get("source_mesh", ""))
    dst_mesh = _mesh(job.get("target_mesh", ""))
    if not dst_mesh:
        C.warn("%s: target mesh %s not found" % (name, job.get("target_mesh")))
        return out

    inputs = unreal.IKRetargetBatchOperationInputs()
    inputs.set_editor_property("assets_to_retarget", clips)
    inputs.set_editor_property("ik_retarget_asset", rtg_ad.get_asset())
    if src_mesh:
        inputs.set_editor_property("source_mesh", src_mesh)
    inputs.set_editor_property("target_mesh", dst_mesh)
    inputs.set_editor_property("target_path", job["dest"])
    inputs.set_editor_property("use_source_path", False)
    inputs.set_editor_property("include_referenced_assets", False)
    inputs.set_editor_property("overwrite_existing_files", bool(job.get("overwrite", False)))
    inputs.set_editor_property("prefix", job.get("prefix", "AS_IH_"))
    inputs.set_editor_property("retain_additive_flags", True)
    try:
        created = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    except AttributeError:  # older engines only have the deprecated call
        created = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
            clips, src_mesh, dst_mesh, rtg_ad.get_asset(), "", "", job.get("prefix", "AS_IH_"), "",
            job["dest"], False, False, bool(job.get("overwrite", False)))
    out["created"] = len(created or [])
    out["first"] = [str(a.package_name) for a in list(created or [])[:10]]
    out["ok"] = out["created"] > 0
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
