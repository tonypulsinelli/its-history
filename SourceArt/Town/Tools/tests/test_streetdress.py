"""Tests for the street furniture. Run: python3 -m unittest SourceArt/Town/Tools/tests/test_streetdress.py -v"""
import io
import contextlib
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
import streetdress as sd  # noqa: E402
from test_townmesh import accessor  # noqa: E402
from meshtop import MeshTop  # noqa: E402

CM = 100.0
LIGHTS = ("street_lamp", "light_pole", "power_pole_lamp")


def seg_dist(p, a, b):
    return sd.seg_dist(p, a, b)[0]


class StreetDressTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.s = sd.StreetDress(cls.gen).run()
        cls.mesh_top = MeshTop(cls.gen)
        cls.doc = cls.s.doc()
        cls.rows = cls.doc["instances"]
        cls.t = cls.gen.terrain
        cls.edges = cls.gen.roads["edges"]
        cls.pts = {e["id"]: [(q[0] / CM, q[1] / CM) for q in e["shape"]] for e in cls.edges}
        cls.dir = tempfile.mkdtemp()
        cls.glb = {}
        for did, mesh in cls.s.meshes.items():
            path = os.path.join(cls.dir, mesh.name + ".glb")
            tm.write_glb(mesh, path)
            cls.glb[did] = tm.read_glb(path)

    def xy(self, r):
        return (r[1] / CM, r[2] / CM)

    def of(self, *types):
        return [r for r in self.rows if r[0] in types]

    def positions(self, did):
        doc, binary = self.glb[did]
        out = []
        for p in doc["meshes"][0]["primitives"]:
            out += [(q[0], q[2], q[1]) for q in accessor(doc, binary, p["attributes"]["POSITION"])]
        return out

    # ------------------------------------------------------------------ the contract
    def test_json_is_current(self):
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(sd.main(["--check"]), 0, "run SourceArt/Town/Tools/streetdress.py")

    def test_shape_and_size(self):
        self.assertEqual(self.doc["schema"], 1)
        self.assertEqual(self.doc["credit"], "A game by Apoth/TP")
        self.assertEqual(self.doc["planHash"], tg.plan_hash())
        for r in self.rows:
            self.assertIn(r[0], self.doc["types"])
            self.assertIn(len(r), (8,) if r[0] == "parked_car" else (6, 7))
            self.assertIn(r[5], {d["id"] for d in self.gen.plan["districts"]})
        text = sd.dumps(self.doc)
        self.assertLess(len(text.encode("utf-8")), 300 * 1024)
        self.assertEqual(text.count("\n  [\""), len(self.rows), "one instance per line")

    def test_deterministic(self):
        again = sd.StreetDress(tg.generate()).run()
        self.assertEqual(sd.dumps(again.doc()), sd.dumps(self.doc))
        self.assertEqual({d: m.triangle_count() for d, m in again.meshes.items()},
                         {d: m.triangle_count() for d, m in self.s.meshes.items()})

    def test_every_type_is_used(self):
        self.assertEqual(set(self.doc["types"]), {r[0] for r in self.rows})

    # ------------------------------------------------------------------ keep-outs
    def test_nothing_in_wren_box(self):
        for r in self.rows:
            p = self.xy(r)
            self.assertFalse(abs(p[0]) < sd.WREN_BOX[0] and abs(p[1]) < sd.WREN_BOX[1], r)
        for did in self.s.meshes:
            for p in self.positions(did):
                self.assertFalse(abs(p[0]) < sd.WREN_BOX[0] and abs(p[1]) < sd.WREN_BOX[1], (did, p))

    def test_furniture_clears_the_travel_lanes(self):
        for r in self.rows:
            if r[0] == "parked_car":
                continue
            p = self.xy(r)
            for e in self.edges:
                pts = self.pts[e["id"]]
                d = min(seg_dist(p, a, b) for a, b in zip(pts, pts[1:]))
                self.assertGreaterEqual(d, e["width"] / 200.0 + 0.2, (r, e["street"]))
                if e["class"] == "bridge" and r[0] != "stop_sign":  # only its stop sign stands on the deck
                    self.assertGreater(d, e["width"] / 200.0 + e["sidewalk"] / CM, (r, "bridge"))

    def test_bridge_stop_sign_on_the_deck_clear_of_the_truss(self):
        import districts
        d = districts.Districts(self.gen)
        d.iron_bridge()
        bridge = [e for e in self.edges if e["class"] == "bridge"][0]
        on = [r for r in self.of("stop_sign")
              if min(seg_dist(self.xy(r), a, b) for a, b in zip(self.pts[bridge["id"]], self.pts[bridge["id"]][1:]))
              < bridge["width"] / 200.0 + bridge["sidewalk"] / CM]
        self.assertEqual(len(on), 1)
        for q, _ in d.truss_posts:
            self.assertGreater(math.hypot(q[0] - on[0][1] / CM, q[1] - on[0][2] / CM), 0.35)

    def test_nothing_in_footprints_river_falls_or_cemetery(self):
        cem = [l for l in self.gen.lots if l["kind"] == "Cemetery"][0]["parcel"]
        fv = self.s.falls_box
        for r in self.rows:
            p = self.xy(r)
            d, hw = self.t.river_dist(p)
            self.assertGreaterEqual(d, hw + 2.0, r)
            self.assertFalse(abs(p[0] - fv[0]) < fv[2] and abs(p[1] - fv[1]) < fv[3], r)
            self.assertFalse(abs(p[0] - cem["centre"][0] / CM) < cem["size"][0] / 200.0 and
                             abs(p[1] - cem["centre"][1] / CM) < cem["size"][1] / 200.0, r)
            for l in self.gen.lots:
                loc, yaw = l["transform"]["location"], math.radians(l["transform"]["yaw"])
                dx, dy = p[0] - loc[0] / CM, p[1] - loc[1] / CM
                lx = dx * math.cos(yaw) + dy * math.sin(yaw)
                ly = -dx * math.sin(yaw) + dy * math.cos(yaw)
                self.assertFalse(abs(lx) < l["footprint"][0] / 200.0 + 0.5 and abs(ly) < l["footprint"][1] / 200.0 + 0.5,
                                 (r, l["address"]))

    def test_on_the_ground(self):
        """Measured on the built street mesh: a piece on the paving stands on its top (within
        10 cm: the mesh is flat between 4 m sections and bends on curves, the crown adds 3 cm);
        off it, on the terrain."""
        for r in self.rows:
            p = self.xy(r)
            hit = self.mesh_top.top(p)
            want = hit[0] * CM if hit else self.t.height(p) * CM
            self.assertLessEqual(abs(r[3] - want), 10.0, (r, hit))

    # ------------------------------------------------------------------ junctions
    def near(self, node, types, radius=25.0):
        c = (node["location"][0] / CM, node["location"][1] / CM)
        return [r for r in self.of(*types) if math.hypot(self.xy(r)[0] - c[0], self.xy(r)[1] - c[1]) < radius]

    def test_every_controlled_junction_is_signed(self):
        for n in self.gen.roads["nodes"]:
            ctrl = n.get("control")
            if not ctrl:
                continue
            approaches = [e for e in self.edges if n["id"] in (e["from"], e["to"]) and not e["pedestrianOnly"]
                          and e["street"] != "wren_street"]
            if ctrl == "signal_blinking_yellow":
                self.assertEqual(len(self.near(n, ("signal_blinker",))), 1, n)
            elif ctrl == "signal":
                self.assertEqual(len(self.near(n, ("signal_post",))), len(approaches), n)
            elif ctrl == "stop_all_way":
                self.assertEqual(len(self.near(n, ("stop_sign",))), len(approaches), n)
            elif ctrl == "stop_minor":
                stops = [e for e in approaches if e["street"] in self.s.stopping_streets(n)]
                self.assertTrue(stops, n)
                self.assertEqual(len(self.near(n, ("stop_sign",))), len(stops), n)
                for e in stops:
                    self.assertIn((n["id"], e["id"]), self.s.approach_signs, (n, e["street"]))
        self.assertEqual(len(self.of("signal_blinker")), 1)

    def test_junctions_get_street_name_signs(self):
        cem = self.s.cemetery_box
        for n in self.gen.roads["nodes"]:
            if len(n["streets"]) < 2:
                continue
            c = (n["location"][0] / CM, n["location"][1] / CM)
            if self.s.in_box(c, cem):  # the cemetery gates: Church Lane ends inside the grounds
                continue
            signs = self.near(n, ("street_name_sign",))
            self.assertEqual(len(signs), 1, n)
            for sid in n["streets"]:
                self.assertIn(self.gen.street_name(sid), signs[0][6], n)

    # ------------------------------------------------------------------ along the streets
    def test_light_spacing(self):
        want = 0
        got = 0
        for e in self.edges:
            if not self.s.dressed(e):
                continue
            L = self.s.len[e["id"]]
            want += max(1, int(round(L / sd.LIGHT_STEP)))
            lights = sorted(self.s.lights[e["id"]])
            got += len(lights)
            self.assertTrue(lights, e["street"])
            gaps = [b[0] - a[0] for a, b in zip(lights, lights[1:])]
            for g in gaps:
                self.assertGreater(g, 12.0, e["street"])
                self.assertLess(g, 2.2 * sd.LIGHT_STEP, e["street"])
            for (sa, side_a, _), (sb, side_b, _) in zip(lights, lights[1:]):
                if sb - sa < 1.5 * sd.LIGHT_STEP:
                    self.assertNotEqual(side_a, side_b, "lights alternate sides on %s" % e["street"])
            for _, _, i in lights:
                curbed = self.gen.classes[e["class"]].get("curb")
                self.assertIn(self.s.instances[i][0], ("street_lamp",) if curbed else ("light_pole", "power_pole_lamp"))
        self.assertGreaterEqual(got, 0.95 * want)

    def test_power_lines_only_on_uncurbed_streets(self):
        poles = self.of("power_pole", "power_pole_lamp")
        self.assertTrue(poles)
        for e in self.edges:
            if e["id"] in self.s.poles:
                self.assertFalse(self.gen.classes[e["class"]].get("curb"), e["street"])
        for e in self.edges:
            if self.s.dressed(e) and not self.gen.classes[e["class"]].get("curb"):
                self.assertTrue(self.s.poles.get(e["id"]), e["street"])
        for a, b in self.doc["wires"]:
            self.assertIn(self.rows[a][0], ("power_pole", "power_pole_lamp"))
            self.assertIn(self.rows[b][0], ("power_pole", "power_pole_lamp"))
            self.assertLessEqual(math.hypot(self.rows[a][1] - self.rows[b][1], self.rows[a][2] - self.rows[b][2]),
                                 sd.WIRE_MAX * CM)

    def test_hydrants_on_curbed_streets(self):
        hyd = [self.xy(r) for r in self.of("fire_hydrant")]
        self.assertTrue(hyd)
        for p in hyd:
            best = min(((min(seg_dist(p, a, b) for a, b in zip(self.pts[e["id"]], self.pts[e["id"]][1:])), e)
                        for e in self.edges), key=lambda q: q[0])[1]
            self.assertTrue(self.gen.classes[best["class"]].get("curb"), p)

    def test_parked_cars(self):
        cars = self.of("parked_car")
        self.assertTrue(cars)
        nodes = [(n["location"][0] / CM, n["location"][1] / CM) for n in self.gen.roads["nodes"] if len(n["streets"]) >= 2]
        for r, (eid, s, side) in zip(cars, self.s.car_meta):
            p = self.xy(r)
            e = self.edges[eid]
            self.assertIn(r[5], sd.PARKED_DISTRICTS)
            self.assertTrue(self.gen.classes[e["class"]].get("curb"))
            pts = self.pts[eid]
            d = min(seg_dist(p, a, b) for a, b in zip(pts, pts[1:]))
            self.assertLessEqual(d + sd.CAR_W / 2, e["width"] / 200.0, r)          # on the road
            self.assertGreater(d - sd.CAR_W / 2, e["width"] / 200.0 - 2.5, r)     # in its parking lane
            for q in nodes:
                self.assertGreater(math.hypot(p[0] - q[0], p[1] - q[1]), 12.0, r)
            for l in self.gen.lots:
                if l["kind"] != "House" or l["street"] != e["street"]:
                    continue
                self.assertFalse(self.s.in_band(p, 0.0), r)  # not across a walk or driveway mouth
        for a, b in zip(cars, cars[1:]):
            self.assertGreater(math.hypot(a[1] - b[1], a[2] - b[2]), sd.CAR_LEN * CM)

    def test_parked_cars_sit_on_the_road(self):
        """Each parked car row (z, rise_x, rise_y) puts its four wheels within 5 cm of the built road."""
        for r in self.of("parked_car"):
            a = math.radians(r[4])
            u, v = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
            for lx, ly in ((-2.0, -0.8), (2.0, -0.8), (2.0, 0.8), (-2.0, 0.8)):
                p = (r[1] / CM + u[0] * lx + v[0] * ly, r[2] / CM + u[1] * lx + v[1] * ly)
                hit = self.mesh_top.top(p)
                self.assertIsNotNone(hit, (r, lx, ly))
                z = r[3] / CM + math.tan(math.radians(r[6])) * lx + math.tan(math.radians(r[7])) * ly
                self.assertLess(abs(z - hit[0]), 0.05, (r, lx, ly, hit))

    def test_bus_stops(self):
        for typ in ("bus_shelter", "bus_stop_sign"):
            self.assertEqual(sorted(r[6] for r in self.of(typ)), ["Elm Street", "Main Street"])
        self.assertEqual(len(self.of("bench")), 2)
        for sh in self.of("bus_shelter"):
            self.assertTrue(any(b[1:3] == sh[1:3] for b in self.of("bench")))

    # ------------------------------------------------------------------ meshes
    def test_one_valid_glb_per_district(self):
        self.assertEqual(set(self.glb), {r[5] for r in self.rows})
        for did, (doc, binary) in self.glb.items():
            self.assertEqual(doc["meshes"][0]["name"], sd.mesh_name(did))
            self.assertTrue(doc["meshes"][0]["name"].startswith("SM_ITH_Town_Street_"))
            for p in doc["meshes"][0]["primitives"]:
                pos = accessor(doc, binary, p["attributes"]["POSITION"])
                idx = accessor(doc, binary, p["indices"])
                self.assertTrue(idx and max(idx) < len(pos), did)
        self.assertEqual(sd.mesh_name("the_flats"), "SM_ITH_Town_Street_TheFlats")

    def test_main_writes_json_and_glbs(self):
        out = tempfile.mkdtemp()
        saved = sd.DATA_OUT
        sd.DATA_OUT = os.path.join(out, "street_dressing.json")
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(sd.main(["--out", out]), 0)
                self.assertEqual(sd.main(["--check"]), 0)
        finally:
            sd.DATA_OUT = saved
        # TWN-16: nothing is baked any more (World's runtime dressing, Slice's lamps and
        # Vehicles' cars stand at these rows), so no glb is written
        names = sorted(f for f in os.listdir(out) if f.endswith(".glb"))
        self.assertEqual(names, [])
        self.assertEqual(sd.RUNTIME_ONLY, set(sd.TYPES))
        self.assertEqual(sum(m.triangle_count() for m in self.s.meshes.values()), 0)


    def test_cars_are_hints_not_baked(self):
        # Vehicles parks the real fleet at runtime: the rows stay, the baked meshes carry no car
        self.assertTrue(any(r[0] == "parked_car" for r in self.s.instances))
        for mesh in self.s.meshes.values():
            pos, _, tris, _ = mesh.slots.get("CarPaint", ([], [], [], []))
            self.assertEqual(len(tris), 0, mesh.name)
        # and no car glass: in these meshes only the bus shelter uses Glass
        glass = sum(len(m.slots.get("Glass", ([], [], [], []))[2]) for m in self.s.meshes.values())
        self.assertLessEqual(glass, 36 * sum(1 for r in self.s.instances if r[0] == "bus_shelter"))

if __name__ == "__main__":
    unittest.main()
