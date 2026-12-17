"""Offline checks for the UAL map and import helpers (no Unreal).
Run: python3 -I SourceArt/Animation/Tools/tests/test_ual.py
It's History, a game by Apoth/TP."""
import csv
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Editor"))
import ith_anim_common as C  # noqa: E402
import ith_anim_import_ual as U  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print("FAIL", what)


src = {r["id"]: r for r in csv.DictReader(open(os.path.join(REPO, "Data", "Animation", "sources.csv")))}
stages = {r["id"]: set(r["stages"].split("|"))
          for r in csv.DictReader(open(os.path.join(REPO, "Data", "Characters", "animations.csv")))}
rows = U.load_map()
probs = U.validate_map(rows, src, stages)
check(probs == [], "shipped ual_map.csv is valid: %s" % probs)
check(list(rows[0].keys()) == ["row", "role", "ual_clip", "in_place", "notes"], "columns: %s" % list(rows[0].keys()))
mapped = {r["row"] for r in rows}
need = {k for k, v in src.items() if v["primary"] == "ual" and v["priority"] == "P0"}
check(need and need <= mapped, "P0 rows with ual as primary are mapped: missing %s" % sorted(need - mapped))
check({k for k, v in src.items() if v["primary"] == "ual"} <= mapped, "every ual-primary row is mapped")
for r in rows:
    rid = r["row"]
    check(not rid.startswith(("death_", "camera_moment_", "aging_", "carry_baby")), "no %s from UAL" % rid)
    st = stages.get(rid, set())
    minor = bool(st) and st <= {"baby", "toddler"}
    want = ("block" if minor else "a") if src[rid]["primary"] == "ual" else "ual"
    check(r["role"] == want, "%s: role %s (a only for ual-primary adult rows, block for baby rows)" % (rid, want))
    check(not U.banned_take(U.parse_clip(r["ual_clip"])[1]), "%s: mapped take %s is not banned" % (rid, r["ual_clip"]))
    check(not (st and st <= {"baby", "toddler"}) or src[rid]["method"] == "retarget",
          "%s: baby/toddler rows only when sources.csv retargets them" % rid)

# validate_map catches mistakes
bad = [{"row": "death_old_age_chair", "role": "ual", "ual_clip": "Death01", "in_place": "yes", "notes": "seen: x"},
       {"row": "loco_crawl", "role": "a", "ual_clip": "UAL3:Crawl", "in_place": "maybe", "notes": "x"},
       {"row": "loco_crawl", "role": "a", "ual_clip": "", "in_place": "yes", "notes": "seen:"},
       {"row": "idle_sit_chair", "role": "a", "ual_clip": "Sitting_Idle_Loop", "in_place": "yes", "notes": "seen:"},
       {"row": "nope", "role": "a", "ual_clip": "Idle_Loop", "in_place": "yes", "notes": "seen:"},
       {"row": "loco_toddle", "role": "ual", "ual_clip": "Walk_Loop", "in_place": "yes", "notes": "seen:"}]
fake_src = dict(src)
fake_src["death_old_age_chair"] = {"primary": "studio", "fallback": "ual", "method": "keyframe"}
p = U.validate_map(bad, fake_src, stages)
joined = " | ".join(p)
for want in ("never taken from UAL", "banned word 'death'", "unknown pack UAL3", "in_place must be", "notes must start",
             "duplicate row/role", "empty ual_clip", "role a is for rows whose primary", "nope__a: unknown row",
             "does not list ual"):
    check(want in joined, "validate_map reports '%s': %s" % (want, joined))
fake_src["loco_toddle"] = dict(src["loco_toddle"], fallback="ual")
check(any("keyframes in-house" in s for s in U.validate_map(bad[5:], fake_src, stages)), "toddler keyframe rows refused")

# Baby/toddler-only rows never get a final role unless the notes say blocking.
# The free packs have no crawl (PC import 2026-12-16), so the row may be absent.
crawl = [r for r in rows if r["row"] == "loco_crawl"]
check(all(r["role"] == "block" for r in crawl), "loco_crawl is blocking only: %s" % crawl)
check(U.asset_name_for("loco_crawl", "block") == "AS_UAL_loco_crawl__block", "block asset name")
for role, notes, flagged in (("a", "seen: adult crawl", True), ("b", "seen: x", True),
                             ("a", "seen: adult crawl as Blocking only", False), ("block", "seen: blocking only", False)):
    got = U.validate_map([{"row": "loco_crawl", "role": role, "ual_clip": "Crawl_Fwd_Loop", "in_place": "yes",
                           "notes": notes}], src, stages)
    check(any("final role" in g for g in got) == flagged, "loco_crawl role %s notes %r flagged=%s: %s" % (role, notes, flagged, got))
got = U.validate_map([{"row": "loco_crawl", "role": "block", "ual_clip": "Crawl_Fwd_Loop", "in_place": "yes",
                       "notes": "seen: crawl"}], src, stages)
