"""Tests for the district blockouts (TWN-07). Run: python3 -m unittest discover SourceArt/Town/Tools/tests"""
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
import districts as dist  # noqa: E402
from test_townmesh import accessor  # noqa: E402

CM = 100.0


def inside(p, c, yaw, hx, hy, margin=0.0):
    a = math.radians(yaw)
    dx, dy = p[0] - c[0], p[1] - c[1]
    lx = dx * math.cos(a) + dy * math.sin(a)
    ly = -dx * math.sin(a) + dy * math.cos(a)
    return abs(lx) <= hx + margin and abs(ly) <= hy + margin


class DistrictTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.d = dist.Districts(cls.gen).run()
        cls.dir = tempfile.mkdtemp()
        cls.glb = {}
        for did, mesh in cls.d.meshes.items():
            path = os.path.join(cls.dir, mesh.name + ".glb")
            tm.write_glb(mesh, path)
            cls.glb[did] = tm.read_glb(path)

    def positions(self, did):
        doc, binary = self.glb[did]
        out = []
        for p in doc["meshes"][0]["primitives"]:
            out += [(q[0], q[2], q[1]) for q in accessor(doc, binary, p["attributes"]["POSITION"])]
        return out

    def test_one_valid_mesh_per_district_level(self):
        levels = self.gen.outputs()[2]["districts"]
        self.assertEqual(set(self.d.meshes), {l["id"] for l in levels})
        for did, (doc, binary) in self.glb.items():
            for p in doc["meshes"][0]["primitives"]:
                pos = accessor(doc, binary, p["attributes"]["POSITION"])
                idx = accessor(doc, binary, p["indices"])
                self.assertTrue(idx and max(idx) < len(pos), did)

    def test_nothing_in_wren_street(self):
        for did in self.d.meshes:
            for p in self.positions(did):
                self.assertFalse(abs(p[0]) < dist.WREN_BOX[0] and abs(p[1]) < dist.WREN_BOX[1], (did, p))

    def test_every_non_sim_shop_is_built_and_no_sim_lot_is(self):
        shops = {l["address"] for l in self.gen.lots if l["kind"] == "Shop" and not l["sim"] and not l.get("wren_street")}
        built = {a for _, k, a, *_ in self.d.placed if k == "shop"}
        self.assertEqual(shops, built)
        sim = {l["address"] for l in self.gen.lots if l["sim"]}
        self.assertFalse(sim & {a for _, _, a, *_ in self.d.placed})

    def test_reserve_dressing_is_stable_and_varied(self):
        kinds = [k for _, k, *_ in self.d.placed if k in ("garden", "garage", "shed")]
        self.assertTrue({"garden", "garage", "shed"} <= set(kinds))
        again = dist.Districts(tg.generate()).run()
        self.assertEqual([p[:3] for p in again.placed], [p[:3] for p in self.d.placed])

    def test_dressing_stays_on_its_lot(self):
        lots = {l["address"]: l for l in self.gen.lots}
        for did, kind, key, c, half, yaw, _ in self.d.placed:
            if key not in lots:
                continue
            lot = lots[key]
            pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
            pyaw = lot["transform"]["yaw"]
            for sx in (-1, 1):
                for sy in (-1, 1):
                    a = math.radians(yaw)
                    q = (c[0] + sx * half[0] * math.cos(a) - sy * half[1] * math.sin(a),
                         c[1] + sx * half[0] * math.sin(a) + sy * half[1] * math.cos(a))
                    self.assertTrue(inside(q, (pc[0] / CM, pc[1] / CM), pyaw, ps[0] / 200, ps[1] / 200, 0.6),
                                    "%s %s leaves its parcel" % (kind, key))

    def test_nothing_on_a_road(self):
        roads = []
        for e in self.gen.roads["edges"]:
            half = e["width"] / 200.0 + (0 if e["class"] == "bridge" else e["sidewalk"] / 100.0)
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            roads += [(a, b, half, e["class"]) for a, b in zip(pts, pts[1:])]
        for did, kind, key, c, half, yaw, _ in self.d.placed:
            if kind == "iron_bridge":
                continue
            for a, b, w, cls in roads:
                ab = (b[0] - a[0], b[1] - a[1])
                l2 = ab[0] ** 2 + ab[1] ** 2
                t = min(max(((c[0] - a[0]) * ab[0] + (c[1] - a[1]) * ab[1]) / l2, 0), 1)
                d = math.hypot(c[0] - a[0] - ab[0] * t, c[1] - a[1] - ab[1] * t)
                self.assertGreater(d, w, "%s %s sits on a road" % (kind, key))

    def test_buildings_reach_the_ground(self):
        for did, kind, key, c, half, yaw, base in self.d.placed:
            if base is None:
                continue
            a = math.radians(yaw)
            for sx in (-1, 1):
                for sy in (-1, 1):
                    q = (c[0] + sx * (half[0] - 0.5) * math.cos(a) - sy * (half[1] - 0.5) * math.sin(a),
                         c[1] + sx * (half[0] - 0.5) * math.sin(a) + sy * (half[1] - 0.5) * math.cos(a))
                    self.assertLess(base, self.gen.terrain.height(q), "%s %s floats" % (kind, key))

    def test_gable_roofs_close_and_face_out(self):
        for ridge_x in (True, False):
            m = tm.Mesh("t")
            dist.gable(m, "Roof", (10.0, 20.0), (6.0, 4.0), 3.0, 2.0, yaw=30.0, ridge_along_x=ridge_x, overhang=0.0)
            path = os.path.join(self.dir, "g%d.glb" % ridge_x)
            tm.write_glb(m, path)
            doc, binary = tm.read_glb(path)
            prim = doc["meshes"][0]["primitives"][0]
            pos = [(q[0], q[2], q[1]) for q in accessor(doc, binary, prim["attributes"]["POSITION"])]
            idx = accessor(doc, binary, prim["indices"])
            slope_area, end_area = 0.0, 0.0
            for k in range(0, len(idx), 3):
                a, b_, c = (pos[i] for i in idx[k:k + 3])
                n = tm._cross(tm._sub(b_, a), tm._sub(c, a))  # in UE axes the mirror flips it
                n = (-n[0], -n[1], -n[2])
                area = math.sqrt(tm._dot(n, n)) / 2
                cen = ((a[0] + b_[0] + c[0]) / 3 - 10.0, (a[1] + b_[1] + c[1]) / 3 - 20.0)
                if abs(n[2]) / (2 * area) < 0.05:  # gable end: vertical, facing away from the centre
                    end_area += area
                    self.assertGreater(n[0] * cen[0] + n[1] * cen[1], 0, ridge_x)
                elif n[2] > 0:
                    slope_area += area
            span = 4.0 if ridge_x else 6.0
            length = 6.0 if ridge_x else 4.0
            self.assertAlmostEqual(end_area, 2 * span * 2.0 / 2, 3, ridge_x)
            self.assertAlmostEqual(slope_area, 2 * length * math.hypot(span / 2, 2.0), 3, ridge_x)

    def test_st_agnes_faces_church_lane(self):
        tower, street = self.d.st_agnes_front
        c = [s for s in self.gen.sites if s["id"] == "st_agnes"][0]["box"].c
        self.assertLess(math.hypot(tower[0] - street[0], tower[1] - street[1]),
                        math.hypot(c[0] - street[0], c[1] - street[1]))

    def test_truss_stands_on_the_deck(self):
        b = tm.Builder(self.gen).run()
        deck = b.streets_mesh.slots["Sidewalk"][0] + b.streets_mesh.slots["BridgeDeck"][0]
        for q, z in self.d.truss_posts:
            near = [p for p in deck if math.hypot(p[0] - q[0], p[1] - q[1]) < 0.6]
            self.assertTrue(near, "truss post off the deck at %s" % (q,))
            self.assertLess(abs(max(p[2] for p in near) - z), 0.2, q)

    def test_landmarks_are_built(self):
        kinds = {k for _, k, *_ in self.d.placed}
        self.assertTrue({"st_agnes", "tavern", "water_tower", "rivoli", "mall", "iron_bridge"} <= kinds)

    def test_editor_script_imports_without_unreal(self):
        saved = list(sys.path)
        sys.path.insert(0, os.path.join(tg.ROOT, "SourceArt", "Town", "Editor"))
        try:
            import ith_town_districts as itd
        finally:
            sys.path[:] = saved
        levels = itd.district_levels()
        self.assertEqual({d for d, _ in levels}, set(self.d.meshes))
        for did, path in levels:
            self.assertTrue(path.startswith("/Game/ItsHistory/Town/Levels/LI_Town_"), path)
        self.assertEqual(itd.label("the_flats"), "ITH_Town_District_TheFlats")


if __name__ == "__main__":
    unittest.main()
