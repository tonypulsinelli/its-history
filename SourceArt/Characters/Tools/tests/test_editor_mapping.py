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
import ith_chr_import_fab as F  # noqa: E402
import ith_chr_portraits as P  # noqa: E402
import ith_chr_cast as X  # noqa: E402
import ith_chr_texcap as T  # noqa: E402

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


class FaceBank(unittest.TestCase):
    """CHR-02: townsfolk faces blend MetaHuman presets from their adult face values."""

    @classmethod
    def setUpClass(cls):
        cls.bank = load("face_bank.json")
        cls.doc = load("cast.json")
        cls.cast = cls.doc["cast"]

    def test_bank_lists_the_29_presets_once(self):
        names = [p["name"] for p in self.bank["presets"]]
        self.assertEqual(len(names), 29)
        self.assertEqual(len(set(names)), 29)
        self.assertTrue(all(p["sex"] in ("f", "m", "any") for p in self.bank["presets"]))
        self.assertIn("Apoth/TP", self.bank["about"])

    def test_one_face_per_person_at_every_age(self):
        faces = {}
        for e in self.cast:
            f = M.face_plan(e, self.bank)
            faces.setdefault(e["name"], set()).add(json.dumps(f, sort_keys=True))
        for name, seen in faces.items():
            self.assertEqual(len(seen), 1, name)

    def test_weights_and_sex(self):
        sexes = {p["name"]: p["sex"] for p in self.bank["presets"]}
        floor = self.bank["blend"]["minBaseWeight"]
        for e in self.cast:
            f = M.face_plan(e, self.bank)
            ws = [p["weight"] for p in f["presets"]]
            self.assertEqual(len(ws), self.bank["blend"]["count"])
            self.assertAlmostEqual(sum(ws), 1.0, places=3)
            self.assertGreaterEqual(ws[0] + 1e-6, floor)
            self.assertEqual(ws, sorted(ws, reverse=True))
            self.assertEqual(f["base"], f["presets"][0]["name"])
            for p in f["presets"]:
                self.assertIn(sexes[p["name"]], (e["sex"], "any"), (e["name"], p["name"]))
                self.assertTrue(p["path"].startswith(self.bank["presetRoot"] + "/"))

    def test_townsfolk_do_not_share_one_face(self):
        people = [t["name"] for t in self.doc["townsfolk"]]
        blends = set()
        bases = set()
        for name in people:
            e = next(x for x in self.cast if x["name"] == name)
            f = M.face_plan(e, self.bank)
            bases.add(f["base"])
            blends.add(tuple(p["name"] for p in f["presets"]))
        self.assertEqual(len(blends), len(people))
        self.assertGreaterEqual(len(bases), len(people) - 1)

    def test_deterministic_and_stable(self):
        e = self.cast[0]
        self.assertEqual(M.face_plan(e, self.bank), M.face_plan(dict(e), self.bank))
        self.assertEqual(M.face_direction("Ada", ["a", "b"]), M.face_direction("Ada", ["a", "b"]))
        self.assertTrue(all(-1.0 <= v <= 1.0 for v in M.face_direction("Ada", ["x"] * 3)))

    def test_empty_bank_means_no_face(self):
        self.assertIsNone(M.face_plan(self.cast[0], {"presets": [], "blend": self.bank["blend"]}))
        self.assertIsNone(M.plan_for(self.cast[0], load("wardrobe_sets.json"))["face"])
        self.assertIsNotNone(M.plan_for(self.cast[0], load("wardrobe_sets.json"), face_bank=self.bank)["face"])

    def test_kin_lean_on_the_same_preset(self):
        by = {e["name"]: M.face_plan(e, self.bank) for e in self.cast}
        self.assertEqual(by["Cleo"]["base"], by["Edie"]["base"])  # mother and daughter
        self.assertNotEqual(by["Edie"]["base"], by["Lena"]["base"])  # strangers

    def test_no_face_values_means_no_face(self):
        e = {k: v for k, v in self.cast[0].items() if k not in ("faceAdult", "morphs")}
        self.assertIsNone(M.face_plan(e, self.bank))

    def test_landmark_deltas(self):
        cur = [(0.0, 0.0, 0.0), (2.0, 0.0, 0.0)]
        a = [(10.0, 0.0, 0.0), (14.0, 0.0, 0.0)]   # wider, shifted
        b = [(0.0, 5.0, 0.0), (0.0, 5.0, 0.0)]     # all on one point
        d, used = M.landmark_deltas(cur, [("A", 1.0, a)])
        moved = [tuple(c[i] + x[i] for i in range(3)) for c, x in zip(cur, d)]
        self.assertEqual(moved, [(-1.0, 0.0, 0.0), (3.0, 0.0, 0.0)])  # A's shape, our centre
        d, used = M.landmark_deltas(cur, [("A", 0.5, a), ("B", 0.5, b)], strength=0.5)
        self.assertEqual(used, [["A", 0.5], ["B", 0.5]])
        self.assertEqual(d, [(0.0, 0.0, 0.0), (0.0, 0.0, 0.0)])  # blend shape equals ours
        self.assertEqual(M.landmark_deltas(cur, [("C", 1.0, [(0.0, 0.0, 0.0)])]), (None, []))

    def test_blend_coefficients(self):
        H = [0.0] * 9 + [3.0]                # header: one patch of 3 values (size at index 9)
        cur = H + [5.0, 0.0, 0.0]
        a = H + [5.0, 4.0, 2.0]
        b = H + [5.0, 0.0, 6.0]
        out, used = M.blend_coefficients(cur, [("A", 0.75, a), ("B", 0.25, b), ("C", 0.5, [1.0])])
        self.assertEqual(out, H + [5.0, 3.0, 3.0])
        self.assertEqual(used, [["A", 0.75], ["B", 0.25]])
        out, _ = M.blend_coefficients(cur, [("A", 1.0, a)], strength=0.5)
        self.assertEqual(out, H + [5.0, 2.0, 1.0])
        self.assertEqual(M.blend_coefficients(cur, [("C", 1.0, [1.0])]), (None, []))

    def test_blend_keeps_structure(self):
        H = [0.0] * 9 + [2.0]
        cur = H + [1.5, 0.0]
        # presets agree on a value the current face lacks: taken exactly, weights needn't sum to 1
        out, _ = M.blend_coefficients(cur, [("A", 0.333, H + [7.25, 1.0]), ("B", 0.334, H + [7.25, 2.0])])
        self.assertEqual(out[10], 7.25)
        self.assertEqual(out[:10], H)
        # another header (patch size 3) at the same length is never mixed in
        other = [0.0] * 9 + [3.0] + [9.0, 9.0]
        out, used = M.blend_coefficients(cur, [("A", 0.5, H + [1.5, 4.0]), ("X", 0.5, other)])
        self.assertEqual(used, [["A", 0.5]])
        self.assertEqual(M.blend_coefficients(cur, [("X", 1.0, other)]), (None, []))
        # a chained patch size (index 12 = 1 after the first patch of 2) must match too
        cur2 = H + [0.5, 0.5, 1.0, 0.25]
        self.assertEqual(M.coefficient_structure(cur2), [9, 12])
        out, used = M.blend_coefficients(cur2, [("A", 1.0, H + [3.0, 4.0, 1.0, 8.0]), ("B", 1.0, H + [3.0, 4.0, 2.0, 8.0])])
        self.assertEqual(used, [["A", 1.0]])
        self.assertEqual(out, H + [3.0, 4.0, 1.0, 8.0])

    def test_ranked_fallback(self):
        e = next(x for x in self.cast if x["name"] == "Lena")
        f = M.face_plan(e, self.bank)
        self.assertEqual([r[0] for r in f["ranked"][:3]], [p["name"] for p in f["presets"]])
        root = self.bank["presetRoot"]
        usable = {"Ada", "Sunita", "Zuri", "Sook-ja"}   # 79-landmark presets on the PC
        alt = M.pick_presets(f["ranked"], self.bank["blend"], root, usable)
        self.assertTrue(alt["presets"])
        self.assertTrue(all(p["name"] in usable for p in alt["presets"]))
        self.assertAlmostEqual(sum(p["weight"] for p in alt["presets"]), 1.0, places=3)
        self.assertEqual(M.pick_presets(f["ranked"], self.bank["blend"], root, set()), {"base": None, "presets": []})

    def test_patch_layout(self):
        # Two patches: [P, pose x8, n, coeffs...] as in UE 5.8.4 (22 patches, 1397 values).
        def vec(pose, c1, c2):
            return [2.0] + pose + [2.0] + c1 + pose + [1.0] + c2
        pose = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 155.0, 3.9]
        cur = vec(pose, [0.0, 0.0], [0.0])
        self.assertEqual(M.patch_layout(cur), [0, 9, 20])
        self.assertIsNone(M.patch_layout(cur + [0.0]))
        a = vec([1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 154.0, 3.5], [2.0, -1.0], [4.0])
        out, used = M.blend_coefficients(cur, [("A", 1.0, a)])
        self.assertEqual(out, a)
        self.assertEqual(used, [["A", 1.0]])
        bad = [2.0] + pose + [1.0] + [0.0, 0.0] + pose + [2.0] + [0.0]   # other patch sizes
        self.assertEqual(M.blend_coefficients(cur, [("B", 1.0, bad)]), (None, []))

    def test_original_cast_kept(self):
        first = self.cast[:14]
        self.assertEqual([(e["name"], e["age"]) for e in first[:7]],
                         [("Ada", 72.0), ("Bram", 72.0), ("Cleo", 45.0), ("Dev", 45.0),
                          ("Finn", 16.0), ("Edie", 8.0), ("Hana", 2.5)])
        self.assertTrue(all(e["group"] in ("family", "lineup") for e in first))
        self.assertTrue(all(e["group"] == "townsfolk" for e in self.cast[14:]))

    def test_townsfolk_lineup_is_complete(self):
        have = {(e["name"], e["age"]) for e in self.cast}
        town = self.doc["townsfolk"]
        self.assertEqual(len(town), 7)
        self.assertEqual(sum(1 for t in town if t["player"]), 1)
        for t in town:
            self.assertEqual(len(t["ages"]), 4)
            for age in t["ages"]:
                self.assertIn((t["name"], age), have)
        names = [M.asset_name(e) for e in self.cast]
        self.assertEqual(len(names), len(set(names)))
        self.assertTrue(all("faceAdult" in e for e in self.cast))
        sexes = {e["name"]: e["sex"] for e in self.cast}
        self.assertEqual(sorted(sexes[t["name"]] for t in town if not t["player"]), ["f", "f", "f", "m", "m", "m"])


