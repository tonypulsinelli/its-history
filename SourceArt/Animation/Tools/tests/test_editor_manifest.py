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
check(all(not j.get("enabled") for j in m["jobs"]), "every job starts disabled until the inventory shows its inputs")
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
    for n in ("A.uasset", "A.uexp", "notes.txt"):
        open(os.path.join(src, "Characters", n), "w").write("x")
    n, prob = M.copy_tree(src, dst, False)
    check(n == 2 and prob == "" and sorted(os.listdir(os.path.join(dst, "Characters"))) == ["A.uasset", "A.uexp"], "copies only asset files")
    n, prob = M.copy_tree(src, dst, False)
    check(n == 0 and "ITH_ANM_OVERWRITE" in prob, "refuses to overwrite")
    n, prob = M.copy_tree(src, dst, True)
    check(n == 2, "overwrite when asked")
    n, prob = M.copy_tree(os.path.join(t, "missing"), dst, True)
    check(n == 0 and "does not exist" in prob, "missing source")
    up = os.path.join(t, "G.uproject")
    open(up, "w").write('{"Plugins":[{"Name":"PoseSearch","Enabled":true},{"Name":"Off","Enabled":false},{"Name":"Chooser","Enabled":true}]}')
    check(M.enabled_plugins(up) == ["Chooser", "PoseSearch"], "reads enabled plugins")
    check(M.find_uproject(t) == up, "finds the .uproject")
    check(M.enabled_plugins(os.path.join(t, "nope.uproject")) == [], "unreadable uproject")
    check(M.missing_plugins(["Extra"], ["PoseSearch", "Chooser"], ["PoseSearch", "Chooser", "IKRig"]) == ["Extra", "IKRig"],
          "lists plugins ItsHistory lacks")
    os.environ["ITH_GASP_PROJECT"] = ""
    os.environ["ITH_RUNNER_OUT"] = t
    os.makedirs(os.path.join(t, "Animation"))
    open(os.path.join(t, "Animation", "gasp_project.txt"), "w", encoding="utf-8-sig").write('"C:\\GASP"\r\n')
    check(M.gasp_project_dir() == "C:\\GASP", "reads the GASP path from logs: %r" % M.gasp_project_dir())
    os.environ["ITH_GASP_PROJECT"] = "D:\\G"
    check(M.gasp_project_dir() == "D:\\G", "env var wins")

print("ok" if fails == 0 else "%d failed" % fails)
sys.exit(1 if fails else 0)
