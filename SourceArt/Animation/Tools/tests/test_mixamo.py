"""Offline checks for the Mixamo download list and import helpers (no Unreal).
Run: python3 -I SourceArt/Animation/Tools/tests/test_mixamo.py
It's History, a game by Apoth/TP."""
import csv
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Editor"))
import ith_anim_import_mixamo as M  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print("FAIL", what)


known = {r["id"] for r in csv.DictReader(open(os.path.join(REPO, "Data", "Characters", "animations.csv")))}
src = {r["id"]: r for r in csv.DictReader(open(os.path.join(REPO, "Data", "Animation", "sources.csv")))}
rows = M.load_downloads()
probs = M.validate_downloads(rows, known)
check(probs == [], "shipped download list is valid: %s" % probs)
# Every P0 row whose primary source is Mixamo has at least one take listed.
listed = {r["row"] for r in rows}
need = {k for k, v in src.items() if v["primary"] == "mixamo" and v["priority"] == "P0"}
check(need <= listed, "P0 Mixamo rows missing from the list: %s" % sorted(need - listed))
# Nothing private, intimate, baby-only or death-related is ever downloaded.
for r in rows:
    rid = r["row"]
    check(not rid.startswith(("death_", "camera_moment_", "aging_", "carry_baby")), "no %s from Mixamo" % rid)
    check("intimate" not in rid and "toilet" not in rid and "shower" not in rid, "no private rows: %s" % rid)
    check(rid == "_proxy" or src[rid]["primary"] == "mixamo" or src[rid]["fallback"] == "mixamo",
          "%s does not list Mixamo as a source" % rid)

check(M.banned_word("Push (no fall)") == "", "negated word is fine")
check(M.banned_word("Dying Backwards") == "dying", "death clips are refused")
check(M.banned_word("Rifle Walk") == "rifle", "weapon clips are refused")
check(M.banned_word("Falling Idle") == "falling", "falls are refused")
check(M.banned_word("Fallen Leaves") == "", "only whole words count")
check(M.banned_word("no knife") == "knife", "only the fixed allowed phrases negate")
check(M.banned_word("Mocking (no obscene gestures)") == "", "allowed phrase")
bad = [{"row": "_proxy", "role": "ybot", "file": "mixamo_ybot.fbx", "search": "Y Bot", "alt_search": "", "picked_clip": ""},
       {"row": "social_hug", "role": "a", "file": "hug.fbx", "search": "Hug", "alt_search": "", "picked_clip": "Zombie Hug"},
       {"row": "nope", "role": "a", "file": "nope__a.fbx", "search": "x", "alt_search": "", "picked_clip": ""},
       {"row": "nope", "role": "a", "file": "nope__a.fbx", "search": "x", "alt_search": "", "picked_clip": ""}]
p = M.validate_downloads(bad, known)
check(any("should be <row>__<role>" in s for s in p), "file naming")
check(any("zombie" in s for s in p), "picked clip is checked too")
check(any("unknown row nope" in s for s in p), "unknown row")
check(any("duplicate file" in s for s in p), "duplicate file")
check(M.validate_downloads(bad[1:], known)[0].startswith("first line must be the proxy"), "proxy first")
check(M.asset_name_for("social_hug__a.fbx") == "AS_MX_social_hug__a", "asset naming")

with tempfile.TemporaryDirectory() as t:
    os.environ["ITH_MIXAMO_DIR"] = ""
    os.environ["ITH_RUNNER_OUT"] = t
    os.makedirs(os.path.join(t, "Animation"))
    open(os.path.join(t, "Animation", "mixamo_dir.txt"), "w", encoding="utf-8-sig").write('"C:\\\\Mixamo"\r\n')
    check(M.mixamo_dir() == "C:\\\\Mixamo", "reads the folder from logs: %r" % M.mixamo_dir())
    os.environ["ITH_MIXAMO_DIR"] = "D:\\\\M"
    check(M.mixamo_dir() == "D:\\\\M", "env var wins")

# ANM-04: the UEFN mannequin IK rig for RTG_IH_Mixamo_to_UEFN.
rigs = [("IK_metahuman", "/Game/ItsHistory/Animation/GASP/Characters/MetaHumans/Rigs/IK_metahuman"),
        ("IK_UEFN_Mannequin", "/Game/ItsHistory/Animation/GASP/Characters/UEFN_Mannequin/Rigs/IK_UEFN_Mannequin"),
        ("IK_UEFN_Mannequin", "/Game/Other/IK_UEFN_Mannequin"),
        ("IK_Mannequin", "/Game/ItsHistory/Animation/GASP/Characters/UE5_Mannequins/Rigs/IK_Mannequin"),
        ("IK_IH_Mixamo", "/Game/ItsHistory/Animation/Source/Mixamo/IK_IH_Mixamo")]
check(M.uefn_rig_pick(rigs) == rigs[1][1], "UEFN rig under GASP wins")
check(M.uefn_rig_pick(rigs[:1] + rigs[3:]) == rigs[3][1], "mannequin rig is the fallback")
check(M.uefn_rig_pick([rigs[0], rigs[4]]) == "", "no mannequin rig: nothing (never MetaHuman or the proxy)")
check(M.uefn_rig_pick(rigs, "IK_Mannequin") == rigs[3][1], "env name wins")
check(M.uefn_rig_pick(rigs, "IK_Nope") == "", "env name that matches nothing: nothing")
check(M.RTG_UEFN_NAME == "RTG_IH_Mixamo_to_UEFN", "retargeter name the manifest uses")

print("ok" if fails == 0 else "%d failed" % fails)
sys.exit(1 if fails else 0)
