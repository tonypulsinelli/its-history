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
OPT = "/MetaHumanCharacter/Optional"
FAKE_OUTFITS = [OPT + "/Clothing/WI_DefaultGarment.WI_DefaultGarment", OPT + "/Clothing/WI_Hoodie_Jeans.WI_Hoodie_Jeans",
                OPT + "/Clothing/WI_Dress_Summer.WI_Dress_Summer", OPT + "/Clothing/WI_Shirt_Chinos.WI_Shirt_Chinos"]
FAKE_GROOMS = {
    "Hair": [OPT + "/Grooms/Bindings/Hair/WI_Hair_S_Straight.WI_Hair_S_Straight",
             OPT + "/Grooms/Bindings/Hair/WI_Hair_L_Curly.WI_Hair_L_Curly",
             OPT + "/Grooms/Bindings/Hair/WI_Hair_Buzz.WI_Hair_Buzz",
             OPT + "/Grooms/Bindings/Hair/WI_Hair_Coily_Afro.WI_Hair_Coily_Afro",
             OPT + "/Grooms/Bindings/Hair/WI_Hair_M_Wavy.WI_Hair_M_Wavy"],
    "Eyebrows": [OPT + "/Grooms/Bindings/Eyebrows/WI_Brows_Thin.WI_Brows_Thin"],
    "Eyelashes": [OPT + "/Grooms/Bindings/Eyelashes/WI_Lashes_A.WI_Lashes_A"],
    "Beard": [OPT + "/Grooms/Bindings/Beards/WI_Beard_Full.WI_Beard_Full"],
}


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
            p = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)
            self.assertTrue(p["asset"].startswith("MHC_ITH_"))
            self.assertIsNotNone(p["grooms"]["Hair"]["item"], p["asset"])
            self.assertIsNotNone(p["grooms"]["Eyebrows"]["item"])
            self.assertIsNotNone(p["outfit"]["item"], p["asset"])
            self.assertIn(p["outfit"]["primary"], self.sets["palette"])
            self.assertTrue(0.0 <= p["skin"]["u"] <= 1.0)
            kids = e["metahuman"]["bodyBand"] in ("baby", "toddler", "child")
            self.assertEqual(p["body"]["needsBodyBands"], kids)
            if kids:
                self.assertTrue(0.3 < p["body"]["constraints"]["chestShare"] < 0.8)
                self.assertNotIn("Beard", p["grooms"])
            else:
                self.assertGreater(p["body"]["constraints"]["height"], 120)

    def test_plans_are_deterministic(self):
        e = self.cast["cast"][0]
        a = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)
        rev = {k: list(reversed(v)) for k, v in FAKE_GROOMS.items()}
        b = M.plan_for(e, self.sets, list(reversed(FAKE_OUTFITS)), rev)
        self.assertEqual(a, b)

    def test_without_items_plans_still_work(self):
        p = M.plan_for(self.cast["cast"][0], self.sets)
        self.assertIsNone(p["outfit"]["item"])
        self.assertIsNone(p["grooms"]["Hair"]["item"])

    def test_outfit_follows_our_garments(self):
        e = dict(self.cast["cast"][0])
        e["outfit"] = [{"slot": "top", "name": "Cropped Hoodie", "colour": "teal"},
                       {"slot": "bottom", "name": "Straight Jeans", "colour": "denim"},
                       {"slot": "headwear", "name": "Hard Hat", "colour": "mustard"}]
        o = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["outfit"]
        self.assertTrue(o["item"].endswith("WI_Hoodie_Jeans"))
        self.assertEqual((o["primary"], o["secondary"]), ("teal", "denim"))
        self.assertEqual(o["skipped"], ["Hard Hat"])
        e["outfit"] = [{"slot": "fullbody", "name": "Ditsy Floral Midi Dress", "colour": "sage"}]
        self.assertTrue(M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["outfit"]["item"].endswith("WI_Dress_Summer"))
        e["outfit"] = [{"slot": "fullbody", "name": "Snap Onesie", "colour": "sky"}]
        self.assertTrue(M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["outfit"]["item"].endswith("WI_DefaultGarment"))

    def test_hair_follows_curl_and_beards_only_on_bearded_men(self):
        e = dict(self.cast["cast"][0])
        e["metahuman"] = dict(e["metahuman"], groom="coily")
        e.update(sex="m", age=40.0, beard=0.9, bald=0.0)
        p = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)
        self.assertTrue(p["grooms"]["Hair"]["item"].endswith("WI_Hair_Coily_Afro"))
        self.assertIsNotNone(p["grooms"]["Beard"]["item"])
        e.update(sex="f")
        self.assertNotIn("Beard", M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["grooms"])
        e.update(bald=0.9)
        self.assertTrue(M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["grooms"]["Hair"]["item"].endswith("WI_Hair_Buzz"))

    def test_keyword_rules(self):
        top = self.sets["slots"]["top"]
        self.assertIn("hoodie", M.garment_keywords(top, "Cropped Hoodie"))
        self.assertIn("shirt", M.garment_keywords(top, "Heavy Flannel Work Shirt"))
        self.assertIsNone(M.pick_item(["gown"], FAKE_OUTFITS, "k"))
        self.assertFalse(M.keyword_hit("tee", "WI_Steel_Boots"))

    def test_folder_names_never_match(self):
        items = ["/MetaHumanCharacter/Short/WI_Beard_Full", "/MetaHumanCharacter/Hair/WI_Tee.WI_Tee"]
        self.assertIsNone(M.pick_item(["short"], items, "k"))
        self.assertEqual(M.pick_item(["tee"], items, "k"), items[1])

    def test_palette_covers_the_csv(self):
        import csv
        with open(os.path.join(DATA, "wardrobe.csv"), encoding="utf-8-sig") as f:
            rows = list(csv.DictReader(f))
        tokens = {t for r in rows for t in r["palette"].split("|")}
        self.assertEqual(tokens, set(self.sets["palette"]))
        self.assertEqual({r["slot"] for r in rows}, set(self.sets["slots"]))
        lin = M.srgb_to_linear("#FFFFFF")
        self.assertAlmostEqual(lin[0], 1.0)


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
