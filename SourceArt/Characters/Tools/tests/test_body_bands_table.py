"""The compiled-in body proportion keys (Libs/Characters BodyProportions.cpp)
must equal the "keys" and "joints" of Data/Characters/body_bands.json."""
import json
import os
import re
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
JSON_PATH = os.path.join(REPO, "Data", "Characters", "body_bands.json")
CPP_PATH = os.path.join(REPO, "Libs", "Characters", "Private", "BodyProportions.cpp")
FIELDS = ["trunk", "leg", "arm", "shoulder", "head", "hand"]


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


class BodyBandsTable(unittest.TestCase):
    def test_keys_match_json(self):
        doc = json.loads(read(JSON_PATH))
        src = read(CPP_PATH)
        block = re.search(r"defaultBodyProportionKeys\(\) \{(.*?)\n\}", src, re.S).group(1)
        rows = re.findall(r"\{(-?[0-9.]+)f, \{([^}]*)\}\}", block)
        cpp = [(float(a), [float(v.strip().rstrip("f")) for v in vals.split(",")]) for a, vals in rows]
        want = [(float(k["age"]), [float(k[f]) for f in FIELDS]) for k in doc["keys"]]
        self.assertEqual(cpp, want)

    def test_joints_match_json(self):
        doc = json.loads(read(JSON_PATH))
        src = read(CPP_PATH)
        for kind, var in (("translation", "moves"), ("scale", "scales")):
            block = re.search(r"JointList> %s = \{(.*?)\n  \};" % var, src, re.S).group(1)
            got = {f: re.findall(r'"([^"]+)"', names) for f, names in re.findall(r'\{"(\w+)", \{([^}]*)\}\}', block)}
            for f in FIELDS:
                self.assertEqual(got.get(f, []), doc["joints"].get(f, {}).get(kind, []), (kind, f))


if __name__ == "__main__":
    unittest.main()
