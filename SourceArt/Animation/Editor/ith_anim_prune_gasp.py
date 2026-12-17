"""Prune GASP content It's History can never compile or use (Animation studio,
It's History, a game by Apoth/TP).

GASP's BP_AnimNotify_TriggerRagdoll and BP_NotifyState_OverrideMovementMode cast to the
Mover characters the migrate keeps back on purpose, so they fail to compile and failed the
cook (/Game/ItsHistory is always cooked). The game has no ragdolls and doesn't use GASP's
demo level, so GASP/Levels (with its 6000x6000 logo) goes too. Animations/Ragdoll stays: the
Mover AnimBP uses it, and GASP's Motion Matching chooser references that AnimBP.

ANM-11 v3 (2026-12-17, after pkg23): the cook still met GASP Blueprints that depend on
packages the migrate kept back (/Game/Blueprints/SandboxCharacter_Mover, the
RetargetedCharacters BP_Echo/Twinblast/Kellan/Manny/Quinn/UE4_Mannequin):
  - group "mover": SandboxCharacter_Mover_Ragdoll (its parent class is missing).
  - group "demo_game": GASP's demo game framework, GM_Sandbox (its character switcher
    names all seven missing classes), PC_Sandbox, AC_VisualOverrideManager and the
    SandboxCharacter_CMC demo pawn that carries it. The game never uses them (our MM driver
    is a copy of the CMC *AnimBP*, which stays).
  - group "maps": any World under GASP.
  - the level kit folder as before ("levels").
Each group is gated on its own: a group whose targets something outside it still uses
(other than a clip carrying a notify) is skipped, and so is any group whose targets a
skipped group uses, so one blocked group never breaks another. GASP's 6000x6000 logo
texture is CONSOLIDATED into the kit's grid texture, only when nothing but the logo decal
material uses it. The report lists every GASP package still depending on a missing package
(missing_deps): a diagnostic, not a pass/fail (the GASP IK retargeters keep soft links to
character meshes the migrate left out, which the cook only notes).
Still open elsewhere: ST_Player_SandboxCharacter_SmartObject needs the SmartObject.* tags
(Slice, DefaultGameplayTags.ini).

Two steps, both through the runner's run_script:
  1. default (dry run): lists the targets and every package OUTSIDE them that
     references them -> report gasp_prune.json, deletes nothing.
  2. ITH_PRUNE_APPLY=1: deletes the targets (EditorAssetLibrary.delete_asset),
     group by group: a group goes only if every outside referencer of its targets is a
     clip (sequence/montage/composite) that merely carries one of the notify Blueprints
     (it keeps working with an empty slot); any other referencer (AnimBP, level, mesh,
     unknown, or a clip that uses a Ragdoll sequence) blocks that group.
     ITH_PRUNE_FORCE=1 deletes anyway (after reading the dry-run report).

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os

import unreal

import ith_anim_common as C

GASP = C.CONTENT_ROOT + "/GASP"
# Sample-only Blueprints that need GASP's Mover characters (kept back by the migrate) and
# so can't compile here (Pipeline's asset audit, ANM-11), by group (each gated on its own).
# The two notify Blueprints were deleted by prune23; they stay listed (no-op when gone).
GROUPS = {
    "mover": ("BP_AnimNotify_TriggerRagdoll", "BP_NotifyState_OverrideMovementMode",
              "SandboxCharacter_Mover_Ragdoll"),
    # AC_PreCMCTick: the CMC demo pawn's tick component; it blocked this group in dry25.
    "demo_game": ("GM_Sandbox", "PC_Sandbox", "AC_VisualOverrideManager", "SandboxCharacter_CMC", "AC_PreCMCTick"),
}
NAMES = tuple(n for g in GROUPS.values() for n in g)
# NOT pruned: SandboxCharacter_Mover_ABP (GASP's Motion Matching chooser
# CHT_PoseSearchDatabases_Relaxed references it; it uses Animations/Ragdoll, so that stays),
# SandboxCharacter_CMC_ABP (our MM driver ABP is a copy of it) and AC_TraversalLogic.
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
# Consolidations (apply only): asset name -> (the GASP asset that takes over its references,
# the only referencer names allowed). The 6000x6000 logo becomes the kit's grid texture.
REPLACE = {"T_GameAnimationSample_Logo": ("T_Grid_Crosses", ("Decal_ProjectLogo",))}
# Classes pruned wherever they sit in GASP (demo maps; nothing references a map).
PRUNE_CLASSES = ("World",)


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


def missing_deps(pkgs, deps_of, exists) -> dict:
    """{pkg: [game packages it depends on that do not exist]}, only for pkgs that have any.
    Engine/script packages are never 'missing' (only /Game/ ones are checked)."""
    out = {}
    for p in sorted(pkgs):
        gone = sorted(d for d in deps_of(p) if d.startswith("/Game/") and not exists(d))
        if gone:
            out[p] = gone
    return out


def plan_replacements(by_name: dict, referencers_of, replace=None) -> dict:
    """{old package: new package} for REPLACE entries whose both ends exist (by asset name)
    and whose old asset is used only by the allowed referencer names (or by nothing)."""
    replace = REPLACE if replace is None else replace
    out = {}
    for old, (new, allowed) in sorted(replace.items()):
        if old not in by_name or new not in by_name or by_name[old] == by_name[new]:
            continue
        allowed_pkgs = {by_name[a] for a in allowed if a in by_name}
        refs = [r for r in referencers_of(by_name[old]) if not r.startswith("/Script/")]
        if all(r in allowed_pkgs for r in refs):
            out[by_name[old]] = by_name[new]
    return out


def gate_groups(groups: dict, outside_of, classes_of, notify_pkgs):
    """Which groups may be deleted. groups: {name: set of target packages}; outside_of(t)
    -> referencers of target t. A referencer that is not in an ALLOWED group is outside;
    it blocks unless fragile() calls it safe. Blocking repeats until stable (a skipped
    group's members become outside referencers for the rest).
    Returns (allowed names sorted, {blocked group: sorted fragile referencers})."""
    allowed = set(groups)
    blocked = {}
    changed = True
    while changed:
        changed = False
        inside = set().union(*(groups[g] for g in allowed)) if allowed else set()
        for g in sorted(allowed):
            refs = {t: outside_of(t) for t in sorted(groups[g])}
            out = outside(refs, inside)
            frag = fragile(out, {p: classes_of(p) for p in out}, notify_pkgs)
            if frag:
                blocked[g] = frag
                allowed.discard(g)
                changed = True
                break
    return sorted(allowed), blocked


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


def _exists(pkg: str) -> bool:
    try:
        return bool(C.registry().get_assets_by_package_name(pkg)) or unreal.EditorAssetLibrary.does_asset_exist(pkg)
    except Exception:  # noqa: BLE001
        return False


def _replace(old: str, new: str, report) -> bool:
    try:
        to = unreal.EditorAssetLibrary.load_asset(new)
        frm = unreal.EditorAssetLibrary.load_asset(old)
        if to is None or frm is None:
            C.warn("replace %s -> %s: could not load both" % (old, new))
            return False
        ok = bool(unreal.EditorAssetLibrary.consolidate_assets(to, [frm]))
        report.setdefault("replaced", []).append({"from": old, "to": new, "ok": ok})
        return ok
    except Exception as exc:  # noqa: BLE001
        C.warn("replace %s -> %s: %s" % (old, new, exc))
        return False


def main():
    C.reset_problems()
    C.scan(("/Game",))  # referencers anywhere in the project, not just GASP
    apply = os.environ.get("ITH_PRUNE_APPLY", "") == "1"
    force = os.environ.get("ITH_PRUNE_FORCE", "") == "1"
    report = {"about": "GASP prune (ANM-11 v3: Mover-only BPs, demo game framework, demo level kit, maps). "
                       "A game by Apoth/TP.",
              "apply": apply, "force": force, "targets": [], "groups": {}, "blocked": {},
              "outside_referencers": {}, "fragile": [], "deleted": [], "failed": []}
    group_of_name = {n: g for g, names in GROUPS.items() for n in names}
    groups = {g: set() for g in list(GROUPS) + ["levels", "maps"]}
    notify_pkgs = set()
    keep_pkgs = set()
    by_name = {}
    for a in _assets_under(GASP):
        name, pkg = str(a.asset_name), str(a.package_name)
        by_name.setdefault(name, pkg)
        if name in group_of_name:
            groups[group_of_name[name]].add(pkg)
        elif _class_of(pkg) in PRUNE_CLASSES and not any(pkg.startswith(f + "/") for f in FOLDERS):
            groups["maps"].add(pkg)
        if name in NOTIFY_NAMES:
            notify_pkgs.add(pkg)
    for folder in FOLDERS:
        for a in _assets_under(folder):
            groups["levels"].add(str(a.package_name))
            if str(a.asset_name) in KEEP:
                keep_pkgs.add(str(a.package_name))

    # The logo goes by consolidation (references re-pointed), not deletion.
    replacements = plan_replacements(by_name, _referencers)
    report["planned_replacements"] = replacements
    report["replace_referencers"] = {by_name[o]: _referencers(by_name[o]) for o in REPLACE if o in by_name}
    for g in groups:
        groups[g] -= set(replacements)
    every = set().union(*groups.values())
    kept = kept_closure(keep_pkgs, every, _dependencies)
    report["kept"] = sorted(kept)
    groups = {g: v - kept for g, v in groups.items() if v - kept}
    report["groups"] = {g: sorted(v) for g, v in sorted(groups.items())}
    targets = sorted(set().union(*groups.values())) if groups else []
    report["targets"] = targets
    if not targets:
        C.log("gasp prune: nothing to prune (already gone?)")

    refs = {t: _referencers(t) for t in targets}
    out = outside(refs, targets)
    report["outside_referencers"] = out
    classes = {p: _class_of(p) for p in out}
    report["outside_classes"] = classes
    allowed, blocked = gate_groups(groups, lambda t: refs.get(t) or _referencers(t),
                                   lambda p: classes.get(p) or _class_of(p), notify_pkgs)
    report["allowed_groups"] = allowed
    report["blocked"] = blocked  # the real gate result, also on a forced run
    if force:
        allowed = sorted(groups)
    report["fragile"] = frag = sorted({p for v in blocked.values() for p in v})
    C.log("gasp prune: %d targets in %d groups; allowed %s; blocked %s"
          % (len(targets), len(groups), allowed, sorted(blocked)))
    for g, ps in sorted(blocked.items()):
        for p in ps:
            C.warn("group %s blocked: fragile referencer %s (%s)" % (g, p, classes.get(p) or _class_of(p) or "unknown class"))

    if apply:
        for old, new in replacements.items():
            _replace(old, new, report)
            if _exists(old):  # consolidation left the package (or a redirector) behind
                C.warn("%s still there after consolidating; deleting it" % old)
                try:
                    unreal.EditorAssetLibrary.delete_asset(old)
                except Exception as exc:  # noqa: BLE001
                    C.warn("delete %s: %s" % (old, exc))
            report.setdefault("replace_gone", {})[old] = not _exists(old)
        doomed = sorted(set().union(*(groups[g] for g in allowed))) if allowed else []
        for t in doomed:
            ok = False
            try:
                ok = bool(unreal.EditorAssetLibrary.delete_asset(t))
            except Exception as exc:  # noqa: BLE001
                C.warn("delete %s: %s" % (t, exc))
            (report["deleted"] if ok else report["failed"]).append(t)
        C.log("gasp prune: deleted %d, failed %d" % (len(report["deleted"]), len(report["failed"])))
        if blocked and not force:
            C.warn("%d group(s) kept back by fragile referencers (see report; ITH_PRUNE_FORCE=1 deletes anyway)"
                   % len(blocked))
        C.scan((GASP,))

    # Diagnostic: GASP packages still depending on packages that are not there.
    left = [str(a.package_name) for a in _assets_under(GASP)]
    report["missing_deps"] = md = missing_deps(left, _dependencies, _exists)
    for p, gone in md.items():
        C.log("depends on missing packages: %s -> %s" % (p, ", ".join(gone)))
    report["problems"] = C.problems()
    path = C.write_report("gasp_prune.json", report)
    C.log("gasp prune report: %s" % path)


if __name__ == "__main__":
    main()
