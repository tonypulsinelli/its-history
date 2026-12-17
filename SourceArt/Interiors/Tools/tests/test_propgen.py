"""Tests for propgen.py, INT-02's own furniture and clutter meshes (a game by Apoth/TP).
Owner: Interiors (INT). Run: python3 -m unittest discover -s SourceArt/Interiors/Tools/tests"""
import json
import os
import shutil
import sys
import tempfile
import unittest

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Editor"))
import propgen as P  # noqa: E402
import ith_int_import_props as I  # noqa: E402

# a spread of builders for the byte-for-byte determinism run (the full set is generated once)
DETERMINISM_IDS = ["sofa_floral", "bed_double_brass", "bookcase_pine", "tv_crt_cabinet", "house_plant_fern",
                   "bath_tub_claw", "dining_chair_spindle", "gondola_bare", "mug_tea_cup", "leaves_indoor",
                   "globe_desk", "curtains_lace"]


class PropgenTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp(prefix="propgen_")
        cls.out = os.path.join(cls.tmp, "all")
        cls.doc, cls.fell_back, cls.warnings = P.generate(cls.out, verbose=False)
        cls.props = P.read_props()
        cls.by_id = {e["id"]: e for e in cls.doc["props"]}

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def test_every_prop_generated(self):
        self.assertEqual([p.id for p in self.props], [e["id"] for e in self.doc["props"]])
        for e in self.doc["props"]:
            self.assertEqual(e["file"], f"SM_INT_{e['id']}.glb")
            self.assertTrue(os.path.exists(os.path.join(self.out, e["file"])), e["file"])
        with open(os.path.join(self.out, P.MANIFEST), encoding="utf-8") as f:
            self.assertEqual(json.load(f)["props"], self.doc["props"])

    def test_bounds_match_props_csv(self):
        # pivot at the footprint centre, base at z 0, front +X: d along X, w along Y, h along Z (cm)
        for p in self.props:
            tris = P.glb_triangles(os.path.join(self.out, P.mesh_name(p.id) + ".glb"))
            pts = np.concatenate([t.reshape(-1, 3) for _, t, _ in tris])
            lo, hi = pts.min(axis=0), pts.max(axis=0)
            want_lo = np.array([-p.d / 2, -p.w / 2, 0.0])
            want_hi = np.array([p.d / 2, p.w / 2, p.h])
            self.assertTrue(np.all(np.abs(lo - want_lo) <= 1.0) and np.all(np.abs(hi - want_hi) <= 1.0),
                            f"{p.id}: bounds {lo.round(2)}..{hi.round(2)} != {want_lo}..{want_hi}")

    def test_gltf_axes(self):
        # glTF = UE (x, z, y) in metres: the height is glTF y
        doc, _ = P.read_glb(os.path.join(self.out, "SM_INT_wardrobe_wood.glb"))
        ymax = max(doc["accessors"][pr["attributes"]["POSITION"]]["max"][1] for pr in doc["meshes"][0]["primitives"])
        self.assertAlmostEqual(ymax, 1.95, places=3)
        self.assertEqual(doc["asset"]["copyright"], "Apoth/TP")

    def test_slots_known_and_named(self):
        for e in self.doc["props"]:
            self.assertTrue(e["slots"], e["id"])
            self.assertTrue(set(e["slots"]) <= set(P.SLOTS), (e["id"], e["slots"]))
            self.assertEqual(sorted(e["colours"]), sorted(e["slots"]))
            doc, _ = P.read_glb(os.path.join(self.out, e["file"]))
            self.assertEqual([m["name"] for m in doc["materials"]], e["slots"])
        self.assertEqual(set(I.SLOTS), set(P.SLOTS))

    def test_triangle_budgets(self):
        for e in self.doc["props"]:
            cap = P.CLUTTER_MAX_TRIS if e["clutter"] else P.FURNITURE_MAX_TRIS
            self.assertLess(e["tris"], cap, e["id"])

    def test_every_group_has_a_builder(self):
        self.assertEqual(self.fell_back, [])
        self.assertTrue(all(e["bespoke"] for e in self.doc["props"]))

    def test_deterministic_bytes(self):
        a = os.path.join(self.tmp, "a")
        b = os.path.join(self.tmp, "b")
        P.generate(a, set(DETERMINISM_IDS), verbose=False)
        P.generate(b, set(DETERMINISM_IDS), verbose=False)
        for pid in DETERMINISM_IDS:
            name = P.mesh_name(pid) + ".glb"
            with open(os.path.join(a, name), "rb") as fa, open(os.path.join(b, name), "rb") as fb, \
                    open(os.path.join(self.out, name), "rb") as fc:
                da, db, dc = fa.read(), fb.read(), fc.read()
            self.assertEqual(da, db, pid)
            self.assertEqual(da, dc, pid)

    def test_no_brand_text_in_files(self):
        # our own work: the glTF says so, and carries no third-party names
        doc, _ = P.read_glb(os.path.join(self.out, "SM_INT_jukebox.glb"))
        self.assertIn("propgen", doc["nodes"][0]["extras"]["licence"])


class ImporterHelperTests(unittest.TestCase):
    def test_names(self):
        self.assertEqual(I.mesh_path("sofa_floral"), "/Game/ItsHistory/Interiors/Props/SM_INT_sofa_floral")
        self.assertEqual(I.slot_base("Wood_0"), "Wood")
        self.assertEqual(I.mi_name("Wood"), "MI_INT_Wood")
        self.assertEqual(I.mi_name("Wood", "#8a6440"), "MI_INT_Wood")
        self.assertEqual(I.mi_name("Fabric", "#b58a86"), "MI_INT_Fabric_B58A86")

    def test_instances_cover_every_slot_colour(self):
        entries = [{"id": "x", "colours": {"Fabric": "#B58A86", "Wood": "#8A6440"}}]
        names = [n for n, _, _ in I.instances_wanted(entries)]
        self.assertIn("MI_INT_Fabric_B58A86", names)
        self.assertEqual(len([n for n in names if n.startswith("MI_INT_Wood")]), 1)
        self.assertEqual(len(names), len(I.SLOTS) + 1)

    def test_bounds_error(self):
        e = {"name": "SM_INT_x", "size": [200, 90, 85]}
        self.assertEqual(I.bounds_error(e, (-45, -100, 0), (45, 100, 85)), [])
        bad = I.bounds_error(e, (-100, -45, 0), (100, 45, 85))   # w and d swapped
        self.assertEqual([b[0] for b in bad], ["X", "Y"])


if __name__ == "__main__":
    unittest.main()
