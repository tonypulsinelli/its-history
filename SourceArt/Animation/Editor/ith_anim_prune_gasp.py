"""Prune GASP content It's History can never compile or use (Animation studio,
It's History, a game by Apoth/TP).

GASP's BP_AnimNotify_TriggerRagdoll and BP_NotifyState_OverrideMovementMode cast to the
Mover characters the migrate keeps back on purpose, so they fail to compile and failed the
cook (/Game/ItsHistory is always cooked). The game has no ragdolls and doesn't use GASP's
demo level, so GASP/Levels (with its 6000x6000 logo) goes too. Animations/Ragdoll stays: the
Mover AnimBP uses it, and GASP's Motion Matching chooser references that AnimBP.

Two steps, both through the runner's run_script:
  1. default (dry run): lists the targets and every package OUTSIDE them that
     references them -> report gasp_prune.json, deletes nothing.
  2. ITH_PRUNE_APPLY=1: deletes the targets (EditorAssetLibrary.delete_asset),
     only if every outside referencer is a clip (sequence/montage/composite) that
     merely carries one of the notify Blueprints (it keeps working with an empty
     slot); any other referencer (AnimBP, level, mesh, unknown, or a clip that uses
     a Ragdoll sequence) blocks.
     ITH_PRUNE_FORCE=1 deletes anyway (after reading the dry-run report).

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os

import unreal

import ith_anim_common as C

GASP = C.CONTENT_ROOT + "/GASP"
# Sample-only Blueprints that need GASP's Mover characters (kept back by the migrate) and
# so can't compile here (Pipeline's asset audit, ANM-11).
# Only what failed the b21 cook (2026-12-17): the two notify Blueprints that cast to the
# Mover classes. Clips carrying them keep working with an empty notify slot.
NAMES = ("BP_AnimNotify_TriggerRagdoll", "BP_NotifyState_OverrideMovementMode")
# NOT pruned (PC dry runs, 2026-12-17), because something we keep uses them:
# SandboxCharacter_Mover_ABP (GASP's Motion Matching chooser CHT_PoseSearchDatabases_Relaxed
# references it; it uses Animations/Ragdoll, so that stays), AC_VisualOverrideManager
# (SandboxCharacter_CMC uses it; it uses GM_Sandbox, which uses PC_Sandbox), and
# SandboxCharacter_Mover_Ragdoll (sample-only, but it did not fail the cook).
NOTIFY_NAMES = ("BP_AnimNotify_TriggerRagdoll", "BP_NotifyState_OverrideMovementMode")
# Kept even inside a target folder, with everything they depend on (parent class,
# materials, meshes): GASP's traversal component (used by the CMC sample character)
# casts to LevelBlock_Traversable.
KEEP = ("LevelBlock_Traversable",)
# GASP's demo level kit (its 6000x6000 logo texture too).
FOLDERS = (GASP + "/Levels",)
# An outside referencer is safe only when it is a clip that merely carries one of the
# notify Blueprints (it keeps working with an empty notify slot). Anything else (an
# AnimBP, a level, a mesh, an unknown class, or a clip using a Ragdoll sequence) blocks.
SAFE_CLASSES = ("AnimSequence", "AnimMontage", "AnimComposite")


def pkg_of(path: str) -> str:
    """'/Game/A/B.B' or '/Game/A/B' -> '/Game/A/B'."""
    return path.split(".", 1)[0]


def outside(referencers: dict, targets) -> dict:
    """{referencer: [targets it uses]} for referencers that are not targets themselves."""
    tset = set(targets)
    out = {}
    for target, refs in sorted(referencers.items()):
        for r in refs:
            if r not in tset and not r.startswith("/Script/"):
                out.setdefault(r, []).append(target)
    return {k: sorted(v) for k, v in sorted(out.items())}


def fragile(outside_refs: dict, outside_classes: dict, notify_pkgs) -> list:
    """Outside referencers that would break, sorted: all but clips whose only targets
    are notify Blueprints (unknown class blocks too)."""
    notify = set(notify_pkgs)
    bad = []
    for p, used in outside_refs.items():
        cls = outside_classes.get(p, "")
        if cls in SAFE_CLASSES and all(u in notify for u in used):
            continue
        bad.append(p)
    return sorted(bad)


def kept_closure(keep, targets, deps_of) -> set:
    """keep plus every target it reaches through deps_of (transitively); these stay."""
    tset = set(targets)
    seen = set()
    todo = [k for k in keep if k in tset]
    while todo:
        p = todo.pop()
        if p in seen:
            continue
        seen.add(p)
        todo += [d for d in deps_of(p) if d in tset and d not in seen]
    return seen


def _dependencies(pkg: str):
    out = []
    for soft in (False, True):
        try:
            opts = unreal.AssetRegistryDependencyOptions(
                include_soft_package_references=soft,
                include_hard_package_references=not soft,
                include_searchable_names=False,
                include_soft_management_references=False,
                include_hard_management_references=False)
            out += [str(d) for d in (C.registry().get_dependencies(pkg, opts) or [])]
        except Exception as exc:  # noqa: BLE001
            C.warn("dependencies of %s: %s" % (pkg, exc))
    return sorted(set(out))


def _assets_under(path: str):
    return list(C.registry().get_assets_by_path(path, recursive=True) or [])


def _referencers(pkg: str):
    out = []
    for soft in (False, True):
        try:
            opts = unreal.AssetRegistryDependencyOptions(
                include_soft_package_references=soft,
                include_hard_package_references=not soft,
                include_searchable_names=False,
                include_soft_management_references=False,
                include_hard_management_references=False)
            out += [str(d) for d in (C.registry().get_referencers(pkg, opts) or [])]
        except Exception as exc:  # noqa: BLE001
            C.warn("referencers of %s: %s" % (pkg, exc))
    return sorted(set(out))


def _class_of(pkg: str) -> str:
    for a in C.registry().get_assets_by_package_name(pkg) or []:
        try:
            return str(a.asset_class_path.asset_name)
        except Exception:  # noqa: BLE001
            return str(getattr(a, "asset_class", ""))
    return ""


def main():
    C.reset_problems()
    C.scan(("/Game",))  # referencers anywhere in the project, not just GASP
    apply = os.environ.get("ITH_PRUNE_APPLY", "") == "1"
    force = os.environ.get("ITH_PRUNE_FORCE", "") == "1"
    report = {"about": "GASP prune (ANM-11: Mover-only BPs, demo level kit). A game by Apoth/TP.",
              "apply": apply, "force": force, "targets": [], "outside_referencers": {},
              "fragile": [], "deleted": [], "failed": []}
    targets = set()
    notify_pkgs = set()
    keep_pkgs = set()
    for a in _assets_under(GASP):
        if str(a.asset_name) in NAMES:
            targets.add(str(a.package_name))
        if str(a.asset_name) in NOTIFY_NAMES:
            notify_pkgs.add(str(a.package_name))
    for folder in FOLDERS:
        for a in _assets_under(folder):
            targets.add(str(a.package_name))
            if str(a.asset_name) in KEEP:
                keep_pkgs.add(str(a.package_name))
    kept = kept_closure(keep_pkgs, targets, _dependencies)
    report["kept"] = sorted(kept)
    targets = sorted(set(targets) - kept)
    report["targets"] = targets
    if not targets:
        C.log("gasp prune: nothing to prune (already gone?)")
    refs = {t: _referencers(t) for t in targets}
    out = outside(refs, targets)
    report["outside_referencers"] = out
    classes = {p: _class_of(p) for p in out}
    report["outside_classes"] = classes
    report["fragile"] = frag = fragile(out, classes, notify_pkgs)
    C.log("gasp prune: %d targets, %d outside referencers (%d fragile)" % (len(targets), len(out), len(frag)))
    for p in frag:
        C.warn("fragile referencer %s (%s) uses %s" % (p, classes.get(p) or "unknown class", ", ".join(out[p])))
    if apply and targets:
        if frag and not force:
            C.warn("not deleting: %d fragile referencers (see report; ITH_PRUNE_FORCE=1 to delete anyway)" % len(frag))
        else:
            for t in targets:
                ok = False
                try:
                    ok = bool(unreal.EditorAssetLibrary.delete_asset(t))
                except Exception as exc:  # noqa: BLE001
                    C.warn("delete %s: %s" % (t, exc))
                (report["deleted"] if ok else report["failed"]).append(t)
            C.log("gasp prune: deleted %d, failed %d" % (len(report["deleted"]), len(report["failed"])))
    report["problems"] = C.problems()
    path = C.write_report("gasp_prune.json", report)
    C.log("gasp prune report: %s" % path)


if __name__ == "__main__":
    main()