# Real wardrobe item names imported from Epic's Fab packages on Tony's PC (run5, 16 Dec 2026).
REAL_FAB_NAMES = ["WI_OA_" + n for n in (
    "Boots Cargopants CasualSneakers Chelseaboots Crewneckt CrewnecktTk Flats Flipflops Hightop Hoodie Jeans "
    "Jeans_slm Jeansakn Jeansmcf Loafers Oxfords Runningshoes Shorts Sweater TCrop3QSlv TCropLngCufSlv TCropLngSlv "
    "TCropPushCufSlv Tshirt3QSlv TshirtLngCufSlv TshirtLngSlv TshirtPushCufSlv TshirtTk3QSlv TshirtTkLngCufSlv "
    "TshirtTkLngSlv TshirtTkPushCufSlv Yogaakn").split()]
REAL_FAB = ["/Game/Fab/MetaHumans/%s.%s" % (n, n) for n in REAL_FAB_NAMES] + [DEFAULT]


class RealFabItems(unittest.TestCase):
    def test_conventional_and_child_rules_hold_on_real_names(self):
        sets = load("wardrobe_sets.json")
        over = sets["itemDress"]
        for n in ("TCrop3QSlv", "Yogaakn", "Flats"):
            self.assertEqual(M.item_dress("/Game/Fab/MetaHumans/WI_OA_%s.WI_OA_%s" % (n, n), over), "f", n)
        used = set()
        for e in load("cast.json")["cast"]:
            o = M.outfit_plan(e, sets, REAL_FAB, e["faceKey"])
            for piece in o["pieces"]:
                item = (piece["item"] or "").lower()
                used.add(M.leaf(item))
                if e["sex"] == "m":
                    self.assertFalse(any(w in item for w in ("crop", "yoga", "flats")), (e["name"], item))
                if e["age"] < 13:
                    self.assertFalse(any(w in item for w in ("crop", "yoga")), (e["name"], e["age"], item))
        for want in ("wi_oa_cargopants", "wi_oa_runningshoes"):  # run-together names now match
            self.assertIn(want, used)


