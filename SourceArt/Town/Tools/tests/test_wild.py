"""Tests for the wild land (trees, fields, reeds) outside the lots.
Run: python3 -m unittest SourceArt/Town/Tools/tests/test_wild.py -v"""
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
import wild  # noqa: E402
from test_townmesh import accessor  # noqa: E402
from meshtop import MeshTop  # noqa: E402

CM = 100.0


def seg_dist(p, a, b):
    ab = (b[0] - a[0], b[1] - a[1])
    l2 = ab[0] ** 2 + ab[1] ** 2
    t = 0.0 if l2 < 1e-12 else min(max(((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1]) / l2, 0.0), 1.0)
    return math.hypot(p[0] - a[0] - ab[0] * t, p[1] - a[1] - ab[1] * t)


def in_box(p, c, u, hu, hv):
    dx, dy = p[0] - c[0], p[1] - c[1]
    return abs(dx * u[0] + dy * u[1]) < hu and abs(-dx * u[1] + dy * u[0]) < hv


class WildTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.t = cls.gen.terrain
        cls.mesh_top = MeshTop(cls.gen)
        cls.w = wild.Wild(cls.gen).run()
        cls.doc = cls.w.doc()
        cls.text = wild.dumps(cls.doc)
        cls.inst = [(k, x / CM, y / CM, z / CM, yaw, s, zone) for k, x, y, z, yaw, s, zone in cls.doc["instances"]]
        cls.dir = tempfile.mkdtemp()
        cls.glb = {}
        for zone, mesh in cls.w.meshes().items():
            if not mesh.triangle_count():
                continue  # not baked (wild.RUNTIME_ZONES), as main() skips it
            path = os.path.join(cls.dir, mesh.name + ".glb")
            tm.write_glb(mesh, path)
            cls.glb[zone] = tm.read_glb(path)

    def test_clear_of_street_and_yard_pieces(self):
        """Trunks keep PIECE_CLEAR off every street and yard piece's ground footprint."""
        boxes = []
        for path in (wild.STREET_DRESSING, wild.YARD_DRESSING):
            with open(path, encoding="utf-8") as f:
                doc = json.load(f)
            for row in doc["instances"]:
                t = doc["types"][row[0]]
                fx, fy = t.get("ground_cm", t["footprint_cm"])
                a = math.radians(row[4])
                u = (math.cos(a), math.sin(a))
                c = (row[1] / CM, row[2] / CM)
                if row[0] in ("walk_slab", "drive_slab"):  # and its mouth across the sidewalk
                    c = (c[0] + u[1] * wild.MOUTH / 2, c[1] - u[0] * wild.MOUTH / 2)
                    fy += wild.MOUTH * CM
                boxes.append((row[0], c, u, fx / 200.0, fy / 200.0))
        cells = {}
        for b in boxes:
            cells.setdefault((int(b[1][0] // 20), int(b[1][1] // 20)), []).append(b)
        for r in self.w.instances:
            p = (r[1] / CM, r[2] / CM)
            i, j = int(p[0] // 20), int(p[1] // 20)
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    for typ, c, u, hu, hv in cells.get((i + di, j + dj), ()):
                        self.assertFalse(in_box(p, c, u, hu + wild.PIECE_CLEAR - 0.01, hv + wild.PIECE_CLEAR - 0.01),
                                         (r, typ, c))

    def test_committed_file_is_current(self):
        with open(wild.DATA_OUT, encoding="utf-8") as f:
            self.assertEqual(f.read().replace("\r\n", "\n"), self.text, "run SourceArt/Town/Tools/wild.py")

    def test_deterministic(self):
        again = wild.Wild(tg.generate()).run()
        self.assertEqual(wild.dumps(again.doc()), self.text)

    def test_shape_and_size(self):
        d = json.loads(self.text)
        self.assertEqual(d["credit"], "A game by Apoth/TP")
        self.assertEqual(d["schema"], 1)
        self.assertEqual(set(d["types"]), {"oak", "maple", "pine", "birch", "willow", "shrub", "reeds", "orchard_apple"})
        for t in d["types"].values():
            self.assertTrue(t["height_cm"] > 0 and t["radius_cm"] > 0 and t["note"])
        for row in d["instances"]:
            self.assertEqual(len(row), 7)
            self.assertIn(row[0], d["types"])
            self.assertIn(row[6], wild.ZONES)
        for a in d["areas"]:
            self.assertIn(a["kind"], ("field", "orchard", "meadow"))
            self.assertGreaterEqual(len(a["polygon"]), 3)
        self.assertLess(len(self.text.encode("utf-8")), 500 * 1024)
        # one instance per line
        self.assertEqual(sum(1 for line in self.text.splitlines() if line.lstrip().startswith('["')), len(d["instances"]))

    def test_every_zone_and_type_is_used(self):
        zones = {i[6] for i in self.inst}
        self.assertEqual(zones, set(wild.ZONES))
        self.assertEqual({i[0] for i in self.inst}, set(wild.TYPES))
        self.assertEqual({a["kind"] for a in self.doc["areas"]}, {"field", "orchard", "meadow"})

    def test_on_the_ground_and_in_bounds(self):
        b0, b1 = self.gen.plan["bounds"]["min"], self.gen.plan["bounds"]["max"]
        for k, x, y, z, yaw, sc, zone in self.inst:
            if zone == "street_trees":  # on the sidewalk's top (the built mesh), else the ground
                hit = self.mesh_top.top((x, y))
                self.assertIsNotNone(hit, (k, x, y))
                self.assertAlmostEqual(z, max(hit[0], self.t.height((x, y))), delta=0.10)  # mesh bends on curves
            else:
                self.assertAlmostEqual(z, self.t.height((x, y)), delta=0.011)
            self.assertTrue(b0[0] < x < b1[0] and b0[1] < y < b1[1], (k, x, y))

    def test_no_crown_over_wren_box(self):
        for k, x, y, z, yaw, sc, zone in self.inst:
            r = wild.TYPES[k][1] * sc
            self.assertFalse(abs(x) < wild.WREN_BOX[0] + r - 0.01 and abs(y) < wild.WREN_BOX[1] + r - 0.01, (k, x, y))

    def test_nothing_in_wren_box(self):
        for k, x, y, *_ in self.inst:
            self.assertFalse(abs(x) < 92.0 and abs(y) < 26.0, (k, x, y))

    def test_off_every_road(self):
        segs = []
        for e in self.gen.roads["edges"]:
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            segs += [(e["street"], a, b, e["width"] / 200.0, e["sidewalk"] / 100.0) for a, b in zip(pts, pts[1:])]
        for k, x, y, z, yaw, s, zone in self.inst:
            for street, a, b, hw, sw in segs:
                d = seg_dist((x, y), a, b)
                own = zone == "street_trees" and street in dict(wild.STREET_TREES)
                if own and d < hw + sw + 0.01:
                    # a street tree stands on its own street's sidewalk, never on the carriageway or curb
                    self.assertGreaterEqual(d, hw + 0.3, (k, x, y, street))
                else:
                    self.assertGreaterEqual(d, hw + sw + 1.0, (k, x, y, zone, street))

    def test_street_trees_line_their_streets(self):
        trees = [i for i in self.inst if i[6] == "street_trees"]
        for sid, _ in wild.STREET_TREES:
            s = self.gen.streets[sid]
            half = self.gen.road_half(s)
            pts = [tuple(q) for q in s["points"]]
            mine = [i for i in trees if min(seg_dist((i[1], i[2]), a, b) for a, b in zip(pts, pts[1:])) < half]
            self.assertGreater(len(mine), 10, sid)

    def test_out_of_parcels_sites_and_reserved_ground(self):
        boxes = []
        for l in self.gen.lots:
            pc, ps, yaw = l["parcel"]["centre"], l["parcel"]["size"], math.radians(l["transform"]["yaw"])
            boxes.append((l["address"], (pc[0] / CM, pc[1] / CM), (math.cos(yaw), math.sin(yaw)), ps[0] / 200.0, ps[1] / 200.0))
        for s in self.gen.sites:
            b = s["box"]
            boxes.append((s["id"], b.c, b.u, b.hu, b.hv))
        for g in self.gen.plan["terrain"]["grading"]:
            x0, y0, x1, y1 = g["rect"]
            boxes.append((g["id"], ((x0 + x1) / 2, (y0 + y1) / 2), (1.0, 0.0), (x1 - x0) / 2, (y1 - y0) / 2))
        with open(wild.LANDMARKS, encoding="utf-8") as f:
            pv = json.load(f)["landmarks"]["the_falls"]["placeVolume"]
        boxes.append(("falls_place", (pv["centre"][0] / CM, pv["centre"][1] / CM), (1.0, 0.0),
                      pv["size"][0] / 200.0, pv["size"][1] / 200.0))
        for k, x, y, *_ in self.inst:
            for name, c, u, hu, hv in boxes:
                if abs(x - c[0]) < hu + hv and abs(y - c[1]) < hu + hv:
                    self.assertFalse(in_box((x, y), c, u, hu, hv), (k, x, y, name))

    def test_out_of_the_water(self):
        for k, x, y, *_ in self.inst:
            p = (x, y)
            d, hw = self.t.river_dist(p)
            self.assertGreater(d, hw, (k, p))
            if d < hw + 16.0:  # on the carved banks the ground stands over the river's surface
                self.assertGreater(self.t.height(p), self.t.river_surface(p) + 0.05, (k, p))
            for w in self.gen.plan["water"]:
                q = math.hypot((x - w["centre"][0]) / w["radius"][0], (y - w["centre"][1]) / w["radius"][1])
                self.assertGreater(q, 1.25, (k, p, w["id"]))

    def test_reeds_stand_at_the_waterline(self):
        for k, x, y, *_ in self.inst:
            if k == "reeds":
                self.assertLess(self.t.height((x, y)) - self.t.river_surface((x, y)), 1.5, (x, y))

    def crowns(self):
        for k, x, y, z, yaw, s, zone in self.inst:
            yield (k, zone) + wild.crown_of(k, x, y, z, s)

    def test_sightlines_are_clear(self):
        lines = []
        for sl in self.gen.plan["sightlines"]:
            a, b = tuple(sl["from"]), tuple(sl["to"])
            lines.append(((a[0], a[1], self.t.height(a) + 1.7), (b[0], b[1], self.t.height(b) + 10.0)))
        with open(wild.LANDMARKS, encoding="utf-8") as f:
            an = json.load(f)["landmarks"]["the_falls"]["anchors"]
        for frm in ("railing_carving", "coin_viewer"):
            for to in ("curtain_top", "spray"):
                fa, ta = an[frm]["location"], an[to]["location"]
                lines.append(((fa[0] / CM, fa[1] / CM, fa[2] / CM + 1.7), (ta[0] / CM, ta[1] / CM, ta[2] / CM)))
        for k, zone, c, r, z0, z1 in self.crowns():
            for a, b in lines:
                if seg_dist(c, a[:2], b[:2]) >= r:
                    continue
                L = math.hypot(b[0] - a[0], b[1] - a[1])
                n = int(L / 0.1) + 1
                for i in range(n + 1):  # sample the line every 10 cm through the crown's cylinder
                    t = i / n
                    p = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)
                    inside = math.hypot(p[0] - c[0], p[1] - c[1]) < r and z0 <= p[2] <= z1
                    self.assertFalse(inside, (k, zone, c, a, b))

    def test_crowns_clear_the_falls(self):
        with open(wild.LANDMARKS, encoding="utf-8") as f:
            pv = json.load(f)["landmarks"]["the_falls"]["placeVolume"]
        cx, cy = pv["centre"][0] / CM, pv["centre"][1] / CM
        hx, hy = pv["size"][0] / 200.0, pv["size"][1] / 200.0
        for k, zone, c, r, z0, z1 in self.crowns():
            self.assertFalse(abs(c[0] - cx) < hx + r and abs(c[1] - cy) < hy + r, (k, c))

    def test_trunk_spacing(self):
        grid = {}
        for n, (k, x, y, *_) in enumerate(self.inst):
            grid.setdefault((int(x // 10), int(y // 10)), []).append(n)
        for n, (k, x, y, *_) in enumerate(self.inst):
            for i in range(int(x // 10) - 1, int(x // 10) + 2):
                for j in range(int(y // 10) - 1, int(y // 10) + 2):
                    for m in grid.get((i, j), ()):
                        if m <= n:
                            continue
                        o = self.inst[m]
                        need = (wild.TYPES[k][4] + wild.TYPES[o[0]][4]) / 2.0
                        self.assertGreaterEqual(math.hypot(o[1] - x, o[2] - y), need - 0.015, (k, x, y, o[:3]))

    def test_founders_green_keeps_its_middle(self):
        oaks = [i for i in self.inst if i[6] == "founders_green"]
        self.assertTrue(6 <= len(oaks) <= 10)
        self.assertEqual({i[0] for i in oaks}, {"oak"})
        (cx, cy), rx, ry = self.w.green_clear
        for k, x, y, z, yaw, s, zone in self.inst:
            r = wild.TYPES[k][1] * s
            self.assertGreater(math.hypot((x - cx) / (rx + r), (y - cy) / (ry + r)), 1.0, (k, zone, x, y))

    def test_fields_are_clear_ground(self):
        for a in self.doc["areas"]:
            poly = [(q[0] / CM, q[1] / CM) for q in a["polygon"]]
            pts = poly + [(sum(q[0] for q in poly) / len(poly), sum(q[1] for q in poly) / len(poly))]
            for p in pts:
                self.assertIsNone(self.w.blocked(p, margin=0.0), (a["id"], p))

    def test_meshes_are_valid_and_within_budget(self):
        # TWN-16: street trees are placed by Slice's town director, so their zone isn't baked
        self.assertEqual(set(self.glb), set(wild.ZONES) - set(wild.RUNTIME_ZONES))
        self.assertTrue(any(i[6] == "street_trees" for i in self.inst))  # the rows stay as hints
        for zone, (doc, binary) in self.glb.items():
            self.assertEqual(doc["meshes"][0]["name"], wild.mesh_name(zone))
            tris = 0
            for p in doc["meshes"][0]["primitives"]:
                pos = accessor(doc, binary, p["attributes"]["POSITION"])
                nrm = accessor(doc, binary, p["attributes"]["NORMAL"])
                idx = accessor(doc, binary, p["indices"])
                self.assertEqual(len(pos), len(nrm))
                self.assertTrue(idx and max(idx) < len(pos) and len(idx) % 3 == 0, zone)
                self.assertTrue(all(math.isfinite(c) for q in pos for c in q))
                tris += len(idx) // 3
            self.assertGreater(tris, 0, zone)
            self.assertLessEqual(tris, wild.TRI_BUDGET, zone)

    def test_mesh_sits_where_the_instances_are(self):
        # every Bark/Leaves vertex is within one crown radius of some instance of its zone
        for zone, (doc, binary) in self.glb.items():
            inst = [i for i in self.inst if i[6] == zone]
            xs = [i[1] for i in inst]
            ys = [i[2] for i in inst]
            for p in doc["meshes"][0]["primitives"]:
                pos = accessor(doc, binary, p["attributes"]["POSITION"])
                mn, mx = (min(q[0] for q in pos), min(q[2] for q in pos)), (max(q[0] for q in pos), max(q[2] for q in pos))
                self.assertGreaterEqual(mn[0], min(xs) - 10.0, zone)
                self.assertLessEqual(mx[0], max(xs) + 10.0, zone)
                self.assertGreaterEqual(mn[1], min(ys) - 10.0, zone)
                self.assertLessEqual(mx[1], max(ys) + 10.0, zone)

    def test_check_flag(self):
        self.assertEqual(wild.main(["--check"]), 0)


if __name__ == "__main__":
    unittest.main()