check(any("needs 'blocking'" in g for g in got), "role block needs blocking in notes: %s" % got)

check(U.parse_clip("UAL2:Farm_Harvest") == ("UAL2", "Farm_Harvest"), "pack prefix")
check(U.parse_clip(" ual1 : Idle_Loop ") == ("UAL1", "Idle_Loop"), "pack prefix is trimmed and upper-cased")
check(U.parse_clip("Idle_Loop") == ("", "Idle_Loop"), "no pack")
check(U.asset_name_for("loco_crawl", "a") == "AS_UAL_loco_crawl__a", "asset naming")

check(U.pack_of("UAL1_Standard.glb") == "UAL1" and U.pack_of("UAL2_Standard.fbx") == "UAL2", "pack from UALn names")
check(U.pack_of("Universal Animation Library 2.fbx") == "UAL2", "pack from the long name (2)")
check(U.pack_of("Universal Animation Library.fbx") == "UAL1", "pack from the long name (1)")
check(U.pack_of("Mannequin.fbx") == "", "other files are not packs")
listing = ["D/Unity/UAL1_Standard.fbx", "D/Godot/UAL1_Standard.glb", "D/Unreal/UAL1_Standard.glb",
           "D/Unreal/UAL1_Standard_RM.glb", "D/UAL2/Unity/UAL2_Standard.fbx", "D/UAL2/Unreal/UAL2_Standard.glb",
           "D/UAL2/readme.txt", "D/License.txt"]
check(U.find_pack_files(listing, "fbx") == {"UAL1": "D/Unity/UAL1_Standard.fbx", "UAL2": "D/UAL2/Unity/UAL2_Standard.fbx"},
      "fbx preferred: %s" % U.find_pack_files(listing, "fbx"))
check(U.find_pack_files(listing, "glb") == {"UAL1": "D/Unreal/UAL1_Standard.glb", "UAL2": "D/UAL2/Unreal/UAL2_Standard.glb"},
      "glb: Unreal export, not the root-motion copy: %s" % U.find_pack_files(listing, "glb"))
check(U.find_pack_files(listing[1:2], "fbx") == {"UAL1": "D/Godot/UAL1_Standard.glb"}, "falls back to the other format")

t = U.take_names(["UAL1_Sitting_Idle_Loop", "UAL1_Anim_Idle_Loop", "Walk_Loop", "UAL1_"], "UAL1")
check(t == {"Sitting_Idle_Loop": "UAL1_Sitting_Idle_Loop", "Idle_Loop": "UAL1_Anim_Idle_Loop",
            "Walk_Loop": "Walk_Loop", "UAL1_": "UAL1_"}, "take names: %s" % t)
takes = ["Idle_Loop", "Sitting_Idle_Loop", "Armature|Farm_Harvest"]
check(U.match_take("idle_loop", takes) == "Idle_Loop", "exact match wins over the suffix one")
check(U.match_take("Sitting_Idle_Loop", takes) == "Sitting_Idle_Loop", "exact")
check(U.match_take("Farm_Harvest", ["X_Farm_Harvest"]) == "X_Farm_Harvest", "unique suffix")
check(U.match_take("Loop", ["A_Loop", "B_Loop"]) == "", "ambiguous suffix")
check(U.match_take("Crawl_Fwd_Loop", takes) == "", "missing")
check(U.shared_prefix(["Armature_Idle_Loop", "Armature_Walk"]) == "armature_", "shared prefix")
check(U.shared_prefix(["Idle_Loop"]) == "" and U.shared_prefix(["A_Loop", "B_Loop"]) == "", "no shared prefix")
arm = ["Armature_Idle_Loop", "Armature_Sitting_Idle_Loop", "Armature_Dance_Loop", "Armature_X_Dance_Loop"]
check(U.match_take("Idle_Loop", arm) == "Armature_Idle_Loop", "Idle_Loop after stripping Armature_: %s" % U.match_take("Idle_Loop", arm))
check(U.match_take("Sitting_Idle_Loop", arm) == "Armature_Sitting_Idle_Loop", "Sitting_Idle_Loop after strip")
check(U.match_take("Dance_Loop", arm) == "Armature_Dance_Loop", "Dance_Loop, not X_Dance_Loop")
check(U.match_take("Dance_Loop", ["UAL1_X_Dance_Loop", "UAL1_Dance_Loop", "Idle"]) == "UAL1_Dance_Loop",
      "suffix fallback prefers the shortest")
