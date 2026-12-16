"""Tests for the landmark blockouts (TWN-08). Run: python3 -m unittest discover SourceArt/Town/Tools/tests"""
import json
import math
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import towngen as tg  # noqa: E402
import townmesh as tm  # noqa: E402
import landmarks as lmk  # noqa: E402
from test_townmesh import accessor  # noqa: E402

CM = 100.0


class LandmarkTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.b = lmk.Landmarks(cls.gen).run()
        cls.doc = cls.b.doc()
        cls.t = cls.gen.terrain
        cls.dir = tempfile.mkdtemp()
        cls.glb = {}
        for mesh in cls.b.meshes.values():
            path = os.path.join(cls.dir, mesh.name + ".glb")
            tm.write_glb(mesh, path)
            cls.glb[mesh.name] = tm.read_glb(path)

    def positions(self, name):
        doc, binary = self.glb[name]
        out = []
        for p in doc["meshes"][0]["primitives"]:
            out += [(q[0], q[2], q[1]) for q in accessor(doc, binary, p["attributes"]["POSITION"])]  # UE x, y, z
        return out

    def test_committed_file_is_current(self):
        with open(lmk.DATA_OUT, encoding="utf-8") as f:
            self.assertEqual(f.read().replace("\r\n", "\n"), lmk.dumps(self.doc),
                             "run SourceArt/Town/Tools/landmarks.py")

    def test_meshes_are_valid_and_named(self):
        self.assertEqual(set(self.glb), {"SM_ITH_Town_Landmark_Falls", "SM_ITH_Town_Landmark_School",
                                         "SM_ITH_Town_Landmark_Cemetery"})
        for name, (doc, binary) in self.glb.items():
            for p in doc["meshes"][0]["primitives"]:
                pos = accessor(doc, binary, p["attributes"]["POSITION"])
                idx = accessor(doc, binary, p["indices"])
                self.assertTrue(idx and max(idx) < len(pos), name)
        for lid, entry in self.doc["landmarks"].items():
            if entry["mesh"]:
                self.assertIn(entry["mesh"].rsplit("/", 1)[1], self.glb, lid)

    def test_deterministic(self):
        again = lmk.Landmarks(tg.generate()).run().doc()
        self.assertEqual(lmk.dumps(again), lmk.dumps(self.doc))

    def test_editor_script_imports_without_unreal(self):
        saved = list(sys.path)
        sys.path.insert(0, os.path.join(tg.ROOT, "SourceArt", "Town", "Editor"))
        try:
            import ith_town_landmarks as il
        finally:
            sys.path[:] = saved
        self.assertEqual(set(il.MESHES), set(self.glb))
        self.assertEqual(il.label("SM_ITH_Town_Landmark_Falls"), "ITH_Town_Landmark_Falls")
        for entry in self.doc["landmarks"].values():
            if entry["mesh"]:
                name = entry["mesh"].rsplit("/", 1)[1]
                self.assertEqual(entry["mesh"], "%s/%s/StaticMeshes/%s" % (il.streets.MESH_PATH, name, name))

    # ---------------------------------------------------------------- the Falls
    def test_the_falls_has_a_real_drop_and_a_cave(self):
        g = self.b.falls_geo
        self.assertGreater(g["up"] - g["pool"], 7.5)
        self.assertLess(g["lip_top"], g["up"], "water runs over the lip")
        self.assertGreater(g["lip_top"], g["up"] - 0.5)
        # the curtain falls in front of the ledge, close enough to touch the spray
        self.assertLess(g["foot_y"], g["ledge_y0"])
        self.assertLess(g["lip_y"], g["ledge_y0"])
        self.assertLess(g["ledge_y0"] - g["foot_y"], 2.5)
        # standing room behind it, and the ledge stays out of the pool
        self.assertGreater(g["lip_bot"] - g["ledge_top"], 2.2)
        self.assertGreater(g["ledge_top"], g["pool"] + 0.5)
        # the terrain under the cave is below the ledge (the heightfield can't overhang)
        for x in range(-290, int(g["x_e"]), 4):
            for y in (g["ledge_y0"], (g["ledge_y0"] + g["cave_back"]) / 2):
                self.assertLess(self.t.height((x, y)), g["ledge_top"], (x, y))

    def test_river_meets_the_lip(self):
        f = self.gen.plan["river"]["falls"]
        crest = f["crest"][0][1]
        self.assertAlmostEqual(self.t.river_surface((-275, crest + f["curtainY"][0])), self.b.falls_geo["up"], 3)
        self.assertAlmostEqual(self.t.river_surface((-275, crest + f["curtainY"][1])), self.b.falls_geo["pool"], 3)

    def test_banks_stand_above_the_upper_river(self):
        crest = self.gen.plan["river"]["falls"]["crest"][0][1]
        up = self.b.falls_geo["up"]
        for y in range(int(crest), int(crest) + 60, 5):
            d, hw = self.t.river_dist((-272, y))
            for side in (-1, 1):
                p = (-272 + side * (hw + 4), y)
                self.assertGreater(self.t.ground(p), up + 1.0, "bank floods at %s" % (p,))

    def test_the_stair_is_walkable_from_the_ledge_to_the_top(self):
        steps = self.b.stairs
        self.assertGreater(len(steps), 10)
        self.assertAlmostEqual(steps[0][4] - lmk.STEP_RISE, self.b.falls_geo["ledge_top"], 3)
        for x0, x1, y0, y1, z in steps:
            for x in (x0 + 0.05, x1 - 0.05):
                for y in (y0 + 0.1, (y0 + y1) / 2, y1 - 0.1):
                    self.assertLess(self.t.height((x, y)), z + 0.05, "terrain over step at %s" % ((x, y, z),))
        x0, x1, y0, y1, z = steps[-1]
        beside = max(self.t.height((x1 + 0.5, y0 - 1.5)), self.t.height((x1 + 0.5, y1 + 1.5)))
        self.assertLess(abs(z - beside), 0.4, "stair top doesn't meet the ground")

    def test_the_dare_rock_is_reachable_through_the_railing(self):
        dare = self.doc["landmarks"]["the_falls"]["anchors"]["dare_rock"]["location"]
        ys = sorted(p[1] for p in self.b.railing_posts)
        posts = [p for p in self.b.railing_posts if abs(p[1] - dare[1] / CM) <= 3.0]
        self.assertTrue(any(y < dare[1] / CM for y in ys) and any(y > dare[1] / CM for y in ys))
        # those posts exist on the rim but no railing is built across the gap
        m = self.b.meshes["SM_ITH_Town_Landmark_Falls"]
        rail = m.slots["Metal"][0]
        x_rim = min(p[0] for p in self.b.railing_posts)
        for p in rail:
            if abs(p[1] - dare[1] / CM) < 2.0 and abs(p[0] - x_rim) < 2.0:
                self.fail("railing across the way to the dare rock at %s" % (p,))

    def test_banks_by_the_lip_are_not_a_pit(self):
        g = self.b.falls_geo
        crest = self.gen.plan["river"]["falls"]["crest"][0][1]
        for x in range(int(g["x_e"]) + 1, int(g["x_e"]) + 10):
            for y in (crest + 2.5, crest + 3.5, crest + 4.5):  # north of the stair trench
                self.assertGreater(self.t.height((x, y)), g["lip_top"] - 0.5, "pit beside the lip at %s" % ((x, y),))

    def test_bleachers_sit_on_the_bank_not_under_it(self):
        m = self.b.meshes["SM_ITH_Town_Landmark_School"]
        pos = m.slots["Wood"][0]
        tops = {}
        for p in pos:
            key = (round(p[0], 2), round(p[1], 2))
            tops[key] = max(tops.get(key, -1e9), p[2])
        for (x, y), z in tops.items():
            self.assertGreater(z + 0.01, self.t.height((x, y)), "ground over the bleachers at %s" % ((x, y, z),))

    def test_railing_rails_sit_on_their_posts(self):
        self.assertTrue(self.b.railing_runs)
        for run in self.b.railing_runs:
            for a, b in zip(run, run[1:]):
                self.assertLessEqual(abs(self.t.height(a) - self.t.height(b)), 0.3, (a, b))

    def test_carving_is_on_a_built_rail(self):
        c = self.doc["landmarks"]["the_falls"]["anchors"]["railing_carving"]["location"]
        built = [q for r in self.b.railing_runs for q in r]
        self.assertTrue(any(abs(q[0] - c[0] / CM) < 0.01 and abs(q[1] - c[1] / CM) < 0.01 for q in built))

    def test_railing_stands_on_the_rim(self):
        for p in self.b.railing_posts:
            self.assertGreater(self.t.height(p), self.t.ground(p) - 0.31, p)

    def test_falls_anchors(self):
        f = self.doc["landmarks"]["the_falls"]
        self.assertEqual(f["simPlace"], "the_falls")
        a = f["anchors"]
        for k in ("dare_rock", "dare_witness", "behind_the_curtain", "railing_carving", "stair_top", "spray"):
            self.assertIn(k, a)
        up = self.b.falls_geo["up"] * CM
        self.assertGreater(a["dare_rock"]["location"][2], up, "dare rock is on dry ground")
        self.assertIn("ASK MARROW", a["railing_carving"]["note"])
        v = f["placeVolume"]
        for k in a:
            p = a[k]["location"]
            for i in range(3):
                self.assertLessEqual(abs(p[i] - v["centre"][i]), v["size"][i] / 2, "%s outside the place volume" % k)

    # ---------------------------------------------------------------- the school
    def test_field_is_graded_level(self):
        g = [g for g in self.gen.plan["terrain"]["grading"] if g["id"] == "pikes_field"][0]
        x0, y0, x1, y1 = g["rect"]
        level = self.doc["landmarks"]["schoolhouse"]["fieldLevel"] / CM
        for x in range(int(x0), int(x1) + 1, 5):
            for y in range(int(y0), int(y1) + 1, 10):
                self.assertAlmostEqual(self.t.height((x, y)), level, 2)

    def test_school_stays_on_its_parcel_and_off_the_school(self):
        lot = [l for l in self.gen.lots if l["address"] == "Schoolhouse"][0]
        pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
        for p in self.positions("SM_ITH_Town_Landmark_School"):
            self.assertLessEqual(abs(p[0] * CM - pc[0]), ps[0] / 2 + 1, p)
            self.assertLessEqual(abs(p[1] * CM - pc[1]), ps[1] / 2 + 1, p)
            self.assertFalse(self.b.in_lot(p, lot, 0.5), "on the Schoolhouse lot at %s" % (p,))

    def test_grading_leaves_lots_alone(self):
        g = [g for g in self.gen.plan["terrain"]["grading"] if g["id"] == "pikes_field"][0]
        x0, y0, x1, y1 = g["rect"]
        for l in self.gen.lots:
            loc = l["transform"]["location"]
            p = (loc[0] / CM, loc[1] / CM)
            d = math.hypot(max(x0 - p[0], 0, p[0] - x1), max(y0 - p[1], 0, p[1] - y1))
            r = math.hypot(*l["footprint"]) / 200.0
            self.assertGreater(d - r, g["blend"], "%s sits in the field's grading" % l["address"])

    # ---------------------------------------------------------------- the cemetery
    def test_plots(self):
        cp = self.doc["cemeteryPlots"]
        plots = cp["plots"]
        self.assertEqual(cp["founders"], 12)
        self.assertGreater(len(plots), 1000)
        lot = [l for l in self.gen.lots if l["address"] == "Cemetery"][0]
        pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
        falls = self.gen.plan["river"]["falls"]["plungePool"]
        prev_y = None
        for i, (x, y, z, yaw) in enumerate(plots):
            p = (x / CM, y / CM)
            self.assertLess(abs(x - pc[0]), ps[0] / 2, i)
            self.assertLess(abs(y - pc[1]), ps[1] / 2, i)
            self.assertFalse(self.b.near_road(p, 1.5), "plot %d on a road" % i)
            self.assertFalse(self.b.in_lot(p, lot, 1.5), "plot %d in the lodge" % i)
            self.assertAlmostEqual(z / CM, self.t.height(p), 1)
            self.assertAlmostEqual(yaw, math.degrees(math.atan2(falls[1] - p[1], falls[0] - p[0])), 0)
            if i >= cp["founders"]:
                if prev_y is not None:
                    self.assertLessEqual(y, prev_y, "burial order runs downhill")
                prev_y = y
        # founders' row is the top of the grounds
        top = min(plots[k][2] for k in range(cp["founders"]))
        self.assertGreater(top, max(p[2] for p in plots[cp["founders"]:]) - 50)
        # graves run along their stone's facing (about east): 3 m apart that way, 1.6 m across
        rows = {}
        for x, y, _, _ in plots[cp["founders"]:]:
            rows.setdefault(y, []).append(x)
        for xs in rows.values():
            for a, b in zip(xs, xs[1:]):
                self.assertGreaterEqual(b - a, 300 - 1)
        ys = sorted(rows)
        for a, b in zip(ys, ys[1:]):
            self.assertGreaterEqual(b - a, 160 - 1)
        seen = set()
        for x, y, _, _ in plots:
            key = (round(x / 50), round(y / 50))
            self.assertNotIn(key, seen, "two plots on one spot")
            seen.add(key)

    def test_cemetery_walls_leave_the_roads_open(self):
        for p in self.positions("SM_ITH_Town_Landmark_Cemetery"):
            self.assertFalse(self.b.near_road((p[0], p[1]), 0.0), "cemetery geometry on a road at %s" % (p,))

    # ---------------------------------------------------------------- town hall
    def test_town_hall_is_left_to_slice(self):
        th = self.doc["landmarks"]["town_hall"]
        self.assertIsNone(th["mesh"])
        for name in self.glb:
            for p in self.positions(name):
                self.assertFalse(abs(p[0]) < 92 and abs(p[1]) < 26, "%s inside Wren's box at %s" % (name, p))


if __name__ == "__main__":
    unittest.main()
