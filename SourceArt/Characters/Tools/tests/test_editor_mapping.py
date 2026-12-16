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
DEFAULT = OPT + "/Clothing/WI_DefaultGarment.WI_DefaultGarment"
FAB = "/Game/Fab/MetaHuman"
FAKE_OUTFITS = [DEFAULT, FAB + "/WI_Hoodie.WI_Hoodie", FAB + "/WI_Jeans.WI_Jeans", FAB + "/WI_Boots.WI_Boots",
                FAB + "/WI_Dress_Summer_Female.WI_Dress_Summer_Female", FAB + "/WI_Shirt_Mens.WI_Shirt_Mens",
                FAB + "/WI_Chinos.WI_Chinos"]
# Real groom item names from the UE 5.8.4 run on Tony's PC (16 Dec 2026).
GROOM_NAMES = {
    "Beard": ['WI_Beard_L_Full', 'WI_Beard_L_Messy', 'WI_Beard_M_Curly', 'WI_Beard_M_MuttonChops', 'WI_Beard_M_Stubble', 'WI_Beard_S_Curly', 'WI_Beard_S_Full', 'WI_Beard_S_PencilThin', 'WI_Beard_S_Stubble', 'WI_Beard_S_Uneven', 'WI_Goatee_L_Scraggly', 'WI_Goatee_L_Wavy', 'WI_Goatee_M_Pointed', 'WI_Goatee_M_Soulpatch', 'WI_Goatee_S_ChinStrap', 'WI_Goatee_S_SoulpatchStrip'],
    "Eyebrows": ['WI_Eyebrows_L_Scraggly', 'WI_Eyebrows_L_Shaded', 'WI_Eyebrows_M_Dense', 'WI_Eyebrows_M_Fine', 'WI_Eyebrows_M_FlatThick', 'WI_Eyebrows_M_Full', 'WI_Eyebrows_M_Messy', 'WI_Eyebrows_M_Natural', 'WI_Eyebrows_M_Shaded', 'WI_Eyebrows_M_SlightArch', 'WI_Eyebrows_M_Slit', 'WI_Eyebrows_M_Swept', 'WI_Eyebrows_M_Thick', 'WI_Eyebrows_M_Thin', 'WI_Eyebrows_M_Unruly', 'WI_Eyebrows_M_Wide', 'WI_Eyebrows_S_FlatThin', 'WI_Eyebrows_S_Shaded'],
    "Eyelashes": ['WI_Eyelashes_L_Curl', 'WI_Eyelashes_L_SlightCurl', 'WI_Eyelashes_L_ThickCurl', 'WI_Eyelashes_S_Fine', 'WI_Eyelashes_S_Sparse', 'WI_Eyelashes_S_Thin'],
    "Hair": ['WI_Hair_L_AfroCurly', 'WI_Hair_L_MessyClumps', 'WI_Hair_L_Straight', 'WI_Hair_L_StraightBangs', 'WI_Hair_M_BobBangs', 'WI_Hair_M_BobCurly', 'WI_Hair_M_BobMessy', 'WI_Hair_M_BobSlick', 'WI_Hair_M_BobStraight', 'WI_Hair_M_FauxMohawk', 'WI_Hair_M_Layered', 'WI_Hair_M_Mohawk', 'WI_Hair_M_SideSweptFringe', 'WI_Hair_M_TwistedBraids', 'WI_Hair_S_360Waves', 'WI_Hair_S_AfroFade', 'WI_Hair_S_BaldingStubble', 'WI_Hair_S_BobLayered', 'WI_Hair_S_BrushCut', 'WI_Hair_S_BuzzCut', 'WI_Hair_S_Casual', 'WI_Hair_S_Clean', 'WI_Hair_S_Coil', 'WI_Hair_S_CoilBuzzCut', 'WI_Hair_S_Cornrows', 'WI_Hair_S_CurlyFade', 'WI_Hair_S_HairLoss', 'WI_Hair_S_LowPonytail', 'WI_Hair_S_Messy', 'WI_Hair_S_Pixie', 'WI_Hair_S_PulledBack', 'WI_Hair_S_RecedeMessy', 'WI_Hair_S_SideSweptFringe', 'WI_Hair_S_SlickBack', 'WI_Hair_S_SweptUp', 'WI_Hair_S_Updo', 'WI_Hair_S_UpdoBraids', 'WI_Hair_S_UpdoBuns'],
    "Mustache": ['WI_Mustache_L_Full', 'WI_Mustache_L_Handlebar', 'WI_Mustache_L_Messy', 'WI_Mustache_L_Scraggly', 'WI_Mustache_L_Stubble', 'WI_Mustache_L_Wavy', 'WI_Mustache_M_Curly', 'WI_Mustache_M_Gunslinger', 'WI_Mustache_M_Stubble', 'WI_Mustache_S_ChinStrap', 'WI_Mustache_S_Curly', 'WI_Mustache_S_Full', 'WI_Mustache_S_Horseshoe', 'WI_Mustache_S_PencilThin', 'WI_Mustache_S_Stubble', 'WI_Mustache_S_Uneven'],
    "Peachfuzz": ['WI_Peachfuzz_M_Thin'],
}
FOLDERS = {'Hair': 'Hair', 'Eyebrows': 'Eyebrows', 'Eyelashes': 'Eyelashes', 'Beard': 'Beards', 'Mustache': 'Mustaches', 'Peachfuzz': 'Peachfuzz'}
FAKE_GROOMS = {slot: [OPT + "/Grooms/Bindings/%s/%s.%s" % (FOLDERS[slot], n, n) for n in ns]
               for slot, ns in GROOM_NAMES.items()}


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
            o = p["outfit"]
            self.assertTrue(any(x["item"] for x in o["pieces"]) or o["default"] == DEFAULT, p["asset"])
            self.assertIn(o["primary"], self.sets["palette"])
            for x in o["pieces"]:
                if x["item"]:
                    self.assertIn(M.item_dress(x["item"], self.sets["itemDress"]), ("any", e["sex"]), p["asset"])
                    self.assertNotEqual(x["item"], DEFAULT)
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
        self.assertIsNone(p["outfit"]["default"])
        self.assertTrue(all(x["item"] is None for x in p["outfit"]["pieces"]))
        self.assertIsNone(p["grooms"]["Hair"]["item"])

    def test_outfit_layers_our_garments(self):
        e = dict(self.cast["cast"][0], sex="m")
        e["outfit"] = [{"slot": "shoes", "name": "Lace-Up Work Boots", "colour": "black"},
                       {"slot": "top", "name": "Cropped Hoodie", "colour": "teal"},
                       {"slot": "bottom", "name": "Straight Jeans", "colour": "denim"},
                       {"slot": "headwear", "name": "Hard Hat", "colour": "mustard"}]
        o = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["outfit"]
        got = [(x["slot"], x["item"].rsplit(".", 1)[-1]) for x in o["pieces"]]
        self.assertEqual(got, [("top", "WI_Hoodie"), ("bottom", "WI_Jeans"), ("shoes", "WI_Boots")])
        self.assertEqual((o["primary"], o["secondary"]), ("teal", "denim"))
        self.assertEqual(o["skipped"], ["Hard Hat"])
        self.assertIsNone(o["default"])

    def test_outfit_is_conventional_and_covers_the_body(self):
        e = dict(self.cast["cast"][0], sex="m")
        e["outfit"] = [{"slot": "fullbody", "name": "Ditsy Floral Midi Dress", "colour": "sage"}]
        o = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["outfit"]
        self.assertIsNone(o["pieces"][0]["item"])          # the women's dress is not offered to a man
        generic = {x["slot"]: x["item"] for x in o["pieces"][1:]}
        self.assertEqual(sorted(generic), ["bottom", "top"])  # generic top and bottom instead
        self.assertNotIn("Female", generic["top"] + generic["bottom"])
        self.assertIsNone(o["default"])
        e["sex"] = "f"
        o = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["outfit"]
        self.assertTrue(o["pieces"][0]["item"].endswith("WI_Dress_Summer_Female"))
        # Nothing but the default garment available: it goes on as the base layer.
        o = M.plan_for(e, self.sets, [DEFAULT], FAKE_GROOMS)["outfit"]
        self.assertEqual(o["default"], DEFAULT)

    def test_half_matched_outfit_gets_a_bottom(self):
        e = dict(self.cast["cast"][0], sex="m")
        e["outfit"] = [{"slot": "top", "name": "Oxford Button-Down", "colour": "sky"},
                       {"slot": "bottom", "name": "Elastic-Waist Trousers", "colour": "charcoal"},
                       {"slot": "shoes", "name": "Velcro Comfort Shoes", "colour": "black"}]
        items = [FAB + "/WI_Shirt_Mens.WI_Shirt_Mens", FAB + "/WI_Jeans.WI_Jeans", FAB + "/WI_Boots.WI_Boots"]
        o = M.plan_for(e, self.sets, items, FAKE_GROOMS)["outfit"]
        slots = {x["slot"] for x in o["pieces"] if x["item"]}
        self.assertIn("bottom", slots)
        picked = [x["item"] for x in o["pieces"] if x["item"]]
        self.assertEqual(len(picked), len(set(picked)))  # never the same item twice

    def test_epic_free_set_dresses_the_whole_cast(self):
        # The 20 items claimed from Fab on 16 Dec 2026 (asset names guessed from the listing titles).
        names = ["Jeans", "SlimJeans", "Boots", "ChelseaBoots", "Hoodie", "Sweater", "TechwearOutfit", "Shorts",
                 "CargoPants", "TShirt", "TuckedTShirt", "CropTop", "YogaPants", "Oxfords", "Loafers", "Flats",
                 "FlipFlops", "HighTops", "RunningShoes", "CasualSneakers"]
        items = [DEFAULT] + ["/Game/Fab/MH/WI_%s.WI_%s" % (n, n) for n in names]
        for e in self.cast["cast"]:
            o = M.plan_for(e, self.sets, items, FAKE_GROOMS)["outfit"]
            slots = {x["slot"] for x in o["pieces"] if x["item"]}
            self.assertTrue({"top", "bottom"} <= slots or "fullbody" in slots or o["default"], e["name"])
            for x in o["pieces"]:
                if x["item"] and (e["sex"] == "m" or e["age"] < 13):
                    self.assertNotRegex(x["item"], "CropTop|YogaPants" + ("|Flats" if e["sex"] == "m" else ""), e["name"])

    def test_item_sex_from_names(self):
        self.assertEqual(M.item_dress("/X/WI_Shirt_Mens.WI_Shirt_Mens"), "m")
        self.assertEqual(M.item_dress("/X/WI_MensShirt.WI_MensShirt"), "m")
        self.assertEqual(M.item_dress("/X/WI_WomensJacket.WI_WomensJacket"), "f")
        self.assertEqual(M.item_dress("/X/WI_F_Blouse.WI_F_Blouse"), "f")
        self.assertEqual(M.item_dress("/X/WI_Hair_M_Layered.WI_Hair_M_Layered"), "any")
        self.assertEqual(M.item_dress("/X/WI_Manchester_Coat.WI_Manchester_Coat"), "any")
        self.assertEqual(M.item_dress("/X/WI_Jeans.WI_Jeans"), "any")
        self.assertEqual(M.item_dress("/Mens/WI_Jeans.WI_Jeans"), "any")  # folders don't count

    def test_hair_follows_sex_curl_age_and_beards(self):
        e = dict(self.cast["cast"][0])
        e["metahuman"] = dict(e["metahuman"], groom="coily")
        e.update(sex="m", age=40.0, beard=0.9, bald=0.0)
        hair = lambda: M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)["grooms"]
        g = hair()
        self.assertTrue(any(k in g["Hair"]["item"] for k in ("AfroFade", "360Waves", "CoilBuzzCut", "S_Coil", "Cornrows")))
        self.assertIn("/Beards/", g["Beard"]["item"])
        self.assertIn("Eyebrows_M_", g["Eyebrows"]["item"])
        self.assertIn("Eyelashes_S_", g["Eyelashes"]["item"])
        e.update(sex="f")
        g = hair()
        self.assertNotIn("Beard", g)
        self.assertIn("Eyelashes_L_", g["Eyelashes"]["item"])
        e.update(sex="m", bald=0.9)
        self.assertTrue(any(k in hair()["Hair"]["item"] for k in ("BaldingStubble", "HairLoss", "RecedeMessy", "BuzzCut")))
        e.update(age=0.5, bald=0.0)
        self.assertTrue(any(k in hair()["Hair"]["item"] for k in ("S_Clean", "S_Casual", "S_Messy")))

    def test_every_groom_keyword_hits_a_real_item(self):
        g = self.sets["grooms"]
        lists = [g["hair"]["young"], g["eyebrows"]["f"], g["eyebrows"]["m"], g["eyelashes"]["f"], g["eyelashes"]["m"]]
        for sex in ("f", "m"):
            lists += [v for k, v in g["hair"][sex].items()]
        slots = ["Hair", "Eyebrows", "Eyebrows", "Eyelashes", "Eyelashes"] + ["Hair"] * (len(lists) - 5)
        for kws, slot in zip(lists, slots):
            for kw in kws:
                self.assertTrue(any(M.keyword_hit(kw, i) for i in FAKE_GROOMS[slot]), "%s in %s" % (kw, slot))

    def test_men_and_women_get_conventional_hair(self):
        for e in self.cast["cast"]:
            p = M.plan_for(e, self.sets, FAKE_OUTFITS, FAKE_GROOMS)
            item = p["grooms"]["Hair"]["item"]
            if e["sex"] == "m" and e["age"] >= 2:
                self.assertTrue("_Hair_S_" in item or "M_SideSweptFringe" in item, p["asset"])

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
