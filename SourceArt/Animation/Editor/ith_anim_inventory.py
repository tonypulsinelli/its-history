"""ith_anim_inventory -- list every animation-related asset in the Unreal
project so the studio knows what GASP, MetaHuman and the free packs actually
put on disk (exact clip names, skeletons, Pose Search databases, retargeters).

It's History, a game by Apoth/TP. Animation studio.
*** UNTESTED IN UE until the PC runner logs a pass.

Run on the PC runner: write `run_script` to logs\\build-request.txt and
`ith_anim_inventory` to logs\\script.txt. Report: logs\\Animation\\inventory.json.
Read-only: changes no asset.
"""
from __future__ import annotations

import ith_anim_common as C

ROOTS = ("/Game", "/MetaHumanCharacter", "/MetaHuman")

# (module, class) pairs worth listing.
CLASSES = [
    ("/Script/Engine", "AnimSequence"),
    ("/Script/Engine", "AnimMontage"),
    ("/Script/Engine", "BlendSpace"),
    ("/Script/Engine", "Skeleton"),
    ("/Script/Engine", "SkeletalMesh"),
    ("/Script/PoseSearch", "PoseSearchDatabase"),
    ("/Script/PoseSearch", "PoseSearchSchema"),
    ("/Script/IKRig", "IKRetargeter"),
    ("/Script/IKRig", "IKRigDefinition"),
    ("/Script/Engine", "AnimBlueprint"),
]


def folder_of(package_name: str, depth: int = 4) -> str:
    parts = [p for p in package_name.split("/") if p]
    return "/" + "/".join(parts[: max(1, min(depth, len(parts) - 1))])


def main():
    C.reset_problems()
    C.scan(ROOTS)
    report = {"about": "Animation inventory. A game by Apoth/TP.", "classes": {}, "manifest": {}}
    for module, cls in CLASSES:
        try:
            assets = C.assets_of(module, cls, ROOTS)
        except Exception as exc:  # noqa: BLE001
            C.warn("query %s: %s" % (cls, exc))
            continue
        entry = {"count": len(assets), "by_folder": {}, "by_skeleton": {}}
        for a in assets:
            pkg = str(a.package_name)
            f = folder_of(pkg)
            entry["by_folder"][f] = entry["by_folder"].get(f, 0) + 1
            if cls in ("AnimSequence", "AnimMontage", "BlendSpace", "SkeletalMesh"):
                sk = C.tag(a, "Skeleton") or "?"
                entry["by_skeleton"][sk] = entry["by_skeleton"].get(sk, 0) + 1
        # Small classes are listed in full; clips are listed per folder only.
        if cls not in ("AnimSequence", "AnimMontage"):
            entry["assets"] = sorted(str(a.package_name) for a in assets)[:400]
        report["classes"][cls] = entry
        C.log("%s: %d" % (cls, len(assets)))

    # Can each retarget job find its inputs yet?
    try:
        manifest = C.load_manifest()
        for p in C.validate_manifest(manifest):
            C.warn("manifest: " + p)
        for job in manifest.get("jobs", []):
            rtg = C.find_by_name("/Script/IKRig", "IKRetargeter", job.get("retargeter", ""), ROOTS)
            clips = C.assets_of("/Script/Engine", "AnimSequence", (job.get("source", "/Game/__none__"),))
            report["manifest"][job["name"]] = {
                "retargeter_found": str(rtg.package_name) if rtg else None,
                "source_clips": len(clips),
                "ready": bool(rtg) and len(clips) > 0,
            }
    except Exception as exc:  # noqa: BLE001
        C.warn("manifest check: %s" % exc)

    report["problems"] = C.problems()
    path = C.write_report("inventory.json", report)
    C.log("inventory written to %s (%d problems)" % (path, len(C.problems())))


if __name__ == "__main__":
    main()
