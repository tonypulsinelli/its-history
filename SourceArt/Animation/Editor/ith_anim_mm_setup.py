"""ith_anim_mm_setup -- ANM-03: Motion Matching locomotion on our MetaHumans,
from Epic's Game Animation Sample (GASP) content already migrated to
/Game/ItsHistory/Animation/GASP.

It's History, a game by Apoth/TP. Animation studio.
*** UNTESTED IN UE until the PC runner logs a pass.

How GASP drives a MetaHuman: the mannequin AnimBP (SandboxCharacter_CMC_ABP,
Motion Matching over the Pose Search databases) runs on a hidden UEFN mannequin,
and the visible MetaHuman body runs a small retarget AnimBP whose AnimGraph is
"Retarget Pose From Mesh" (Use Attached Parent, IK Retargeter
RTG_UEFN_to_Metahuman_nrw/_ovw). UIHLocomotionComponent (C++) does the
hidden-driver half; this script gets the AnimBPs ready.

What it does (read-mostly, idempotent):
  1. Logs what GASP brought: AnimBlueprints (class, target skeleton), the
     character Blueprints GASP used for MetaHumans/retargeted characters if any
     came across, Pose Search databases and schemas by skeleton, retargeters,
     the driver mannequin mesh and the MetaHuman body mesh.
  2. Under /Game/ItsHistory/Animation/MM/ (ours) duplicates
       SandboxCharacter_CMC_ABP            -> ABP_IH_MM_Driver
       GASP's runtime retarget AnimBP      -> ABP_IH_MM_MetaHumanRetarget
     when the source exists and the copy doesn't. Existing copies are kept.
     GASP's originals are never modified or saved.
  3. Records precisely what is missing (report "missing") instead of crashing,
     including the manual pawn-interface step (BPI_SandboxCharacter_Pawn) when
     the driver AnimBP uses it, and which IK Retargeter the retarget copy uses.

Run on the PC runner: run_script ith_anim_mm_setup. Report: logs\\Animation\\mm_setup.json.
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:  # run directly with -script=, not through a runner entry
    sys.path.insert(0, HERE)

import ith_anim_common as C  # noqa: E402

unreal = C.unreal

ROOTS = ("/Game", "/MetaHumanCharacter", "/MetaHuman")
GASP_ROOT = C.CONTENT_ROOT + "/GASP"
MM_ROOT = C.CONTENT_ROOT + "/MM"

# Inputs (GASP, as migrated) and MetaHuman assets.
DRIVER_ABP = GASP_ROOT + "/Blueprints/SandboxCharacter_CMC_ABP"
DRIVER_MESH = GASP_ROOT + "/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin"
RETARGETERS = (
    GASP_ROOT + "/MetaHumans/Common/Common/Rigs/RTG_UEFN_to_Metahuman_nrw",
    GASP_ROOT + "/MetaHumans/Common/Common/Rigs/RTG_UEFN_to_Metahuman_ovw",
    GASP_ROOT + "/MetaHumans/Common/Common/RTG_metahuman",
)
IK_RIGS = (GASP_ROOT + "/MetaHumans/Common/Common/IK_metahuman",)
BODY_MESH = "/MetaHumanCharacter/Body/IdentityTemplate/SKM_Body"
MH_SKELETON = "/MetaHumanCharacter/Female/Medium/NormalWeight/Body/metahuman_base_skel"

# Outputs (ours). UIHLocomotionComponent's defaults name these (tests check they agree).
OUT_DRIVER = MM_ROOT + "/ABP_IH_MM_Driver"
OUT_RETARGET = MM_ROOT + "/ABP_IH_MM_MetaHumanRetarget"

# GASP's AnimBP reads gait/stance/overlay from the pawn through this Blueprint
# interface (Get_PropertiesForAnimation). AIHCharacter is C++ and cannot implement it.
PAWN_INTERFACE = "BPI_SandboxCharacter_Pawn"
MANUAL_PAWN_INTERFACE = (
    "The driver AnimBP reads gait/stance/overlay from the pawn through the Blueprint interface "
    "%s (Get_PropertiesForAnimation); AIHCharacter (C++) does not implement it, so the driver "
    "gets the interface defaults. Do once by hand: create a Blueprint subclass of AIHCharacter "
    "(e.g. %s/BP_IH_MMCharacter), Class Settings > Implemented Interfaces > add %s, implement "
    "Get_PropertiesForAnimation returning Gait from the IHAnimRouter component's "
    "GetAnimState().DesiredSpeedCmS (walk below ~250 cm/s, run above), Stance = Stand, Overlay = Default; "
    "register it in the UIHCharacterKit for the life stages that use Motion Matching."
    % (PAWN_INTERFACE, MM_ROOT, PAWN_INTERFACE)
)

MANUAL_RETARGET_ABP = (
    "No runtime retarget AnimBlueprint came across with GASP. Build it by hand once: "
    "Content Browser > %s > Animation Blueprint on skeleton metahuman_base_skel (%s), name %s. "
    "AnimGraph: 'Retarget Pose From Mesh' (Use Attached Parent = true, IK Retargeter Asset = "
    "RTG_UEFN_to_Metahuman_nrw) -> Output Pose. Compile, save, re-run this script "
    "(or re-migrate GASP's Blueprints/RetargetedCharacters folder, which holds GASP's own)."
    % (MM_ROOT, MH_SKELETON, OUT_RETARGET.rsplit("/", 1)[-1])
)


# ---- Pure helpers (unit-tested offline) --------------------------------------

def object_path(package: str) -> str:
    """/A/B/Name -> /A/B/Name.Name (what LoadObject / soft object paths want)."""
    leaf = package.rsplit("/", 1)[-1]
    return "%s.%s" % (package, leaf)


def class_path(package: str) -> str:
    """/A/B/ABP_X -> /A/B/ABP_X.ABP_X_C (a Blueprint's generated class)."""
    return object_path(package) + "_C"


def package_of(path_or_tag: str) -> str:
    """Package path from a soft path, object path or registry tag value
    (/Script/Engine.Skeleton'/A/B.B' -> /A/B). '' for None/empty."""
    v = (path_or_tag or "").strip().strip('"')
    if "'" in v:
        v = v.split("'")[1]
    v = v.split(".")[0]
    return "" if v in ("", "None") else v


def copy_action(source_exists: bool, dest_exists: bool) -> str:
    """kept: our copy is already there (never overwritten); duplicate: make it;
    missing: nothing to copy from."""
    if dest_exists:
        return "kept"
    return "duplicate" if source_exists else "missing"


def retarget_abp_candidates(rows, want_skeleton: str = MH_SKELETON):
    """rows: [(AnimBlueprint package, target skeleton tag)]. The ones that look
    like a runtime retarget AnimBP (name says 'retarget'), best first: on the
    MetaHuman skeleton, then template AnimBPs (no skeleton), then others; GASP's
    own before anything else; our own outputs (under MM_ROOT) are never sources.
    Returns [(package, skeleton package)]."""
    want = package_of(want_skeleton)
    out = []
    for pkg, sk in rows:
        leaf = pkg.rsplit("/", 1)[-1].lower()
        if pkg.startswith(MM_ROOT + "/") or "retarget" not in leaf:
            continue
        out.append((pkg, package_of(sk)))

    def rank(item):
        pkg, sk = item
        return (0 if sk == want else 1 if sk == "" else 2,
                0 if pkg.startswith(GASP_ROOT + "/") else 1,
                0 if "metahuman" in pkg.lower() else 1,
                len(pkg), pkg)
    out.sort(key=rank)
    return out


def looks_like_character_bp(package: str, parent_tag: str) -> bool:
    """Character Blueprints worth logging: GASP's sandbox characters and any
    MetaHuman / retargeted character Blueprint."""
    leaf = package.rsplit("/", 1)[-1].lower()
    parent = (parent_tag or "").lower()
    named = any(k in leaf for k in ("sandbox", "cbp_", "bp_metahuman", "retarget")) or "/metahumans/" in package.lower()
    return named and ("character" in parent or "pawn" in parent or "sandbox" in parent or parent == "")


def interface_refs(deps, name: str = PAWN_INTERFACE):
    """Dependency package paths that name the interface (leaf match), sorted."""
    return sorted(d for d in deps if d.rsplit("/", 1)[-1] == name)


def retargeter_refs(deps):
    """Dependency package paths that look like IK Retargeters (RTG_ leaf), sorted."""
    return sorted(d for d in deps if d.rsplit("/", 1)[-1].startswith("RTG_"))


def saved_action(saved, exists_after: bool) -> str:
    """After duplicate_asset + save_asset: 'duplicated' only when the save said yes
    and the copy is really there; else 'save_failed'."""
    return "duplicated" if (saved is not False and exists_after) else "save_failed"


def count_by(values):
    out = {}
    for v in values:
        k = v or "?"
        out[k] = out.get(k, 0) + 1
    return dict(sorted(out.items()))


# ---- Editor ------------------------------------------------------------------

def _exists(pkg: str) -> bool:
    try:
        return bool(unreal.EditorAssetLibrary.does_asset_exist(pkg))
    except Exception as exc:  # noqa: BLE001
        C.warn("does_asset_exist %s: %s" % (pkg, exc))
        return False


def _deps_of(pkg: str):
    """Hard + soft package dependencies of an asset (registry), as package paths."""
    out = []
    for soft in (False, True):
        try:
            opts = unreal.AssetRegistryDependencyOptions(
                include_soft_package_references=soft,
                include_hard_package_references=not soft,
                include_searchable_names=False,
                include_soft_management_references=False,
                include_hard_management_references=False,
            )
            out += [str(d) for d in (C.registry().get_dependencies(pkg, opts) or [])]
        except Exception as exc:  # noqa: BLE001
            C.warn("dependencies of %s: %s" % (pkg, exc))
    return sorted(set(out))


def _prop(obj, name):
    try:
        return obj.get_editor_property(name)
    except Exception:  # noqa: BLE001
        return None


def _path(obj) -> str:
    return obj.get_path_name() if obj is not None and hasattr(obj, "get_path_name") else ""


def _skeleton_of_mesh(pkg: str) -> str:
    if not _exists(pkg):
        return ""
    try:
        mesh = unreal.EditorAssetLibrary.load_asset(pkg)
    except Exception as exc:  # noqa: BLE001
        C.warn("load %s: %s" % (pkg, exc))
        return ""
    sk = _prop(mesh, "skeleton")
    if sk is None and hasattr(mesh, "get_skeleton"):
        try:
            sk = mesh.get_skeleton()
        except Exception:  # noqa: BLE001
            sk = None
    return package_of(_path(sk))


def _anim_blueprints(report):
    rows = []
    try:
        assets = C.assets_of("/Script/Engine", "AnimBlueprint", ROOTS)
    except Exception as exc:  # noqa: BLE001
        C.warn("query AnimBlueprint: %s" % exc)
        return rows
    listed = []
    for a in assets:
        pkg = str(a.package_name)
        sk = C.tag(a, "TargetSkeleton")
        rows.append((pkg, sk))
        if pkg.startswith(GASP_ROOT + "/") or "retarget" in pkg.lower():
            listed.append({"package": pkg, "class": class_path(pkg), "target_skeleton": package_of(sk),
                           "parent": C.tag(a, "ParentClass") or C.tag(a, "NativeParentClass")})
    report["anim_blueprints"] = sorted(listed, key=lambda r: r["package"])[:200]
    report["anim_blueprint_count"] = len(assets)
    for r in report["anim_blueprints"]:
        C.log("AnimBP %s (skeleton %s)" % (r["package"], r["target_skeleton"] or "template/none"))
    return rows


def _character_blueprints(report):
    out = []
    try:
        assets = C.assets_of("/Script/Engine", "Blueprint", ROOTS)
    except Exception as exc:  # noqa: BLE001
        C.warn("query Blueprint: %s" % exc)
        assets = []
    for a in assets:
        pkg = str(a.package_name)
        parent = C.tag(a, "ParentClass") or C.tag(a, "NativeParentClass")
        if looks_like_character_bp(pkg, parent):
            out.append({"package": pkg, "parent": parent})
    out.sort(key=lambda r: r["package"])
    report["character_blueprints"] = out[:100]
    if not out:
        C.log("no GASP/MetaHuman character Blueprint came across (expected: SandboxCharacter_Mover was not migrated)")
    for r in out[:100]:
        C.log("character BP %s (parent %s)" % (r["package"], r["parent"]))


def _schema_skeletons(schema):
    """Skeleton packages a PoseSearchSchema samples (5.4+: 'skeletons' roled list; older: 'skeleton')."""
    out = []
    roled = _prop(schema, "skeletons")
    if roled:
        for r in roled:
            sk = _prop(r, "skeleton")
            if sk is not None:
                out.append(package_of(_path(sk)))
    sk = _prop(schema, "skeleton")
    if sk is not None:
        out.append(package_of(_path(sk)))
    return sorted(set(out))


def _pose_search(report):
    entry = {}
    for cls in ("PoseSearchSchema", "PoseSearchDatabase"):
        try:
            entry[cls] = C.assets_of("/Script/PoseSearch", cls, ROOTS)
        except Exception as exc:  # noqa: BLE001
            C.warn("query %s: %s" % (cls, exc))
            entry[cls] = []
    schema_skel = {}
    for a in entry["PoseSearchSchema"]:
        pkg = str(a.package_name)
        try:
            schema_skel[pkg] = _schema_skeletons(a.get_asset())
        except Exception as exc:  # noqa: BLE001
            C.warn("schema %s: %s" % (pkg, exc))
            schema_skel[pkg] = []
    db_skel = []
    db_schemas = []
    for a in entry["PoseSearchDatabase"]:
        try:
            schema = _prop(a.get_asset(), "schema")
        except Exception as exc:  # noqa: BLE001
            C.warn("database %s: %s" % (a.package_name, exc))
            schema = None
        spkg = package_of(_path(schema))
        db_schemas.append(spkg)
        db_skel.append(",".join(schema_skel.get(spkg) or _schema_skeletons(schema) if schema is not None else []))
    report["pose_search"] = {
        "schemas": len(entry["PoseSearchSchema"]),
        "databases": len(entry["PoseSearchDatabase"]),
        "schema_skeletons": schema_skel,
        "databases_by_schema": count_by(db_schemas),
        "databases_by_skeleton": count_by(db_skel),
        "databases_outside_gasp": sorted(str(a.package_name) for a in entry["PoseSearchDatabase"]
                                         if not str(a.package_name).startswith(GASP_ROOT + "/"))[:50],
    }
    C.log("Pose Search: %d schemas, %d databases; by skeleton %s"
          % (len(entry["PoseSearchSchema"]), len(entry["PoseSearchDatabase"]), report["pose_search"]["databases_by_skeleton"]))


def _retargeters(report):
    out = {}
    for pkg in RETARGETERS + IK_RIGS:
        row = {"exists": _exists(pkg)}
        if row["exists"] and "/RTG_" in pkg and hasattr(unreal, "IKRetargeterController"):
            try:
                ctl = unreal.IKRetargeterController.get_controller(unreal.EditorAssetLibrary.load_asset(pkg))
                for side in ("SOURCE", "TARGET"):
                    if hasattr(ctl, "get_ik_rig") and hasattr(unreal, "RetargetSourceOrTarget"):
                        row["ik_rig_" + side.lower()] = _path(ctl.get_ik_rig(getattr(unreal.RetargetSourceOrTarget, side)))
            except Exception as exc:  # noqa: BLE001
                row["error"] = str(exc)
        if not row["exists"]:
            C.warn("missing %s" % pkg)
        out[pkg] = row
    report["retargeters"] = out


def _duplicate(src: str, dst: str, label: str, report):
    action = copy_action(bool(src) and _exists(src), _exists(dst))
    row = {"source": src, "dest": dst, "action": action, "class": class_path(dst)}
    if action == "duplicate":
        try:
            if hasattr(unreal.EditorAssetLibrary, "make_directory"):
                unreal.EditorAssetLibrary.make_directory(MM_ROOT)
            made = unreal.EditorAssetLibrary.duplicate_asset(src, dst)
            if made is None:
                raise RuntimeError("duplicate_asset returned None")
            # Save only the new copy: the source (GASP's original) is never saved.
            saved = unreal.EditorAssetLibrary.save_asset(dst, only_if_is_dirty=False)
            row["action"] = saved_action(saved, _exists(dst))
            if row["action"] == "duplicated":
                C.log("%s: duplicated %s -> %s" % (label, src, dst))
            else:
                C.warn("%s: duplicated %s -> %s but save_asset returned %r / not on disk; not counted as ready"
                       % (label, src, dst, saved))
        except Exception as exc:  # noqa: BLE001
            row["action"] = "failed"
            row["error"] = str(exc)
            C.warn("%s: duplicate %s -> %s failed: %s" % (label, src, dst, exc))
    elif action == "kept":  # copy_action saw does_asset_exist(dst)
        C.log("%s: %s already exists, kept" % (label, dst))
    report["outputs"][label] = row
    return row


def main():
    C.reset_problems()
    C.scan(ROOTS)
    report = {"about": "ANM-03 Motion Matching setup. A game by Apoth/TP.",
              "inputs": {}, "outputs": {}, "missing": []}

    driver_skel = _skeleton_of_mesh(DRIVER_MESH)
    body_skel = _skeleton_of_mesh(BODY_MESH)
    report["inputs"] = {
        "driver_abp": {"package": DRIVER_ABP, "exists": _exists(DRIVER_ABP), "class": class_path(DRIVER_ABP)},
        "driver_mesh": {"package": DRIVER_MESH, "exists": _exists(DRIVER_MESH), "skeleton": driver_skel},
        "body_mesh": {"package": BODY_MESH, "exists": _exists(BODY_MESH), "skeleton": body_skel},
    }
    for k, v in report["inputs"].items():
        C.log("%s: %s" % (k, v))
        if not v["exists"]:
            report["missing"].append("%s %s" % (k, v["package"]))
            C.warn("missing %s %s" % (k, v["package"]))
    if body_skel and body_skel != MH_SKELETON:
        C.warn("body mesh skeleton is %s, expected %s" % (body_skel, MH_SKELETON))

    rows = _anim_blueprints(report)
    _character_blueprints(report)
    _pose_search(report)
    _retargeters(report)

    # Driver: our own copy of the mannequin AnimBP, so we can tune it without touching GASP's.
    drow = _duplicate(DRIVER_ABP if report["inputs"]["driver_abp"]["exists"] else "", OUT_DRIVER, "driver_abp", report)

    # Pawn interface: does the driver AnimBP (our copy, else GASP's) read the pawn through it?
    driver_pkg = OUT_DRIVER if drow["action"] in ("kept", "duplicated") else (
        DRIVER_ABP if report["inputs"]["driver_abp"]["exists"] else "")
    refs = interface_refs(_deps_of(driver_pkg)) if driver_pkg else []
    report["pawn_interface"] = {"interface": PAWN_INTERFACE, "driver_abp": driver_pkg,
                                "referenced_by_driver": bool(refs), "references": refs,
                                "implemented_by_AIHCharacter": False}
    if refs:
        # Not blocking: the interface defaults are Gait=Walk, Stance=Stand, which is what
        # townsfolk do (velocity still comes from the CharacterMovementComponent). Running
        # needs the Blueprint subclass below; it is a note, not a reason to stay off.
        C.log("driver AnimBP %s uses %s; AIHCharacter does not implement it, so gait/stance use the "
              "interface defaults (walk, stand). For runs: %s" % (driver_pkg, PAWN_INTERFACE, MANUAL_PAWN_INTERFACE))
        report.setdefault("notes", []).append(MANUAL_PAWN_INTERFACE)
    elif driver_pkg:
        C.log("driver AnimBP %s does not reference %s" % (driver_pkg, PAWN_INTERFACE))

    # Retarget AnimBP for the MetaHuman body.
    cands = retarget_abp_candidates(rows)
    report["retarget_abp_candidates"] = [{"package": p, "target_skeleton": s} for p, s in cands]
    src = cands[0][0] if cands else ""
    if src and cands[0][1] not in ("", MH_SKELETON):
        C.warn("retarget AnimBP %s targets %s, not the MetaHuman skeleton: retarget it to %s after the copy"
               % (src, cands[0][1], MH_SKELETON))
    row = _duplicate(src, OUT_RETARGET, "retarget_abp", report)
    if row["action"] == "missing":
        report["missing"].append(MANUAL_RETARGET_ABP)
        C.warn(MANUAL_RETARGET_ABP)
    elif row["action"] in ("kept", "duplicated"):
        rtgs = retargeter_refs(_deps_of(OUT_RETARGET))
        row["ik_retargeters"] = rtgs
        if rtgs:
            C.log("retarget AnimBP %s uses %s" % (OUT_RETARGET, ", ".join(rtgs)))
        else:
            C.warn("retarget AnimBP %s references no IK Retargeter (RTG_*): set Retarget Pose From Mesh's "
                   "IK Retargeter Asset to RTG_UEFN_to_Metahuman_nrw" % OUT_RETARGET)

    report["component_defaults"] = {
        "DriverMesh": object_path(DRIVER_MESH),
        "DriverAnimClass": class_path(OUT_DRIVER),
        "DriverAnimClass (fallback, logged)": class_path(DRIVER_ABP),
        "BodyAnimClass": class_path(OUT_RETARGET),
        "BodyMesh": object_path(BODY_MESH),
    }
    report["ready"] = not report["missing"] and all(
        report["outputs"].get(k, {}).get("action") in ("kept", "duplicated") for k in ("driver_abp", "retarget_abp"))
    report["problems"] = C.problems()
    path = C.write_report("mm_setup.json", report)
    C.log("mm_setup written to %s (ready=%s, %d problems)" % (path, report["ready"], len(C.problems())))


if __name__ == "__main__":
    main()
