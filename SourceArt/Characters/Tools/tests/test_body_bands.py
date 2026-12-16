"""Tests for body_bands.py: python3 -m unittest discover SourceArt/Characters/Tools/tests"""
import json
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import body_bands as bb  # noqa: E402

REPO = bb.REPO


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


class BodyBands(unittest.TestCase):
    def test_json_is_current(self):
        with open(bb.OUT, "r", encoding="utf-8") as f:
            self.assertEqual(f.read(), bb.dumps(bb.build()), "run body_bands.py")

    def test_heads_match_the_library(self):
        src = read(os.path.join(REPO, "Libs", "Characters", "Private", "Appearance.cpp"))
        ages = re.search(r"headAges\[10\]\s*=\s*\{([^}]*)\}", src).group(1)
        heads = re.search(r"headNatural\[10\]\s*=\s*\{([^}]*)\}", src).group(1)
        self.assertEqual([float(x) for x in ages.split(",")], [float(x) for x in bb.AGES])
        self.assertEqual([float(x) for x in heads.split(",")], bb.HEADS_TALL)

    def test_band_cutoffs_match_the_library(self):
        src = read(os.path.join(REPO, "Libs", "Characters", "Private", "MetaHuman.cpp"))
        for name, lo, hi, _ in bb.BANDS[:4]:
            self.assertRegex(src, r"age < %.1f\)" % hi, "band %s upper age %g not in MetaHuman.cpp" % (name, hi))

    def test_adults_and_elders_are_identity(self):
        for age in (bb.REFERENCE_AGE, 25, 45, 70, 90, 150):
            for k, v in bb.factors(age).items():
                self.assertAlmostEqual(v, 1.0, places=9, msg="%s at %s" % (k, age))

    def test_stature_kept(self):
        # Re-proportioning must not change height: the actor scale alone sets it.
        for age in [0, 0.5, 2, 5, 8, 12, 15, 17, 40, 85]:
            self.assertAlmostEqual(bb.factors(age)["stature"], 1.0, places=6)

    def test_children_have_big_heads_and_short_legs(self):
        prev_head, prev_leg = 99.0, 0.0
        for age in [0, 1, 3, 6, 10, 14, 18]:
            f = bb.factors(age)
            self.assertLess(f["head"], prev_head)
            self.assertGreater(f["leg"], prev_leg - 0.03)  # legs catch up (slight teen overshoot ok)
            prev_head, prev_leg = f["head"], f["leg"]
        baby = bb.factors(0.5)
        self.assertGreater(baby["head"], 1.6)
        self.assertLess(baby["leg"], 0.8)

    def test_factors_in_sane_range(self):
        doc = bb.build()
        for key in doc["keys"]:
            for k in ("arm", "hand", "head", "leg", "shoulder", "trunk"):
                self.assertTrue(0.5 < key[k] < 2.0, (key["age"], k, key[k]))

    def test_bands_cover_all_ages(self):
        doc = bb.build()
        edges = [(b["fromAge"], b["toAge"]) for b in doc["bands"]]
        self.assertEqual(edges[0][0], 0.0)
        for (a0, a1), (b0, b1) in zip(edges, edges[1:]):
            self.assertEqual(a1, b0)
        for b in doc["bands"]:
            self.assertTrue(b["fromAge"] <= b["proofAge"] < b["toAge"])

    def test_nan_age_is_safe(self):
        f = bb.factors(float("nan"))
        self.assertAlmostEqual(f["head"], bb.factors(0)["head"])

    def test_every_factor_has_joints(self):
        doc = json.loads(bb.dumps(bb.build()))
        for k in ("arm", "hand", "head", "leg", "shoulder", "trunk"):
            self.assertIn(k, doc["joints"])


if __name__ == "__main__":
    unittest.main()
