"""Tests for the pure parts of the Characters editor scripts (no Unreal needed)."""
import ast
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
EDITOR = os.path.join(REPO, "SourceArt", "Characters", "Editor")
sys.path.insert(0, EDITOR)
import ith_chr_common as C  # noqa: E402
import ith_chr_mapping as M  # noqa: E402

DATA = os.path.join(REPO, "Data", "Characters")
FAKE_CLOTHES = ["/MetaHumanCharacter/Wardrobe/WI_Hoodie_A", "/MetaHumanCharacter/Wardrobe/WI_Tee_Crew",
                "/MetaHumanCharacter/Wardrobe/WI_Jeans_Slim", "/MetaHumanCharacter/Wardrobe/WI_Sneakers_Low",
                "/MetaHumanCharacter/Wardrobe/WI_Boots_Work", "/MetaHumanCharacter/Wardrobe/WI_Chinos"]
FAKE_GROOMS = ["/MetaHumanCharacter/Hair/Hair_Straight_Bob", "/MetaHumanCharacter/Hair/Hair_Curly_Long",
               "/MetaHumanCharacter/Hair/Hair_Buzz"]


def load(name):
    with open(os.path.join(DATA, name), encoding="utf-8") as f:
        return json.load(f)


class Mapping(unittest.TestCase):
    def setUp(self):
        self.cast = load("cast.json")
        self.sets = load("wardrobe_sets.json")

    def test_cast_shape(self):
        names = [M.asset_name(e) for e in self.cast["cast"]]
        self.assertEqual(len(names), len(set(names)), "asset names must be unique")
        bands = {e["metahuman"]["bodyBand"] for e in self.cast["cast"]}
        self.assertTrue({"baby", "toddler", "child", "teen", "adult"} <= bands)
        for item in self.cast["lineup"]:
            self.assertTrue(any(e["name"] == item["name"] and e["age"] == item["age"] for e in self.cast["cast"]))
        self.assertIn("Apoth/TP", self.cast["about"])

    def test_every_entry_plans(self):
        for e in self.cast["cast"]:
            p = M.plan_for(e, self.sets, FAKE_CLOTHES, FAKE_GROOMS)
            self.assertTrue(p["asset"].startswith("MHC_ITH_"))
            self.assertIsNotNone(p["hair"]["item"], p["asset"])
            self.assertTrue(0.0 <= p["skin"]["tone"] <= 1.0)
            kids = e["metahuman"]["bodyBand"] in ("baby", "toddler", "child")
            self.assertEqual(p["body"]["needsBodyBands"], kids)
            if kids:
                self.assertTrue(0.3 < p["body"]["constraints"]["chestShare"] < 0.8)
            else:
                self.assertGreater(p["body"]["constraints"]["height"], 120)

    def test_plans_are_deterministic(self):
        e = self.cast["cast"][0]
        a = M.plan_for(e, self.sets, FAKE_CLOTHES, FAKE_GROOMS)
        b = M.plan_for(e, self.sets, list(reversed(FAKE_CLOTHES)), list(reversed(FAKE_GROOMS)))
        self.assertEqual(a, b)

    def test_without_items_plans_still_work(self):
        p = M.plan_for(self.cast["cast"][0], self.sets)
        self.assertIsNone(p["hair"]["item"])
        for c in p["clothes"]:
            self.assertIsNone(c["item"])

    def test_keyword_rules(self):
        top = self.sets["slots"]["top"]
        self.assertIn("hoodie", M.garment_keywords(top, "Cropped Hoodie"))
        self.assertIn("shirt", M.garment_keywords(top, "Heavy Flannel Work Shirt"))
        self.assertEqual(M.pick_item(["sneaker"], FAKE_CLOTHES, "k"), "/MetaHumanCharacter/Wardrobe/WI_Sneakers_Low")
        self.assertIsNone(M.pick_item(["gown"], FAKE_CLOTHES, "k"))
        self.assertFalse(M.keyword_hit("tee", "WI_Steel_Boots"))

    def test_folder_names_never_match(self):
        items = ["/MetaHumanCharacter/Short/WI_Beard_Full", "/MetaHumanCharacter/Hair/WI_Tee.WI_Tee"]
        self.assertIsNone(M.pick_item(["short"], items, "k"))
        self.assertEqual(M.pick_item(["tee"], items, "k"), items[1])

    def test_head_hair_pool(self):
        self.assertTrue(M.is_head_hair("/MH/Grooms/Hair_Curly_Long"))
        for p in ("/MH/Grooms/Hair_Eyebrows_Thin", "/MH/Grooms/Eyelashes_Hair", "/MH/Hair/Beard_Hair_Short"):
            self.assertFalse(M.is_head_hair(p), p)

    def test_fullbody_splits_when_missing(self):
        e = dict(self.cast["cast"][0])
        e["outfit"] = [{"slot": "fullbody", "name": "Snap Onesie", "colour": "sky"}]
        p = M.plan_for(e, self.sets, FAKE_CLOTHES, FAKE_GROOMS)
        self.assertEqual(sorted(c["slot"] for c in p["clothes"]), ["bottom", "top"])

    def test_headwear_and_props_skipped(self):
        e = dict(self.cast["cast"][0])
        e["outfit"] = [{"slot": "headwear", "name": "Hard Hat", "colour": "yellow"}]
        p = M.plan_for(e, self.sets, FAKE_CLOTHES, FAKE_GROOMS)
        self.assertEqual(p["skipped"], ["Hard Hat"])

    def test_every_csv_slot_is_mapped(self):
        import csv
        with open(os.path.join(DATA, "wardrobe.csv"), encoding="utf-8-sig") as f:
            slots = {row["slot"] for row in csv.DictReader(f)}
        self.assertEqual(slots, set(self.sets["slots"]))


class Common(unittest.TestCase):
    def test_snake(self):
        self.assertEqual(C.snake("Body Height"), "body_height")
        self.assertEqual(C.snake("BodyHeight"), "body_height")
        self.assertEqual(C.snake("height"), "height")
        self.assertEqual(C.snake("Hips"), "hips")

    def test_describe_plain_objects(self):
        class S:
            def __init__(self):
                self.u = 0.5
                self.inner = None

            def method(self):
                return 1
        s = S()
        s.inner = S()
        d = C.describe(s, depth=2)
        self.assertEqual(d["u"], 0.5)
        self.assertEqual(d["inner"]["u"], 0.5)
        self.assertNotIn("method", d)

    def test_editor_scripts_parse_and_credit(self):
        for fn in os.listdir(EDITOR):
            if fn.endswith(".py"):
                with open(os.path.join(EDITOR, fn), encoding="utf-8") as f:
                    src = f.read()
                ast.parse(src, fn)
                self.assertIn("Apoth/TP", src, fn)
        for n in ("probe", "cast"):
            path = os.path.join(REPO, "Game", "Scripts", "ith_chr_%s.py" % n)
            with open(path, encoding="utf-8") as f:
                ast.parse(f.read(), path)


if __name__ == "__main__":
    unittest.main()