check(U.match_take("Idle_Loop", ["P_Sitting_Idle_Loop", "Q_Idle_Loop", "Walk"]) == "Q_Idle_Loop", "shortest suffix match")
check(U.match_take("Farm_Harvest", ["Armature|Farm_Harvest", "Idle"]) == "Armature|Farm_Harvest", "'|' separator")
got, missing = U.resolve(
    [{"row": "idle_sit_chair", "role": "ual", "ual_clip": "Sitting_Idle_Loop"},
     {"row": "x", "role": "a", "ual_clip": "Walk"},
     {"row": "y", "role": "a", "ual_clip": "UAL2:Walk"},
     {"row": "z", "role": "a", "ual_clip": "Crawl_Fwd_Loop"}],
    {"UAL1": {"Sitting_Idle_Loop": "/p", "Walk": "/w1"}, "UAL2": {"Walk": "/w2"}})
check(got == {"AS_UAL_idle_sit_chair__ual": ("UAL1", "Sitting_Idle_Loop"), "AS_UAL_y__a": ("UAL2", "Walk")}, "resolve: %s" % got)
check("UAL2:Walk" in missing.get("AS_UAL_x__a", "") and "no take named" in missing.get("AS_UAL_z__a", ""),
      "resolve explains misses: %s" % missing)

# Takes with banned words are deleted on import.
for take in ("Death01", "Hit_Chest", "Sword_Attack", "Zombie_Walk_Fwd_Loop", "Pistol_Shoot", "Punch_Jab", "HitReact",
             "Melee_Hook", "Spell_Simple_Shoot", "Shield_Block", "Kick", "GunFire", "Die", "OneHandAttack"):
    check(U.banned_take(take), "%s is refused" % take)
for take in ("Sitting_Idle_Loop", "Farm_Harvest", "Fixing_Kneeling", "Idle_No_Loop", "Walk_Carry_Loop"):
    check(not U.banned_take(take), "%s is fine" % take)

m = C.load_manifest()
job = [j for j in m["jobs"] if j["name"] == "ual_cc0"][0]
check(not job.get("enabled"), "ual_cc0 stays off until a PC run proves its inputs")
check(job["retargeter"] == U.RTG_NAME and job["source_mesh"] == U.PROXY_NAME and job["source"] == U.DEST,
      "manifest names what the importer makes")
check(job.get("rename_to_rows") == "AS_UAL_" and job.get("include") == "^AS_UAL_", "only the mapped copies, renamed to rows")
check(job["target_mesh"].startswith("/MetaHumanCharacter/") and job.get("expect_skeleton", "").endswith("metahuman_base_skel"),
      "targets the MetaHuman body")

with tempfile.TemporaryDirectory() as t:
    os.environ["ITH_UAL_DIR"] = ""
    os.environ["ITH_RUNNER_OUT"] = t
    os.makedirs(os.path.join(t, "Animation"))
    open(os.path.join(t, "Animation", "ual_dir.txt"), "w", encoding="utf-8-sig").write('"C:\\\\UAL"\r\n')
    check(U.ual_dir() == "C:\\\\UAL", "reads the folder from logs: %r" % U.ual_dir())
    os.environ["ITH_UAL_DIR"] = "D:\\\\U"
    check(U.ual_dir() == "D:\\\\U", "env var wins")
    os.makedirs(os.path.join(t, "u", "b"))
    open(os.path.join(t, "u", "b", "UAL2.glb"), "w").write("x")
    open(os.path.join(t, "u", "UAL1.fbx"), "w").write("x")
    check(U.list_files(os.path.join(t, "u")) == [os.path.join(t, "u", "UAL1.fbx"), os.path.join(t, "u", "b", "UAL2.glb")],
          "lists the folder in a fixed order")
    # The first run's full take list survives re-runs (banned takes are deleted after it).
    first = U.merge_first_run(t, {"UAL1": ["Idle_Loop", "Death01"]})
    check(first == {"UAL1": ["Death01", "Idle_Loop"]}, "first run saved: %s" % first)
    check(os.path.isfile(os.path.join(t, U.SIDECAR)), "sidecar written")
    again = U.merge_first_run(t, {"UAL1": ["Idle_Loop"], "UAL2": ["Farm_Harvest"]})
    check(again == {"UAL1": ["Death01", "Idle_Loop"], "UAL2": ["Farm_Harvest"]}, "re-run keeps the first list: %s" % again)

# ANM-04: UAL also gets a retargeter onto the UEFN mannequin body, and a matching (disabled) job.
check(U.RTG_UEFN_NAME == "RTG_IH_UAL_to_UEFN", "UEFN retargeter name")
import json as _json
_jobs = {j["name"]: j for j in _json.load(open(os.path.join(HERE, "..", "..", "Editor", "retarget_manifest.json")))["jobs"]}
check(_jobs.get("ual_cc0_uefn", {}).get("retargeter") == U.RTG_UEFN_NAME, "manifest job uses it")
check(_jobs.get("ual_cc0_uefn", {}).get("dest") == "/Game/ItsHistory/Animation/Retargeted/UEFN/UAL", "lands where the catalog looks")
print("ok" if fails == 0 else "%d failed" % fails)
sys.exit(1 if fails else 0)