class CastBatches(unittest.TestCase):
    def test_batches_and_ledger(self):
        assets = ["a", "b", "c", "d"]
        dig = {"a": "1", "b": "2", "c": "3", "d": "4"}
        ledger = {"a": {"complete": True, "digest": "1"},      # done
                  "b": {"complete": True, "digest": "old"},    # plan changed: rebuild
                  "c": {"complete": False, "digest": "3"}}     # failed: retry
        # new plans first (b, d), the failure (c) after them
        self.assertEqual(M.cast_batch(assets, dig, ledger, 2), (["b", "d"], ["a"], ["c"]))
        self.assertEqual(M.cast_batch(assets, dig, {}, 10), (assets, [], []))

    def test_failures_cannot_starve_the_rest(self):
        assets = ["x%d" % i for i in range(8)]
        dig = {a: "1" for a in assets}
        ledger = {a: {"complete": False, "digest": "1", "tries": 1} for a in assets[:6]}
        todo, done, later = M.cast_batch(assets, dig, ledger, 6)
        self.assertEqual(todo[:2], ["x6", "x7"])
        ledger = {a: {"complete": False, "digest": "1", "tries": 3} for a in assets}
        self.assertEqual(M.cast_batch(assets, dig, ledger, 6), ([], assets, []))  # given up: run ends

    def test_plan_digest_is_stable(self):
        sets, bank = load("wardrobe_sets.json"), load("face_bank.json")
        e = load("cast.json")["cast"][0]
        d1 = M.plan_digest(M.plan_for(e, sets, REAL_FAB, None, bank))
        self.assertEqual(d1, M.plan_digest(M.plan_for(dict(e), sets, list(REAL_FAB), None, bank)))
        self.assertNotEqual(d1, M.plan_digest(M.plan_for(e, sets, [], None, bank)))


