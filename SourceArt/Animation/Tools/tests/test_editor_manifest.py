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
print("ok" if fails == 0 else "%d failed" % fails)
sys.exit(1 if fails else 0)
