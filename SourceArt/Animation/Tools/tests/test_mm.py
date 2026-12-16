"""Offline checks for ith_anim_mm_setup.py (ANM-03 Motion Matching; no Unreal needed).
Run: python3 -I SourceArt/Animation/Tools/tests/test_mm.py
It's History, a game by Apoth/TP."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Editor"))
import ith_anim_mm_setup as M  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print("FAIL", what)


check(M.object_path("/A/B/SKM_X") == "/A/B/SKM_X.SKM_X", "object path")
check(M.class_path("/A/B/ABP_X") == "/A/B/ABP_X.ABP_X_C", "blueprint class path")
check(M.package_of("/Script/Engine.Skeleton'/A/B/sk.sk'") == "/A/B/sk", "package from a registry tag")
check(M.package_of("/A/B/sk.sk") == "/A/B/sk", "package from an object path")
check(M.package_of("None") == "" and M.package_of("") == "" and M.package_of(None) == "", "None/empty tags")

check(M.copy_action(True, True) == "kept", "an existing copy is kept (idempotent)")
check(M.copy_action(False, True) == "kept", "kept even when the source went away")
check(M.copy_action(True, False) == "duplicate", "copy when only the source exists")
check(M.copy_action(False, False) == "missing", "nothing to copy from")

SK = M.MH_SKELETON
rows = [
    ("/Game/ItsHistory/Animation/GASP/Blueprints/SandboxCharacter_CMC_ABP", "/G/SK_UEFN.SK_UEFN"),
    ("/Game/Other/ABP_SomeRetarget", "/Script/Engine.Skeleton'/G/SK_UEFN.SK_UEFN'"),
    ("/Game/ItsHistory/Animation/GASP/Blueprints/RetargetedCharacters/ABP_GenericRetarget", ""),
    ("/Game/Elsewhere/ABP_MH_Retarget", SK + ".metahuman_base_skel"),
    (M.MM_ROOT + "/ABP_IH_MM_MetaHumanRetarget", SK + ".metahuman_base_skel"),
    ("/MetaHumanCharacter/Body/ABP_Body_PostProcess", SK + ".metahuman_base_skel"),
]
c = M.retarget_abp_candidates(rows)
names = [p for p, _ in c]
check(names[0] == "/Game/Elsewhere/ABP_MH_Retarget", "MetaHuman-skeleton retarget AnimBP first: %s" % names)
check(names[1].endswith("ABP_GenericRetarget"), "then template (no skeleton) AnimBPs: %s" % names)
check(names[-1] == "/Game/Other/ABP_SomeRetarget", "other skeletons last: %s" % names)
check(not any(p.startswith(M.MM_ROOT + "/") for p in names), "our own outputs are never a source")
check(not any("PostProcess" in p for p in names), "a post-process AnimBP is not a retarget AnimBP")
check(not any("SandboxCharacter_CMC_ABP" in p for p in names), "the driver AnimBP is not a retarget AnimBP")
check(M.retarget_abp_candidates([]) == [], "none found")
check(M.retarget_abp_candidates([("/Game/A/ABP_Retarget_B", ""), ("/Game/ItsHistory/Animation/GASP/X/ABP_Retarget_A", "")])[0][0]
      .startswith(M.GASP_ROOT), "GASP's own first on a tie")

check(M.looks_like_character_bp("/Game/ItsHistory/Animation/GASP/Blueprints/CBP_SandboxCharacter", "/Script/Engine.Character"),
      "GASP sandbox character")
check(not M.looks_like_character_bp("/Game/ItsHistory/Animation/GASP/Blueprints/BP_Door", "/Script/Engine.Actor"),
      "unrelated Blueprint")
check(not M.looks_like_character_bp("/Game/X/CBP_Widget", "/Script/UMG.UserWidget"), "widget with a matching name")
deps = ["/Game/ItsHistory/Animation/GASP/Blueprints/Interfaces/BPI_SandboxCharacter_Pawn",
        "/Game/ItsHistory/Animation/GASP/Blueprints/BPI_SandboxCharacter_PawnX", "/Script/Engine"]
check(M.interface_refs(deps) == [deps[0]], "pawn interface found by exact leaf")
check(M.interface_refs([]) == [], "no interface reference")
check(M.retargeter_refs(["/G/Rigs/RTG_UEFN_to_Metahuman_nrw", "/G/Rigs/IK_metahuman"]) == ["/G/Rigs/RTG_UEFN_to_Metahuman_nrw"],
      "IK Retargeter references")
check(M.saved_action(True, True) == "duplicated", "saved and on disk")
check(M.saved_action(False, True) == "save_failed", "save_asset returned False")
check(M.saved_action(True, False) == "save_failed", "not on disk after save")
check(M.saved_action(None, True) == "duplicated", "older API returning None, copy exists")
check(M.MANUAL_PAWN_INTERFACE.count(M.PAWN_INTERFACE) >= 2 and "DesiredSpeedCmS" in M.MANUAL_PAWN_INTERFACE,
      "manual pawn-interface step names the interface and the speed source")
check(M.count_by(["a", "b", "a", ""]) == {"?": 1, "a": 2, "b": 1}, "count_by")

for p in (M.DRIVER_ABP, M.DRIVER_MESH, M.OUT_DRIVER, M.OUT_RETARGET):
    check(p.startswith(M.GASP_ROOT + "/") or p.startswith(M.MM_ROOT + "/"), "asset under our Animation folder: " + p)
check(M.MANUAL_RETARGET_ABP.count("Retarget Pose From Mesh") == 1, "manual steps name the node")

# The C++ component's default soft paths must match what this script makes.
cpp = os.path.join(REPO, "Game", "Source", "ItsHistoryAnimation", "Private", "IHLocomotionComponent.cpp")
with open(cpp, "r", encoding="utf-8") as f:
    src = f.read()
for want in (M.object_path(M.DRIVER_MESH), M.class_path(M.OUT_DRIVER), M.class_path(M.DRIVER_ABP),
             M.class_path(M.OUT_RETARGET), M.object_path(M.BODY_MESH)):
    check('"%s"' % want in src, "IHLocomotionComponent.cpp default names " + want)
check('TEXT("ih.anim.mm"), 0' in src, "ih.anim.mm defaults to 0 (off)")
check("kDriverAnimClass = TEXT(\"%s\")" % M.class_path(M.OUT_DRIVER) in src, "C++ driver default is our copy")
check('MakeUniqueObjectName' in src, "driver gets a unique name")

launcher = os.path.join(REPO, "Game", "Scripts", "ith_anim_mm_setup.py")
check(os.path.isfile(launcher), "runner entry exists")

if fails:
    print("%d FAILED" % fails)
    sys.exit(1)
print("test_mm: all passed")