class Portraits(unittest.TestCase):
    def test_names(self):
        self.assertEqual(P.portrait_names(""), P.DEFAULT)
        self.assertEqual(P.portrait_names("MHC_ITH_Edie_8; MHC_ITH_Edie_8;MHC_ITH_Lena_72"),
                         ["MHC_ITH_Edie_8", "MHC_ITH_Lena_72"])
        cast = {M.asset_name(e) for e in load("cast.json")["cast"]}
        self.assertTrue(set(P.DEFAULT) <= cast)

    def test_one_person_per_run(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            names = ["A", "B", "C"]
            self.assertEqual(P.portrait_batch(names, d, 1), (["A"], [], ["B", "C"], []))
            for k, y in P.SHOTS:
                open(P.shot_file(d, "A", k, y), "w").close()
            self.assertEqual(P.portrait_batch(names, d, 1), (["B"], ["A"], ["C"], []))

    def test_failures_dont_block_the_queue(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            names = ["A", "B", "C"]
            # A failed once: people never tried go first, A is retried after them
            self.assertEqual(P.portrait_batch(names, d, 1, {"A": 1}), (["B"], [], ["C", "A"], []))
            # A always fails: given up after MAX_TRIES, the rest still run
            self.assertEqual(P.portrait_batch(names, d, 1, {"A": P.MAX_TRIES}), (["B"], [], ["C"], ["A"]))
            # left = this run + later; a partly shot person still counts
            open(P.shot_file(d, "B", *P.SHOTS[0]), "w").close()
            todo, done, later, gave = P.portrait_batch(names, d, 1, {"A": 3, "B": 1, "C": 1})
            self.assertEqual((len(todo) + len(later), done, gave), (2, [], ["A"]))
            # all done once every shot exists, whatever the ledger says
            for n in ("B", "C"):
                for k, y in P.SHOTS:
                    open(P.shot_file(d, n, k, y), "w").close()
            self.assertEqual(P.portrait_batch(names, d, 1, {"A": 3, "B": 5}), ([], ["B", "C"], [], ["A"]))
            self.assertTrue(P.ledger_path(d).endswith("portraits_ledger.json"))

    def test_ram_stops_dont_starve_the_queue(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            names = ["A", "B", "C"]
            # A was opened once and stopped by RAM: behind untried people, not given up
            self.assertEqual(P.portrait_batch(names, d, 1, {"A": 1}, 3, {"A": 1}), (["B"], [], ["C", "A"], []))
            # RAM stops don't use up real tries...
            self.assertEqual(P.portrait_batch(names, d, 1, {"A": 3, "B": 1, "C": 1}, 3, {"A": 3}),
                             (["B"], [], ["C", "A"], []))
            # ...but a person who always trips RAM is given up after MAX_RAM_STOPS
            n = P.MAX_RAM_STOPS
            self.assertEqual(P.portrait_batch(names, d, 1, {"A": n}, 3, {"A": n}), (["B"], [], ["C"], ["A"]))
            self.assertNotEqual(P.ram_path(d), P.ledger_path(d))
            C.write_json(P.ram_path(d), {"A": 2})
            self.assertEqual(P.read_ledger(d, P.ram_path), {"A": 2})

    def test_ledger_is_sanitised_and_written_whole(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(P.read_ledger(d), {})
            for bad in ([1, 2], "x", None):
                C.write_json(P.ledger_path(d), bad)
                self.assertEqual(P.read_ledger(d), {})
            C.write_json(P.ledger_path(d), {"A": 2, "B": None, "C": "x", "D": "3", "E": -1})
            self.assertEqual(P.read_ledger(d), {"A": 2, "D": 3})
            self.assertFalse(os.path.exists(P.ledger_path(d) + ".tmp"))
            with open(P.ledger_path(d), "w") as f:
                f.write('{"A": 2')                       # truncated by a kill
            self.assertEqual(P.read_ledger(d), {})

    def test_person_box_ignores_parts_at_the_origin(self):
        rig = 100000.0
        parts = [("Body", (0.0, 6.0, rig + 80.0), (25.0, 18.0, 80.0)),
                 ("Face", (0.0, 6.0, rig + 150.0), (10.0, 12.0, 12.0)),
                 ("Root", (0.0, 0.0, 0.0), (1.0, 1.0, 1.0)),          # left at the world origin
                 ("Sky", (0.0, 0.0, 0.0), (5e5, 5e5, 5e5))]          # far too big
        origin, extent, used = P.person_box(parts, rig)
        self.assertEqual(used, ["Body", "Face"])
        self.assertAlmostEqual(origin[2] - extent[2], rig)
        self.assertAlmostEqual(origin[2] + extent[2], rig + 162.0)
        # nobody near the rig: frame whatever is person-sized
        self.assertEqual(P.person_box(parts[2:3], rig)[2], ["Root"])
        self.assertIsNone(P.person_box(parts[3:], rig))

    def test_actor_box_cut_to_the_person(self):
        origin, extent, used = P.actor_box((0.0, 5.0, 50069.0), (45.0, 18.0, 50069.0), 100000.0)
        self.assertEqual(used, ["actor-cut"])
        self.assertAlmostEqual(origin[2] - extent[2], 100000.0)
        self.assertAlmostEqual(origin[2] + extent[2], 100138.0)
        self.assertEqual(P.actor_box((0, 0, 100080.0), (30, 30, 80.0), 100000.0)[2], ["actor"])

    def test_transient_paths(self):
        self.assertTrue(P.transient_path("/Engine/Transient.SkeletalMesh_12"))
        self.assertTrue(P.transient_path(""))
        self.assertFalse(P.transient_path("/MetaHumanCharacter/Body/IdentityTemplate/SKM_Body.SKM_Body"))
        self.assertFalse(P.transient_path("/Game/Fab/MetaHumans/OA_Jeans/SKM_Jeans.SKM_Jeans"))

    def test_low_memory_shots(self):
        self.assertEqual(P.shot_size("body"), (864, 1296))
        w, h = P.shot_size("body", 0.75)
        self.assertEqual((w % 8, h % 8), (0, 0))
        self.assertLess(w * h, 864 * 1296 * 0.6)
        self.assertTrue(any(c.startswith("r.DynamicGlobalIlluminationMethod 0") for c in P.LOWMEM_CVARS))

    def test_framing(self):
        import math
        origin, extent = (0.0, 0.0, 85.0), (25.0, 25.0, 85.0)     # a 170 cm person
        loc, rot = P.frame(origin, extent, "body", 0.0, aspect=1.5)
        half_v = math.atan(math.tan(math.radians(P.FOV) / 2) * 1.5)   # FOV is horizontal in UE
        self.assertAlmostEqual(math.atan((1.12 * 170 / 2) / loc[0]), half_v, places=6)
        self.assertEqual(rot, (0.0, 180.0, 0.0))
        face, rot = P.frame(origin, extent, "face", 90.0)
        self.assertAlmostEqual(face[0], 0.0, places=6)
        self.assertGreater(face[1], 0.0)
        self.assertEqual(rot[1], 270.0)
        self.assertAlmostEqual(face[2], 170 - 0.09 * 170)
        self.assertLess(face[1], loc[0])                          # face shot is closer
        self.assertTrue(P.shot_file("d", "MHC_ITH_Edie_8", "face", 90.0).endswith("MHC_ITH_Edie_8_face_090.png"))


class SkinSource(unittest.TestCase):
    def test_skin_follows_the_face_actually_used(self):
        plan = {"face": {"base": "Ada"}}
        self.assertEqual(X.skin_source(plan), "Ada")
        self.assertEqual(X.skin_source(plan, {"face": [["Bo", 0.3], ["Cleo", 0.5], ["Dee", 0.2]]}), "Cleo")
        self.assertEqual(X.skin_source(plan, {"face": [["bad"], None]}), "Ada")
        self.assertIsNone(X.skin_source({}, {}))
        saved = dict(X.FACE_CACHE)
        try:
            X.FACE_CACHE.clear()
            X.FACE_CACHE["Cleo"] = ({}, {"skin": {"face_texture_index": 42}})
            X.FACE_CACHE["Ada"] = ({}, {})
            self.assertEqual(X.base_skin(plan, {"face": [["Cleo", 0.6]]}), {"face_texture_index": 42})
            self.assertIsNone(X.base_skin(plan))            # old cache entry with no skin
            self.assertIsNone(X.base_skin({"face": {"base": "Zed"}}))
        finally:
            X.FACE_CACHE.clear()
            X.FACE_CACHE.update(saved)


class TexCap(unittest.TestCase):
    def test_needs_cap(self):
        self.assertTrue(T.needs_cap(8192, 8192, 0, 4096))
        self.assertTrue(T.needs_cap(8192, 4096, 8192, 4096))
        self.assertFalse(T.needs_cap(8192, 8192, 4096, 4096))     # already capped: re-runs change nothing
        self.assertFalse(T.needs_cap(8192, 8192, 2048, 4096))
        self.assertFalse(T.needs_cap(4096, 4096, 0, 4096))
        self.assertFalse(T.needs_cap(None, None, None, 4096))

    def test_roots(self):
        self.assertEqual(T.roots(""), T.DEFAULT_ROOTS)
        self.assertEqual(T.roots("/Game/A/; /Game/B;/Game/A"), ["/Game/A", "/Game/B"])


class FabImport(unittest.TestCase):
    def test_batches(self):
        paths = ["c/oa_a.mhpkg", "c/oa_b.mhpkg", "c/oa_c.mhpkg", "c/oa_d.mhpkg"]
        todo, done, later = F.batch_plan(paths, {"b"}, 2)
        self.assertEqual((todo, done, later), (["c/oa_a.mhpkg", "c/oa_c.mhpkg"], ["c/oa_b.mhpkg"], ["c/oa_d.mhpkg"]))
        if os.name != "nt":
            self.assertIsNone(F.memory_load())

    def test_package_list(self):
        text = '# Tony\'s launcher cache\n"C:\\Cache\\oa_jeans.mhpkg"\n\nC:\\Cache\\oa_boots.mhpkg  # boots\nC:\\Cache\\oa_jeans.mhpkg\n'
        self.assertEqual(F.parse_package_list(text), ["C:\\Cache\\oa_jeans.mhpkg", "C:\\Cache\\oa_boots.mhpkg"])
        self.assertEqual(F.parse_package_list("a.mhpkg;b.mhpkg; ;"), ["a.mhpkg", "b.mhpkg"])

    def test_package_key_and_skip(self):
        self.assertEqual(F.package_key("C:\\X\\UE_5.7\\oa_tshirtvariants.mhpkg"), "tshirtvariants")
        items = ["/Game/Fab/MetaHumans/SlimJeans/WI_SlimJeans.WI_SlimJeans"]
        self.assertFalse(F.already_imported("jeans", items))
        self.assertTrue(F.already_imported("slimjeans", items))
        self.assertTrue(F.already_imported("jeans", [], {"jeans": ["/Game/Fab/MetaHumans/OA_Jeans"]}))

    def test_skip_with_real_imports(self):
        # What the first PC import created (assets and wardrobe items, 16 Dec 2026).
        real = ["/Game/Fab/MetaHumans/" + n[3:] for n in REAL_FAB_NAMES] + \
               ["/Game/Fab/MetaHumans/" + n for n in REAL_FAB_NAMES]
        for key in F.KNOWN_ASSETS:
            self.assertTrue(F.already_imported(key, real), key)
        only_slim = ["/Game/Fab/MetaHumans/OA_Jeans_slm", "/Game/Fab/MetaHumans/WI_OA_Jeans_slm"]
        self.assertFalse(F.already_imported("jeans", only_slim))
        self.assertFalse(F.already_imported("techwearoutfit", real))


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
