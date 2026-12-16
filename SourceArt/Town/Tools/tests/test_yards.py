"""Tests for the house-lot yards (fences, walks, driveways, mailboxes, back-yard props).
Run: python3 -m unittest SourceArt/Town/Tools/tests/test_yards.py -v"""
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
import yards  # noqa: E402
from landmarks import dist_point_segment  # noqa: E402
from test_townmesh import accessor  # noqa: E402
from meshtop import MeshTop  # noqa: E402

CM = 100.0
FENCES = ("fence_picket", "fence_chain")


def local_of(p, c, yaw):
    a = math.radians(yaw)
    dx, dy = p[0] - c[0], p[1] - c[1]
    return dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)


def inside(p, c, yaw, hx, hy, margin=0.0):
    lx, ly = local_of(p, c, yaw)
    return abs(lx) <= hx + margin and abs(ly) <= hy + margin


class YardTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.y = yards.Yards(cls.gen).run()
        cls.text = yards.dumps(cls.y.doc())
        cls.lots = {l["address"]: l for l in cls.gen.lots}
        cls.mesh_top = MeshTop(cls.gen)
        cls.dir = tempfile.mkdtemp()
        cls.glb = {}
        for did, mesh in cls.y.meshes.items():
            path = os.path.join(cls.dir, mesh.name + ".glb")
            tm.write_glb(mesh, path, {"district": did})
            cls.glb[did] = tm.read_glb(path)

    # ------------------------------------------------------------------ data file
    def test_walks_and_drives_meet_the_sidewalk_without_a_step_up(self):
        """Measured on the built street mesh: the slab at a walk's or driveway's street end is
        no more than 5 cm below the paving it meets."""
        n = 0
        for addr, (door, end, _) in self.y.walks.items():
            self._meets(addr, "walk_slab", end, door)
            n += 1
        for addr, (end, back) in self.y.drives.items():
            self._meets(addr, "drive_slab", end, back)
        self.assertGreater(n, 100)

    def test_mesh_budget(self):
        """Grey box: one static mesh per district, kept under 90k triangles."""
        for did, mesh in self.y.meshes.items():
            self.assertLess(mesh.triangle_count(), 90000, did)

    def test_runs_have_no_steps_between_slabs(self):
        """Walks and driveways are continuous: each slab's ends (z +- pitch) meet the next's."""
        runs = {}
        for r in self.y.instances:
            if r[0] in ("walk_slab", "drive_slab"):
                runs.setdefault((r[5], r[0]), []).append(r)
        self.assertGreater(len(runs), 150)
        for (addr, typ), rows in runs.items():
            step = (yards.WALK_STEP if typ == "walk_slab" else yards.DRIVE_STEP) / 2
            a = math.radians(rows[0][4])
            v = (-math.sin(a), math.cos(a))
            rows.sort(key=lambda r: r[1] * v[0] + r[2] * v[1])
            for p, q in zip(rows, rows[1:]):
                gap = ((q[1] - p[1]) * v[0] + (q[2] - p[2]) * v[1]) / CM
                end_p = p[3] / CM + math.tan(math.radians(p[7])) * step
                start_q = q[3] / CM - math.tan(math.radians(q[7])) * (step - max(0.0, 2 * step - gap))
                self.assertLess(abs(start_q - end_p), 0.4, (addr, typ, p, q))  # linear fits of a continuous profile

    def test_yard_cars_stand_on_their_driveway(self):
        for r in self.y.instances:
            if r[0] != "car":
                continue
            slabs = [d for d in self.y.instances if d[0] == "drive_slab" and d[5] == r[5]]
            self.assertTrue(slabs, r)
            near = min(slabs, key=lambda d: math.hypot(d[1] - r[1], d[2] - r[2]))
            self.assertLess(abs(r[3] - near[3] - yards.SLAB * CM), 0.35 * CM, (r, near))

    def _meets(self, addr, typ, end, other):
        L = math.hypot(other[0] - end[0], other[1] - end[1])
        d = ((other[0] - end[0]) / L, (other[1] - end[1]) / L)
        out = (end[0] - d[0] * 0.3, end[1] - d[1] * 0.3)
        hit = self.mesh_top.top(out)
        if hit is None:
            return  # the paving has a gap there (corner of a junction): nothing to meet
        first = min((r for r in self.y.instances if r[0] == typ and r[5] == addr),
                    key=lambda r: math.hypot(r[1] / CM - end[0], r[2] / CM - end[1]))
        top = max(z1 for k, b, z0, z1, a in self.y.pieces if a == addr and k == typ
                  and math.hypot(b.c[0] - first[1] / CM, b.c[1] - first[2] / CM) < 0.02)
        self.assertGreaterEqual(top, hit[0] - 0.05, (addr, typ, top, hit))

    def test_clear_of_street_furniture(self):
        """No yard piece stands on a street piece's ground footprint (street_dressing.json)."""
        with open(yards.STREET_DRESSING, encoding="utf-8") as f:
            sdoc = json.load(f)
        posts = []
        for row in sdoc["instances"]:
            t = sdoc["types"][row[0]]
            fx, fy = t.get("ground_cm", t["footprint_cm"])
            a = math.radians(row[4])
            posts.append(tg.Box((row[1] / CM, row[2] / CM), (math.cos(a), math.sin(a)), fx / 200.0, fy / 200.0))
        for typ, b, _, _, addr in self.y.pieces:
            for q in posts:
                if abs(q.c[0] - b.c[0]) < 10 and abs(q.c[1] - b.c[1]) < 10:
                    self.assertFalse(b.overlaps(q, 0.0), (typ, addr, b.c, q.c))

    def test_json_is_current(self):
        with open(yards.DATA_OUT, encoding="utf-8") as f:
            self.assertEqual(f.read().replace("\r\n", "\n"), self.text,
                             "Data/Town/yard_dressing.json is stale: run SourceArt/Town/Tools/yards.py")

    def test_deterministic(self):
        again = yards.dumps(yards.Yards(tg.generate()).run().doc())
        self.assertEqual(again, self.text)

    def test_format(self):
        doc = json.loads(self.text)
        self.assertEqual(doc["schema"], 1)
        self.assertEqual(doc["credit"], "A game by Apoth/TP")
        self.assertEqual(doc["planHash"], tg.plan_hash())
        self.assertLess(len(self.text.encode("utf-8")), 410 * 1024)
        rows = [ln for ln in self.text.splitlines() if ln.startswith('["')]
        self.assertEqual(len(rows), len(doc["instances"]))  # one instance per line
        for t, spec in doc["types"].items():
            self.assertEqual(len(spec["footprint_cm"]), 2)
            self.assertTrue(spec["height_cm"] > 0 and spec["note"], t)
        for r in doc["instances"]:
            self.assertEqual(len(r), 8 if r[0] in ("walk_slab", "drive_slab") else 7, r)
            self.assertIn(r[0], doc["types"])
            lot = self.lots[r[5]]
            self.assertEqual(r[6], lot["district"])
            self.assertEqual(lot["kind"], "House")
            self.assertFalse(lot.get("wren_street"))
        kinds = {r[0] for r in doc["instances"]}
        for k in ("walk_slab", "drive_slab", "mailbox", "swing_set", "clothesline", "garden_bed", "car") + FENCES:
            self.assertIn(k, kinds)

    # ------------------------------------------------------------------ keep-outs
    def test_nothing_in_wren_box(self):
        wx, wy = yards.WREN_BOX
        for kind, b, _, _, addr in self.y.pieces:
            for p in yards.points_of(b):
                self.assertFalse(abs(p[0]) < wx and abs(p[1]) < wy, (kind, addr, p))
        for did, (doc, binary) in self.glb.items():
            for prim in doc["meshes"][0]["primitives"]:
                for q in accessor(doc, binary, prim["attributes"]["POSITION"]):
                    self.assertFalse(abs(q[0]) < wx and abs(q[2]) < wy, (did, q))

    def test_nothing_in_footprints(self):
        for kind, b, _, _, addr in self.y.pieces:
            for lot in self.gen.lots:
                loc = lot["transform"]["location"]
                c = (loc[0] / CM, loc[1] / CM)
                if math.hypot(c[0] - b.c[0], c[1] - b.c[1]) > 40:
                    continue
                hx, hy = lot["footprint"][0] / 200.0, lot["footprint"][1] / 200.0
                fb = tg.Box(c, yards.frame(lot["transform"]["yaw"])[0], hx, hy)
                if kind == "walk_slab" and lot["address"] == addr:
                    self.assertFalse(b.overlaps(fb, -0.01), (kind, addr))  # touches its own door, no more
                else:
                    self.assertFalse(b.overlaps(fb, 0.5), (kind, addr, lot["address"]))

    def test_off_roads_and_sidewalks(self):
        segs = []
        for e in self.gen.roads["edges"]:
            half = e["width"] / 200.0 + e["sidewalk"] / 100.0
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            segs += [(a, q, half) for a, q in zip(pts, pts[1:])]
        for kind, b, _, _, addr in self.y.pieces:
            need = -0.03 if kind in ("walk_slab", "drive_slab") else 0.1
            for p in yards.points_of(b):
                for a, q, half in segs:
                    self.assertGreaterEqual(dist_point_segment(p, a, q) - half, need, (kind, addr, p))

    def test_off_river_cemetery_school_field_and_falls(self):
        t = self.gen.terrain
        cem = self.lots["Cemetery"]
        pc, ps = cem["parcel"]["centre"], cem["parcel"]["size"]
        with open(yards.LANDMARKS, encoding="utf-8") as f:
            pv = json.load(f)["landmarks"]["the_falls"]["placeVolume"]
        for kind, b, _, _, addr in self.y.pieces:
            for p in yards.points_of(b):
                d, hw = t.river_dist(p)
                self.assertGreater(d, hw, (kind, addr))
                self.assertFalse(inside(p, (pc[0] / CM, pc[1] / CM), cem["transform"]["yaw"], ps[0] / 200.0, ps[1] / 200.0))
                for (x0, y0, x1, y1), _, _ in t.grading:
                    self.assertFalse(x0 <= p[0] <= x1 and y0 <= p[1] <= y1, (kind, addr))
                self.assertFalse(inside(p, (pv["centre"][0] / CM, pv["centre"][1] / CM), 0.0,
                                        pv["size"][0] / 200.0, pv["size"][1] / 200.0), (kind, addr))

    # ------------------------------------------------------------------ fences
    def test_fences_stay_on_their_own_parcel(self):
        n = 0
        for kind, b, _, _, addr in self.y.pieces:
            if kind not in FENCES:
                continue
            lot = self.lots[addr]
            pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
            for p in b.corners():
                self.assertTrue(inside(p, (pc[0] / CM, pc[1] / CM), lot["transform"]["yaw"], ps[0] / 200.0, ps[1] / 200.0), addr)
            n += 1
        self.assertGreater(n, 1000)

    def test_fence_style_by_district(self):
        want = {"east_slope": "fence_picket", "bluff": "fence_picket", "the_flats": "fence_chain", "outskirts": "fence_chain"}
        fenced = set()
        for r in self.y.instances:
            if r[0] in FENCES:
                self.assertEqual(r[0], want.get(r[6]), r)
                fenced.add(r[5])
        houses = [l for l in self.gen.lots if l["kind"] == "House" and not l.get("wren_street")]
        for l in houses:
            if l["district"] in want:
                self.assertIn(l["address"], fenced)  # sim and reserve lots alike
            else:
                self.assertNotIn(l["address"], fenced)
        self.assertTrue(any(l.get("reserve") and l["address"] in fenced for l in houses))

    def test_gaps_at_walks_and_driveways(self):
        fences = {}
        for kind, b, _, _, addr in self.y.pieces:
            if kind in FENCES:
                fences.setdefault(addr, []).append(b)
        gaps = 0
        for addr, (door, end, _) in self.y.walks.items():
            lot = self.lots[addr]
            yaw = lot["transform"]["yaw"]
            u, v = yards.frame(yaw)
            mid = ((door[0] + end[0]) / 2, (door[1] + end[1]) / 2)
            walk = tg.Box(mid, u, 0.6, math.hypot(door[0] - end[0], door[1] - end[1]) / 2)
            rects = [walk]
            if addr in self.y.drives:
                a, b_ = self.y.drives[addr]
                rects.append(tg.Box(((a[0] + b_[0]) / 2, (a[1] + b_[1]) / 2), u, 1.2,
                                    math.hypot(a[0] - b_[0], a[1] - b_[1]) / 2))
            for f in fences.get(addr, []):
                for r in rects:
                    self.assertFalse(f.overlaps(r, 0.2), addr)
            # a picket front fence runs on both sides of the walk: a gap, not a missing fence
            if FENCES[0] in [x[0] for x in self.y.instances if x[5] == addr]:
                front = [f for f in fences.get(addr, []) if abs(f.u[0] * u[0] + f.u[1] * u[1]) > 0.99
                         and local_of(f.c, end, yaw)[1] < 1.0]
                xs = [local_of(f.c, end, yaw)[0] for f in front]
                if xs and min(xs) < 0 < max(xs):
                    gaps += 1
        self.assertGreater(gaps, 10)

    def test_reserve_fences_avoid_garages_and_sheds(self):
        self.assertTrue(self.y.outbuildings)
        for kind, b, _, _, addr in self.y.pieces:
            for k, oaddr, p, half, yaw in self.y.outbuildings:
                if math.hypot(p[0] - b.c[0], p[1] - b.c[1]) < 30:
                    self.assertFalse(b.overlaps(tg.Box(p, yards.frame(yaw)[0], half[0], half[1])), (kind, addr, oaddr))

    # ------------------------------------------------------------------ sim lots
    def test_every_sim_house_has_a_walk_to_the_street_and_a_mailbox(self):
        sim = [l for l in self.gen.lots if l["sim"] and l["kind"] == "House" and not l.get("wren_street")]
        self.assertGreater(len(sim), 100)
        mail = {}
        for r in self.y.instances:
            if r[0] == "mailbox":
                mail[r[5]] = (r[1] / CM, r[2] / CM)
        for l in sim:
            a = l["address"]
            self.assertIn(a, self.y.walks, a)
            door, end, street = self.y.walks[a]
            loc = l["transform"]["location"]
            ly = local_of(door, (loc[0] / CM, loc[1] / CM), l["transform"]["yaw"])
            self.assertAlmostEqual(ly[1], -l["footprint"][1] / 200.0, places=3)  # starts at the front wall
            self.assertAlmostEqual(ly[0], 0.0, places=3)
            best = 1e9
            for e in self.gen.roads["edges"]:
                if e["street"] != street:
                    continue
                half = e["width"] / 200.0 + e["sidewalk"] / 100.0
                pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
                best = min([best] + [dist_point_segment(end, p, q) - half for p, q in zip(pts, pts[1:])])
            self.assertLess(abs(best), 0.05, a)  # ends on the sidewalk (or verge) edge
            self.assertIn(a, mail, a)
            self.assertLess(math.hypot(mail[a][0] - end[0], mail[a][1] - end[1]), 2.0, a)
        # no reserve lot has a walk, a driveway or props
        for r in self.y.instances:
            if r[0] not in FENCES:
                self.assertTrue(self.lots[r[5]]["sim"], r)

    def test_driveways_on_about_three_quarters(self):
        sim = [l["address"] for l in self.gen.lots if l["sim"] and l["kind"] == "House" and not l.get("wren_street")]
        skipped = sum(1 for a in sim if yards.pick(a + "|drive", 4) == 0)
        self.assertTrue(0.15 < skipped / len(sim) < 0.35, skipped)
        for a in self.y.drives:
            self.assertNotEqual(yards.pick(a + "|drive", 4), 0)
        self.assertGreater(len(self.y.drives), len(sim) // 2)
        sides = {yards.pick(a + "|drive_side", 2) for a in self.y.drives}
        self.assertEqual(sides, {0, 1})
        cars = [r for r in self.y.instances if r[0] == "car"]
        self.assertTrue(cars)
        for r in cars:
            self.assertIn(r[5], self.y.drives)

    def test_props_never_in_footprint_and_in_back_yard(self):
        for kind, b, _, _, addr in self.y.pieces:
            if kind not in ("swing_set", "clothesline", "garden_bed"):
                continue
            l = self.lots[addr]
            loc = l["transform"]["location"]
            for p in b.corners():
                ly = local_of(p, (loc[0] / CM, loc[1] / CM), l["transform"]["yaw"])[1]
                self.assertGreater(ly, l["footprint"][1] / 200.0, (kind, addr))

    # ------------------------------------------------------------------ ground
    def test_everything_sits_on_the_ground(self):
        t = self.gen.terrain
        for r in self.y.instances:
            g = t.height((r[1] / CM, r[2] / CM)) * CM
            if r[0] in ("walk_slab", "drive_slab", "car"):  # may ramp up to a higher sidewalk
                self.assertGreaterEqual(r[3], g - 0.51, r)
            else:
                self.assertLessEqual(abs(r[3] - g), 0.51, r)
        for kind, b, z0, z1, addr in self.y.pieces:
            zs = [t.height(p) for p in yards.points_of(b)]
            self.assertLess(z0, min(zs), (kind, addr))       # bottom under the lowest ground
            self.assertGreaterEqual(z1, max(zs) - 1e-9)     # top at or over the highest

    # ------------------------------------------------------------------ meshes
    def test_glb_valid(self):
        levels = self.gen.outputs()[2]["districts"]
        self.assertEqual(set(self.y.meshes), {l["id"] for l in levels})
        for did, (doc, binary) in self.glb.items():
            name = doc["meshes"][0]["name"]
            self.assertTrue(name.startswith("SM_ITH_Town_Yard_"), name)
            self.assertEqual(name, yards.MESH_PREFIX + "".join(w.capitalize() for w in did.split("_")))
            self.assertEqual(doc["nodes"][0]["extras"]["credit"], "A game by Apoth/TP")
            self.assertTrue(doc["meshes"][0]["primitives"], did)
            for p in doc["meshes"][0]["primitives"]:
                pos = accessor(doc, binary, p["attributes"]["POSITION"])
                idx = accessor(doc, binary, p["indices"])
                self.assertTrue(idx and max(idx) < len(pos) and len(idx) % 3 == 0, did)
                for q in pos:
                    self.assertTrue(all(math.isfinite(c) for c in q))


if __name__ == "__main__":
    unittest.main()
