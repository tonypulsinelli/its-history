"""Offline checks for ith_anim_prune_gasp.py (ANM-11; no Unreal needed).
Run: python3 -I SourceArt/Animation/Tools/tests/test_prune.py
It's History, a game by Apoth/TP."""
import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Editor"))
sys.modules.setdefault("unreal", types.ModuleType("unreal"))
import ith_anim_prune_gasp as P  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print("FAIL", what)


check(P.pkg_of("/Game/A/B.B") == "/Game/A/B" and P.pkg_of("/Game/A/B") == "/Game/A/B", "pkg_of")
refs = {"/Game/G/T1": ["/Game/G/T2", "/Game/X/Montage", "/Script/Engine"],
        "/Game/G/T2": ["/Game/X/Montage", "/Game/X/ABP"]}
out = P.outside(refs, ["/Game/G/T1", "/Game/G/T2"])
check(out == {"/Game/X/ABP": ["/Game/G/T2"], "/Game/X/Montage": ["/Game/G/T1", "/Game/G/T2"]}, "outside: %s" % out)
cls = {"/Game/X/ABP": "AnimBlueprint", "/Game/X/Montage": "AnimMontage"}
# T1 is a notify BP, T2 a Ragdoll sequence: the montage uses both -> it would lose animation -> blocks.
check(P.fragile(out, cls, ["/Game/G/T1"]) == ["/Game/X/ABP", "/Game/X/Montage"], "clip using a sequence blocks")
check(P.fragile({"/Game/X/Montage": ["/Game/G/T1"]}, cls, ["/Game/G/T1"]) == [], "clip carrying only the notify is safe")
check(P.fragile({"/Game/__ExternalActors__/A": ["/Game/G/T2"]}, {}, []) == ["/Game/__ExternalActors__/A"],
      "unknown class blocks")
check(P.fragile({"/Game/X/Lvl": ["/Game/G/T2"]}, {"/Game/X/Lvl": "World"}, []) == ["/Game/X/Lvl"], "level blocks")
check(all(f.startswith(P.GASP + "/") for f in P.FOLDERS), "folders stay inside GASP")
check(set(P.NAMES) == {"BP_AnimNotify_TriggerRagdoll", "BP_NotifyState_OverrideMovementMode",
                        "SandboxCharacter_Mover_Ragdoll"}, "names")
# Never prune what the game uses: the MM driver, the mannequin, its locomotion loops.
for keep in ("/Characters/UEFN_Mannequin/Meshes", "/Characters/UEFN_Mannequin/Animations/Walk",
             "/Blueprints/SandboxCharacter_CMC_ABP", "/MetaHumans"):
    check(not any((P.GASP + keep).startswith(f) for f in P.FOLDERS), "keeps %s" % keep)
check(not any(n in ("SandboxCharacter_CMC", "SandboxCharacter_CMC_ABP", "SKM_UEFN_Mannequin") for n in P.NAMES),
      "keeps the CMC character, its ABP and the mannequin")

check(set(P.NOTIFY_NAMES) == {"BP_AnimNotify_TriggerRagdoll", "BP_NotifyState_OverrideMovementMode"},
      "notify names (only these leave clips safe)")
# v3: repair, replace, missing deps, maps.
check(P.REPAIR_NULL == {"GM_Sandbox": ("default_pawn_class",)}, "GM_Sandbox pawn class repair")
check(P.PRUNE_CLASSES == ("World",), "maps pruned")
names = {"T_GameAnimationSample_Logo": "/G/L/T/Logo", "T_Grid_Crosses": "/G/L/T/Grid"}
check(P.plan_replacements(names) == {"/G/L/T/Logo": "/G/L/T/Grid"}, "logo -> grid")
check(P.plan_replacements({"T_GameAnimationSample_Logo": "/G/L/T/Logo"}) == {}, "no grid: no replacement")
check(P.plan_replacements({}) == {}, "already gone")
deps2 = {"/Game/I/GM": ["/Game/Blueprints/SandboxCharacter_Mover", "/Game/I/PC", "/Script/Engine"],
         "/Game/I/PC": ["/Game/I/GM"]}
have = {"/Game/I/GM", "/Game/I/PC"}
check(P.missing_deps(["/Game/I/PC", "/Game/I/GM"], lambda p: deps2.get(p, []), lambda p: p in have)
      == {"/Game/I/GM": ["/Game/Blueprints/SandboxCharacter_Mover"]}, "missing deps only /Game ones")
check("GM_Sandbox" not in P.NAMES and "PC_Sandbox" not in P.NAMES, "GM/PC repaired or kept, never pruned")
check("LevelBlock_Traversable" in P.KEEP and "LevelBlock_Traversable" not in P.NAMES, "traversal block kept")
check("SandboxCharacter_CMC" not in P.NAMES and "AC_TraversalLogic" not in P.NAMES, "CMC sample + traversal kept")
check("SandboxCharacter_Mover_ABP" not in P.NAMES and "AC_VisualOverrideManager" not in P.NAMES,
      "MM chooser's Mover ABP and the CMC's visual override manager kept")
check(not any("Ragdoll" in f for f in P.FOLDERS), "Ragdoll anims kept (the Mover ABP uses them)")
deps = {"/G/L/Trav": ["/G/L/Block", "/Engine/X"], "/G/L/Block": ["/G/L/Mat", "/G/L/Trav"], "/G/L/Mat": [],
        "/G/L/Logo": []}
kept = P.kept_closure({"/G/L/Trav"}, ["/G/L/Trav", "/G/L/Block", "/G/L/Mat", "/G/L/Logo"], lambda p: deps.get(p, []))
check(kept == {"/G/L/Trav", "/G/L/Block", "/G/L/Mat"}, "keep closure: %s" % kept)
check(P.kept_closure(set(), ["/G/L/Logo"], lambda p: []) == set(), "empty keep")
print("test_prune: all passed" if not fails else "%d failed" % fails)
sys.exit(1 if fails else 0)
