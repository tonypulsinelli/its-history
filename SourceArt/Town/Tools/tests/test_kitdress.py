"""Tests for the kit-built district buildings (TWN-17). Run: python3 -m unittest discover SourceArt/Town/Tools/tests"""
import math
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
ROOT = os.path.abspath(os.path.join(TOOLS, "..", "..", ".."))
sys.path.insert(0, TOOLS)
sys.path.insert(0, os.path.join(ROOT, "SourceArt", "Town", "Editor"))
import towngen as tg  # noqa: E402
import districts as dist  # noqa: E402
import kitdress as kd  # noqa: E402
import ith_town_kit  # noqa: E402

CM = 100.0
WALLS = ("Wall", "Lancet", "Shopfront", "Parapet", "Plinth", "Roof", "Steeple", "Awning", "SignBand", "Steps")


def local(p, c, yaw):
    a = math.radians(yaw)
    dx, dy = p[0] - c[0], p[1] - c[1]
    return dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)


class KitDressTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.k = kd.KitDress(cls.gen)
        cls.mods = kd.kit_modules(full=True)
        cls.lots = {l["address"]: l for l in cls.gen.lots}

    def each_part(self, kinds=None):
        for row, b in self.k.buildings:
            if kinds and row["kind"] not in kinds:
                continue
            for part in b.parts:
                yield row, b, part, self.k.corners(row, part, self.mods[part[0]]["size"])

    def test_committed_json_is_current(self):
        self.assertEqual(kd.main(["--check"]), 0)

    def test_every_module_and_material_exists_in_worlds_kit(self):
        sys.path.insert(0, os.path.join(ROOT, "SourceArt", "World", "Editor"))
        import ith_common as C
        import ith_make_materials as M
        mis = {p["name"] for p in M.plan_instances(C.load_data("kit"), C.load_data("art_tokens"))}
        for row, b, part, _ in self.each_part():
            self.assertIn(part[0], self.mods)
            for slot, mi in list(b.palette.items()) + list((part[4] or {}).items()):
                self.assertIn(mi, mis, (row["lot"], slot))

    def test_every_kit_frame_is_built_and_every_shop_is_kit(self):
        shops = {l["address"] for l in self.gen.lots if l["kind"] == "Shop" and not l["sim"] and not l.get("wren_street")}
        built = {r["lot"] for r, _ in self.k.buildings if r["kind"] == "shop"}
        self.assertEqual(shops, built)
        self.assertEqual(len(self.k.buildings), len(self.k.d.kit_frames))
        self.assertEqual({r["kind"] for r, _ in self.k.buildings}, {"shop", "garage", "shed", "garden", "church"})
        sim = {l["address"] for l in self.gen.lots if l["sim"]}
        self.assertFalse(sim & {r["lot"] for r, _ in self.k.buildings})

    def test_nothing_in_wren_street(self):
        for row, _, part, cs in self.each_part():
            for x, y, _ in cs:
                self.assertFalse(abs(x) < dist.WREN_BOX[0] * CM and abs(y) < dist.WREN_BOX[1] * CM, (row["lot"], part[0]))

    def test_buildings_stay_on_their_parcels(self):
        for row, _, part, cs in self.each_part():
            lot = self.lots.get(row["lot"])
            if lot is None:
                continue
            pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
            for x, y, _ in cs:
                lx, ly = local((x, y), pc, lot["transform"]["yaw"])
                self.assertLessEqual(abs(lx), ps[0] / 2 + 10, (row["lot"], part[0]))
                self.assertLessEqual(abs(ly), ps[1] / 2 + 10, (row["lot"], part[0]))

    def test_church_on_its_site_facing_church_lane(self):
        row = [r for r, _ in self.k.buildings if r["kind"] == "church"][0]
        site = [s for s in self.gen.sites if s["id"] == "st_agnes"][0]["box"]
        yaw = math.degrees(math.atan2(site.u[1], site.u[0]))
        for r, _, part, cs in self.each_part(("church",)):
            for x, y, _ in cs:
                lx, ly = local((x / CM, y / CM), site.c, yaw)
                self.assertLessEqual(abs(lx), site.hu + 0.1, part[0])
                self.assertLessEqual(abs(ly), site.hv + 0.1, part[0])
        # the door side (local -Y) is the side nearer Church Lane
        tower, street = self.k.d.st_agnes_front
        c = (row["location"][0] / CM, row["location"][1] / CM)
        self.assertLess(local(street, c, row["yaw"])[1], 0)

    def test_nothing_on_a_road(self):
        roads = []
        for e in self.gen.roads["edges"]:
            half = e["width"] / 200.0 + e["sidewalk"] / 100.0
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            roads += [(a, b, half) for a, b in zip(pts, pts[1:])]
        for row, _, part, cs in self.each_part():
            for mid in [(c[0] / CM, c[1] / CM) for c in cs[::2]]:
                self.off_roads(roads, mid, w_extra=0.0, what=(row["lot"], part[0]))

    def off_roads(self, roads, mid, w_extra, what):
        for a, b, w in roads:
            ab = (b[0] - a[0], b[1] - a[1])
            l2 = ab[0] ** 2 + ab[1] ** 2
            t = min(max(((mid[0] - a[0]) * ab[0] + (mid[1] - a[1]) * ab[1]) / l2, 0), 1)
            d = math.hypot(mid[0] - a[0] - ab[0] * t, mid[1] - a[1] - ab[1] * t)
            self.assertGreater(d, w + w_extra, "%s %s sits on a road" % what)

    def test_buildings_meet_the_ground(self):
        """The plinth reaches below the ground everywhere under it; the floor is not buried."""
        t = self.gen.terrain
        for row, b in self.k.buildings:
            if row["kind"] == "garden":
                continue
            plinth = [p for p in b.parts if p[0] == "SM_Plinth_1x1"]
            self.assertEqual(len(plinth), 1, row["lot"])
            cs = self.k.corners(row, plinth[0], self.mods["SM_Plinth_1x1"]["size"])
            bottom = min(c[2] for c in cs)
            for x, y, _ in cs:
                g = t.height((x / CM, y / CM)) * CM
                self.assertLess(bottom, g - 20, row["lot"])
                self.assertLessEqual(g, row["location"][2] + 1.0, row["lot"])

    def test_hedges_sit_on_the_ground(self):
        t = self.gen.terrain
        for row, _, part, cs in self.each_part(("garden",)):
            mid = (sum(c[0] for c in cs) / len(cs), sum(c[1] for c in cs) / len(cs))
            g = t.height((mid[0] / CM, mid[1] / CM)) * CM
            self.assertAlmostEqual(min(c[2] for c in cs), g - 10.0, delta=1.0)

    def test_hedges_close_at_the_corners(self):
        """Every point along the garden's front and side lines lies inside some hedge piece."""
        for row, b in self.k.buildings:
            if row["kind"] != "garden":
                continue
            lot = self.lots[row["lot"]]
            fx, fy = lot["footprint"][0], lot["footprint"][1]
            boxes = []
            for mesh, (x, y, z), yaw, sc, _ in b.parts:
                size = self.mods[mesh]["size"]
                pts = [kd.rot(yaw, i * size[0], j * size[1] * sc[1]) for i in (0, 1) for j in (0, 1)]
                xs, ys = [x + p[0] for p in pts], [y + p[1] for p in pts]
                boxes.append((min(xs) - 0.5, max(xs) + 0.5, min(ys) - 0.5, max(ys) + 0.5))
            line = [(-fx / 2 + 40 + t * (fx - 80) / 60, -fy / 2 + 40) for t in range(61)]
            line += [(s * (fx / 2 - 40), -fy / 2 + t * (fy - 40) / 60) for s in (-1, 1) for t in range(61)]
            line += [(s * (fx / 2 - 1), -fy / 2 + 1) for s in (-1, 1)]  # the outer corners themselves
            for p in line:
                self.assertTrue(any(a <= p[0] <= b2 and c <= p[1] <= d for a, b2, c, d in boxes), (row["lot"], p))

    def test_walls_close_the_body(self):
        """Wall rows meet at the corners: the outer faces of a shop make one closed rectangle."""
        for row, b in self.k.buildings:
            if row["kind"] != "shop":
                continue
            plinth = [p for p in b.parts if p[0] == "SM_Plinth_1x1"][0]
            x0, y0 = plinth[1][0], plinth[1][1]
            w, d = plinth[3][0], plinth[3][1]
            walls = [p for p in b.parts if p[0].startswith("SM_Wall_") and p[1][2] < 100]
            xs, ys = [], []
            for mesh, (x, y, z), yaw, sc, _ in walls:
                size = self.mods[mesh]["size"]
                for i in (0, 1):
                    for j in (0, 1):
                        q = kd.rot(yaw, i * size[0], j * size[1] * sc[1])
                        xs.append(x + q[0])
                        ys.append(y + q[1])
            self.assertAlmostEqual(min(xs), x0, delta=0.01)
            self.assertAlmostEqual(max(xs), x0 + kd.CELL * w, delta=0.01)
            self.assertAlmostEqual(min(ys), y0, delta=0.01)
            self.assertAlmostEqual(max(ys), y0 + kd.CELL * d, delta=0.01)
            self.assertEqual(len(walls), 2 * (w + d), row["lot"])

    def test_stable(self):
        again = kd.KitDress(tg.generate())
        self.assertEqual(again.instances(), self.k.instances())

    def test_editor_plan(self):
        plan = ith_town_kit.plan(self.k)
        self.assertEqual(set(plan), {r["district"] for r, _ in self.k.buildings})
        total = 0
        for did, groups in plan.items():
            labels = [g["label"] for g in groups]
            self.assertEqual(len(labels), len(set(labels)))
            for g in groups:
                total += len(g["instances"])
                slots = set(self.mods[g["mesh"]].get("slots") or [])
                self.assertTrue(set(g["materials"]) <= slots, g["label"])
                for p in g["materials"].values():
                    self.assertTrue(p.startswith(kd.MI_PATH + "/MI_ITH_"))
                for i in g["instances"]:
                    self.assertEqual(len(i["custom"]), ith_town_kit.CUSTOM_DATA)
        self.assertEqual(total, sum(r["parts"] for r, _ in self.k.buildings))

    def test_blockout_keeps_only_what_the_kit_cannot_build(self):
        d = dist.Districts(self.gen, kit=True).run()
        for m in d.meshes.values():
            self.assertFalse(m.slots.get("Hedge", ([], [], []))[2], m.name)
        self.assertEqual(d.meshes["downtown"].triangle_count(), 0)
        self.assertEqual(d.meshes["bluff"].triangle_count(), 0)
        self.assertGreater(d.meshes["the_flats"].triangle_count(), 0)  # Undertow, Iron Bridge truss
        old = dist.Districts(self.gen, kit=False).run()
        self.assertEqual([p[:3] for p in old.placed], [p[:3] for p in d.placed])


if __name__ == "__main__":
    unittest.main()
