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
check(set(P.GROUPS["mover"]) == {"BP_AnimNotify_TriggerRagdoll", "BP_NotifyState_OverrideMovementMode",
                                 "SandboxCharacter_Mover_Ragdoll"}, "mover group")
check(set(P.GROUPS["demo_game"]) == {"GM_Sandbox", "PC_Sandbox", "AC_VisualOverrideManager", "SandboxCharacter_CMC",
                                     "AC_PreCMCTick"},
      "demo game group")
check(set(P.NAMES) == set(P.GROUPS["mover"]) | set(P.GROUPS["demo_game"]), "names = groups")
# Never prune what the game uses: the MM driver, the mannequin, its locomotion loops.
for keep in ("/Characters/UEFN_Mannequin/Meshes", "/Characters/UEFN_Mannequin/Animations/Walk",
             "/Blueprints/SandboxCharacter_CMC_ABP", "/MetaHumans"):
    check(not any((P.GASP + keep).startswith(f) for f in P.FOLDERS), "keeps %s" % keep)
check(not any(n in ("SandboxCharacter_CMC_ABP", "SKM_UEFN_Mannequin", "SandboxCharacter_Mover_ABP",
                     "AC_TraversalLogic") for n in P.NAMES),
      "keeps the CMC AnimBP (MM driver source), the mannequin, the Mover ABP and traversal")

check(set(P.NOTIFY_NAMES) == {"BP_AnimNotify_TriggerRagdoll", "BP_NotifyState_OverrideMovementMode"},
      "notify names (only these leave clips safe)")
# v3: logo consolidation, missing deps, maps, per-group gate.
check(P.PRUNE_CLASSES == ("World",), "maps pruned")
names = {"T_GameAnimationSample_Logo": "/G/L/T/Logo", "T_Grid_Crosses": "/G/L/T/Grid", "Decal_ProjectLogo": "/G/L/M/Decal"}
check(P.plan_replacements(names, lambda p: ["/G/L/M/Decal", "/Script/Engine"]) == {"/G/L/T/Logo": "/G/L/T/Grid"},
      "logo -> grid when only the decal uses it")
check(P.plan_replacements(names, lambda p: []) == {"/G/L/T/Logo": "/G/L/T/Grid"}, "unused logo -> grid")
check(P.plan_replacements(names, lambda p: ["/G/L/M/Decal", "/Game/Other/UI"]) == {}, "other user: no replacement")
check(P.plan_replacements({"T_GameAnimationSample_Logo": "/G/L/T/Logo"}, lambda p: []) == {}, "no grid: none")
check(P.plan_replacements({}, lambda p: []) == {}, "already gone")
deps2 = {"/Game/I/GM": ["/Game/Blueprints/SandboxCharacter_Mover", "/Game/I/PC", "/Script/Engine"],
         "/Game/I/PC": ["/Game/I/GM"]}
have = {"/Game/I/GM", "/Game/I/PC"}
check(P.missing_deps(["/Game/I/PC", "/Game/I/GM"], lambda p: deps2.get(p, []), lambda p: p in have)
      == {"/Game/I/GM": ["/Game/Blueprints/SandboxCharacter_Mover"]}, "missing deps only /Game ones")

# Gate: demo_game is used by an outside AnimBP -> blocked; mover is used only by a clip
# carrying a notify -> allowed; levels is used by a demo_game member -> once demo_game is
# blocked, that member is outside -> levels blocked too.
groups = {"mover": {"/G/N", "/G/Rag"}, "demo_game": {"/G/GM", "/G/CMC"}, "levels": {"/G/L/Kit"}}
refs3 = {"/G/N": ["/G/Clip"], "/G/Rag": [], "/G/GM": ["/G/CMC"], "/G/CMC": ["/Game/X/ABP"], "/G/L/Kit": ["/G/CMC"]}
cls3 = {"/G/Clip": "AnimMontage", "/Game/X/ABP": "AnimBlueprint", "/G/CMC": "Blueprint"}
allowed, blocked = P.gate_groups(groups, lambda t: refs3.get(t, []), lambda p: cls3.get(p, ""), {"/G/N"})
check(allowed == ["mover"], "gate allowed: %s" % allowed)
check(blocked == {"demo_game": ["/Game/X/ABP"], "levels": ["/G/CMC"]}, "gate blocked: %s" % blocked)
# Nothing outside: all go; references inside the doomed set don't block.
allowed, blocked = P.gate_groups({"a": {"/G/A"}, "b": {"/G/B"}}, lambda t: {"/G/A": ["/G/B"]}.get(t, []),
                                 lambda p: "Blueprint", set())
check(allowed == ["a", "b"] and blocked == {}, "inside refs: %s %s" % (allowed, blocked))
check(P.gate_groups({}, lambda t: [], lambda p: "", set()) == ([], {}), "no groups")

print("test_prune: all passed" if not fails else "%d failed" % fails)
sys.exit(1 if fails else 0)
