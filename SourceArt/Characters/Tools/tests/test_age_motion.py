"""Data/Characters/age_motion.json must match the compiled-in defaultAgeMotion().

python3 -m unittest discover SourceArt/Characters/Tools/tests

Always parses the C++ table in Libs/Characters/Private/AgeMotion.cpp. If a built
ihc_tool is found (env IHC_TOOL, or a build-ci-Libs-Characters / build folder in
the repo), also checks its `motion <age>` output at every knot.
"""
import json
import os
import re
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
JSON_PATH = os.path.join(REPO, "Data", "Characters", "age_motion.json")
CPP_PATH = os.path.join(REPO, "Libs", "Characters", "Private", "AgeMotion.cpp")
HEADER_PATH = os.path.join(REPO, "Libs", "Characters", "Public", "ItsHistoryCharacters", "AgeMotion.h")
NUM = r"(-?[0-9]+(?:\.[0-9]*)?)f"


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def load_json():
    with open(JSON_PATH, encoding="utf-8") as f:
        return json.load(f)


def cpp_struct_fields(src, name):
    body = re.search(r"struct " + name + r" \{(.*?)\n\};", src, re.S).group(1)
    return re.findall(r"^\s*float (\w+)", body, re.M), body


def cpp_knots():
    src = read(CPP_PATH)
    block = re.search(r"defaultAgeMotion\(\) \{(.*?)\n\}", src, re.S).group(1)
    row = re.compile(r"\{" + NUM + r",\s*\{" + r",\s*".join([NUM] * 8) + r"\}\}")
    return [[float(x) for x in m.groups()] for m in row.finditer(block)]


def find_tool():
    cands = [os.environ.get("IHC_TOOL", "")]
    for d in ("build-ci-Libs-Characters", os.path.join("Libs", "Characters", "build")):
        cands.append(os.path.join(REPO, d, "ihc_tool"))
    for c in cands:
        if c and os.path.isfile(c) and os.access(c, os.X_OK):
            return c
    return None


class AgeMotion(unittest.TestCase):
    def test_fields_match_header(self):
        fields, _ = cpp_struct_fields(read(HEADER_PATH), "Motion")
        self.assertEqual(load_json()["fields"], fields)

    def test_knots_match_cpp(self):
        doc = load_json()
        fields = doc["fields"]
        cpp = cpp_knots()
        self.assertEqual(len(cpp), len(doc["knots"]))
        for c, k in zip(cpp, doc["knots"]):
            self.assertEqual(c[0], k["ageYears"])
            self.assertEqual(c[1:], [float(k[f]) for f in fields], "age %g" % k["ageYears"])

    def test_modifiers_match_cpp(self):
        _, body = cpp_struct_fields(read(HEADER_PATH), "MotionModifiers")
        cpp = {n: float(v) for n, v in re.findall(r"float (\w+) = " + NUM + ";", body)}
        self.assertEqual(cpp, {k: float(v) for k, v in load_json()["modifiers"].items()})

    def test_agreed_knots_and_ranges(self):
        doc = load_json()
        ages = [k["ageYears"] for k in doc["knots"]]
        self.assertEqual(ages, [0, 0.75, 1, 2, 4, 8, 13, 18, 30, 50, 65, 75, 85, 95])
        for k in doc["knots"]:
            for f in ("stoop", "armSwing", "bounce", "toddleWobble", "canRun"):
                self.assertTrue(0 <= k[f] <= 1, (k["ageYears"], f))
            self.assertGreaterEqual(k["walkSpeedScale"], 0)
            self.assertGreaterEqual(k["idleFidgetPerMin"], 0)
            if k["ageYears"] <= 0.75:
                self.assertEqual((k["walkSpeedScale"], k["canRun"]), (0, 0))

    def test_tool_matches_json(self):
        tool = find_tool()
        if not tool:
            self.skipTest("no built ihc_tool (set IHC_TOOL)")
        sources = [os.path.join(REPO, "Libs", "Characters", "Tools", "main.cpp"), CPP_PATH]
        if any(os.path.getmtime(tool) < os.path.getmtime(s) for s in sources if os.path.isfile(s)):
            self.skipTest("ihc_tool is older than its sources (rebuild it)")
        doc = load_json()
        for k in doc["knots"]:
            out = json.loads(subprocess.check_output([tool, "motion", repr(k["ageYears"])], text=True))
            for f in doc["fields"]:
                self.assertAlmostEqual(out[f], k[f], places=4, msg="age %g %s" % (k["ageYears"], f))


if __name__ == "__main__":
    unittest.main()
