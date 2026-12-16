"""Offline checks for the Animation studio's editor scripts (no Unreal needed).
Run: python3 -I SourceArt/Animation/Tools/tests/test_editor_manifest.py
It's History, a game by Apoth/TP."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Editor"))
import ith_anim_common as C  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print("FAIL", what)


m = C.load_manifest()
check(C.validate_manifest(m) == [], "shipped manifest is valid: %s" % C.validate_manifest(m))
check({j["name"] for j in m["jobs"] if j.get("enabled")} <= {"mixamo_everyday"},
      "only jobs whose inputs a PC run confirmed are enabled")
check(all(j.get("target_mesh") for j in m["jobs"] if j.get("enabled")), "every enabled job names a target mesh")
check(not C.validate_manifest(m), "shipped manifest validates: %s" % C.validate_manifest(m))
bad = {"jobs": [{"name": "a", "source": "/x", "retargeter": "r", "source_ids": ["lafan"], "dest": "/Game/Elsewhere"},
                {"name": "a", "source": "/x"}]}
p = C.validate_manifest(bad)
check(any("unknown source id" in s for s in p), "rejects sources we may not ship")
check(any("dest must be under" in s for s in p), "keeps output in the studio's folder")
check(any("duplicate job" in s for s in p), "rejects duplicate names")
check(any("missing retargeter" in s for s in p), "rejects missing keys")
en = {"jobs": [{"name": "b", "enabled": True, "source": "/x", "retargeter": "r", "source_ids": ["gasp"],
                "target_mesh": "", "dest": C.RETARGET_ROOT + "/B"}]}
check(any("target_mesh is empty" in s for s in C.validate_manifest(en)), "enabled job needs a target mesh")
check(C.validate_manifest({"jobs": []}) == ["manifest has no jobs"], "empty manifest")
import ith_anim_migrate as M  # noqa: E402
import ith_anim_retarget as R  # noqa: E402

check(R.catalog_name("AS_IH_AS_MX_social_laugh__a", "AS_IH_", "AS_MX_") == "AS_IH_social_laugh", "role a maps to the catalog row name")
check(R.catalog_name("AS_IH_AS_MX_social_kiss_cheek__b", "AS_IH_", "AS_MX_") == "AS_IH_social_kiss_cheek__b", "other roles keep __<role>")
check(R.catalog_name("AS_IH_other", "AS_IH_", "AS_MX_") == "AS_IH_other", "names without the source tag are left alone")
check(R.catalog_name("AS_IH_AS_UAL_loco_crawl__block", "AS_IH_", "AS_UAL_") == "AS_IH_AS_UAL_loco_crawl__block",
      "blocking-only clips keep their source tag and never get a catalog name")
check(R.catalog_name("AS_IH_AS_UAL_work_farm_harvest__a", "AS_IH_", "AS_UAL_") == "AS_IH_work_farm_harvest", "UAL role a")
SK = "/MetaHumanCharacter/Female/Medium/NormalWeight/Body/metahuman_base_skel"
cands = [("/Game/Fab/MetaHumans/Jeans/meshes/m_med_nrw_CombinedSkelMesh", "/Script/Engine.Skeleton'%s.metahuman_base_skel'" % SK),
         ("/MetaHumanCharacter/Optional/Clothing/DefaultGarment/SourceBodies/archetype_SkelMesh", SK + ".metahuman_base_skel"),
         ("/MetaHumanCharacter/Female/Medium/NormalWeight/Body/f_med_nrw_body", SK + ".metahuman_base_skel"),
         ("/Game/X/SKM_UEFN", "/Game/X/SK_UEFN.SK_UEFN")]
check(R.pick_mesh_for_skeleton(cands, SK) == "/MetaHumanCharacter/Female/Medium/NormalWeight/Body/f_med_nrw_body",
      "picks the plain body mesh on the skeleton: %s" % R.pick_mesh_for_skeleton(cands, SK))
check(R.pick_mesh_for_skeleton(cands[:1], SK).endswith("CombinedSkelMesh"), "clothing mesh is the last resort")
check(R.pick_mesh_for_skeleton(cands[3:], SK) == "", "no mesh on another skeleton")
check(R.pick_mesh_for_skeleton([("/A/SKM_Body", "None")], SK) == "", "a 'None' skeleton tag never matches")
check(R.pick_mesh_for_skeleton([("/G/MH_Groom_Head", "/G/MH_Groom_Head_Skeleton.MH_Groom_Head_Skeleton")], SK) == "",
      "groom head on its own skeleton is ignored")
src = "/MetaHumanCharacter/Optional/Clothing/DefaultGarment/SourceBodies/"
tie = [(src + "m_srt_unw_SkelMesh", SK + ".x"), (src + "f_tall_ovw_SkelMesh", SK + ".x"),
       ("/Game/Fab/MetaHumans/Jeans/meshes/m_med_nrw_CombinedSkelMesh", SK + ".x"),
       ("/Game/Fab/MetaHumans/Boots/meshes/f_med_ovw_CombinedSkelMesh", SK + ".x")]
check(R.pick_mesh_for_skeleton(tie, SK).endswith("m_med_nrw_CombinedSkelMesh"),
      "among clothing-ranked meshes the medium/normal-weight build wins: %s" % R.pick_mesh_for_skeleton(tie, SK))
check(R.skeleton_path_from_tag("None") == "" and R.skeleton_path_from_tag("") == "", "None tag means no skeleton")
check(R.skeleton_path_from_tag("/Script/Engine.Skeleton'/Game/A/SK.SK'") == "/Game/A/SK", "quoted tag form")
check(R.skeleton_path_from_tag("/Game/A/SK.SK") == "/Game/A/SK", "bare tag form")
mx = [j for j in m["jobs"] if j["name"] == "mixamo_everyday"][0]
check(mx["target_mesh"].startswith("/MetaHumanCharacter/") and mx.get("rename_to_rows") == "AS_MX_",
      "Mixamo job names the MetaHuman body the PC run proved, and renames to catalog names")
import tempfile  # noqa: E402

check(M.dest_path_for("/Game/Characters/UEFN_Mannequin/Animations/AS_Walk")
      == "/Game/ItsHistory/Animation/GASP/Characters/UEFN_Mannequin/Animations/AS_Walk", "dest path keeps GASP layout")
try:
    M.dest_path_for("/Engine/BasicShapes/Cube")
    check(False, "engine packages are never moved")
except ValueError:
    pass
graph = {"/Game/A/Clip1": ["/Game/A/Skel", "/Script/Engine", "/PoseSearch/X"], "/Game/A/Skel": ["/Game/A/Mesh"],
         "/Game/A/Mesh": ["/Game/A/Skel", "/Engine/M"], "/Game/DB": ["/Game/A/Clip1", "/Game/ItsHistory/Animation/GASP/Old"]}
pk, trunc = M.closure(["/Game/DB", "/Engine/Foo"], lambda p: graph.get(p, []))
check(pk == ["/Game/A/Clip1", "/Game/A/Mesh", "/Game/A/Skel", "/Game/DB"] and not trunc, "closure: /Game only, cycles ok, moved skipped: %s" % pk)
pk, trunc = M.closure(["/Game/DB"], lambda p: graph.get(p, []), limit=2)
check(trunc, "closure stops at the limit")
with tempfile.TemporaryDirectory() as t:
    src, dst = os.path.join(t, "s"), os.path.join(t, "d")
    os.makedirs(os.path.join(src, "Characters"))
    for n in ("A.uasset", "A.uexp", "notes.txt", "L_Map.umap"):
        open(os.path.join(src, "Characters", n), "w").write("x")
    n, prob = M.copy_tree(src, dst, False)
    check(n == 2 and prob == "" and sorted(os.listdir(os.path.join(dst, "Characters"))) == ["A.uasset", "A.uexp"], "copies only asset files")
    n, prob = M.copy_tree(src, dst, False)
    check(n == 0 and prob == "", "identical files are skipped")
    open(os.path.join(src, "Characters", "A.uasset"), "w").write("changed")
    open(os.path.join(src, "Characters", "B.uasset"), "w").write("new")
    rep = {}
    n, prob = M.copy_tree(src, dst, False, rep)
    check(n == 1 and "ITH_ANM_OVERWRITE" in prob and rep["kept_different"] == ["Characters/A.uasset"],
          "new files copy, changed ones are kept without overwrite: %s %s %s" % (n, prob, rep))
    rep = {}
    n, prob = M.copy_tree(src, dst, True, rep)
    check(n == 1 and prob == "" and rep["replaced"] == ["Characters/A.uasset"], "overwrite replaces and lists: %s" % rep)
    n, prob = M.copy_tree(os.path.join(t, "missing"), dst, True)
    check(n == 0 and "does not exist" in prob, "missing source")
    up = os.path.join(t, "G.uproject")
    open(up, "w").write('{"Plugins":[{"Name":"PoseSearch","Enabled":true},{"Name":"Off","Enabled":false},{"Name":"Chooser","Enabled":true}]}')
    check(M.enabled_plugins(up) == ["Chooser", "PoseSearch"], "reads enabled plugins")
    check(M.find_uproject(t) == up, "finds the .uproject")
    check(M.enabled_plugins(os.path.join(t, "nope.uproject")) == [], "unreadable uproject")
    check(M.missing_plugins(["Extra"], ["PoseSearch", "Chooser"], ["PoseSearch", "Chooser", "IKRig"]) == ["Extra", "IKRig"],
          "lists plugins ItsHistory lacks")
    proj = os.path.join(t, "P")
    os.makedirs(os.path.join(proj, "Config"))
    os.makedirs(os.path.join(proj, "Content", "Config"))
    open(os.path.join(proj, "Config", "DefaultEngine.ini"), "w").write("GlobalDefaultGameMode=/Game/Blueprints/GM_Sandbox.GM_Sandbox_C\nPawn=SandboxCharacter_Mover\n")
    open(os.path.join(proj, "Content", "Config", "x.ini"), "w").write("AS_Walk\n")  # Content is not scanned
    check(M.names_in_project_text(proj, ["SandboxCharacter_Mover", "SandboxCharacter", "GM_Sandbox", "AS_Walk", ""])
          == ["GM_Sandbox", "SandboxCharacter_Mover"], "finds names in config, whole words only: %s"
          % M.names_in_project_text(proj, ["SandboxCharacter_Mover", "SandboxCharacter", "GM_Sandbox", "AS_Walk"]))
    os.makedirs(os.path.join(proj, "plugins", "MoverExamples", "config"))
    os.makedirs(os.path.join(proj, "Plugins", "MoverExamples", "Content"))
    open(os.path.join(proj, "plugins", "MoverExamples", "config", "DefaultMover.INI"), "w").write("Anim=AS_Run_F\n")
    open(os.path.join(proj, "Plugins", "MoverExamples", "Content", "y.ini"), "w").write("AS_Idle\n")
    open(os.path.join(proj, "Game.uproject"), "w").write('{"Note": "PSD Idle Transitions"}')
    got = M.names_in_project_text(proj, ["AS_Run_F", "AS_Idle", "PSD Idle Transitions", "PSD Walk"])
    check(got == ["AS_Run_F", "PSD Idle Transitions"], "scans plugin config case-insensitively, skips plugin Content: %s" % got)

    # chunked rename: one package always refuses (a Cancel'd prompt aborts the whole call)
    at = set()
    calls = []

    def fake_rename(datas):
        calls.append(len(datas))
        if "bad" in datas:
            return False
        at.update(datas)
        return True

    items = [("p%d" % i, "p%d" % i) for i in range(250)] + [("bad", "bad")] + [("q%d" % i, "q%d" % i) for i in range(30)]
    moved, refused = M.rename_in_chunks(items, fake_rename, lambda p: p in at, chunk=100)
    check(refused == ["bad"], "bisect finds the refusing package: %s" % refused)
    check(len(moved) == 280 and len(set(moved)) == 280, "everything else moves: %d" % len(moved))
    check(len(calls) < 30, "bisect stays cheap: %d calls" % len(calls))
    moved, refused = M.rename_in_chunks([], fake_rename, lambda p: True)
    check(moved == [] and refused == [], "empty batch is a no-op")

    os.environ["ITH_GASP_PROJECT"] = ""
    os.environ["ITH_RUNNER_OUT"] = t
    os.makedirs(os.path.join(t, "Animation"))
    open(os.path.join(t, "Animation", "gasp_project.txt"), "w", encoding="utf-8-sig").write('"C:\\GASP"\r\n')
    check(M.gasp_project_dir() == "C:\\GASP", "reads the GASP path from logs: %r" % M.gasp_project_dir())
    os.environ["ITH_GASP_PROJECT"] = "D:\\G"
    check(M.gasp_project_dir() == "D:\\G", "env var wins")

print("ok" if fails == 0 else "%d failed" % fails)
sys.exit(1 if fails else 0)
