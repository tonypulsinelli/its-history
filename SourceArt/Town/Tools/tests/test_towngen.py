"""Tests for the Marrow Falls town generator. Run: python3 -m unittest discover SourceArt/Town/Tools/tests"""
import json
import math
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import towngen as tg  # noqa: E402

ROOT = tg.ROOT


def load(name):
    with open(os.path.join(ROOT, "Data", "Town", name), encoding="utf-8") as f:
        return json.load(f)


def lot_box(l):
    pc, sz = l["parcel"]["centre"], l["parcel"]["size"]
    yaw = math.radians(l["transform"]["yaw"])
    return tg.Box((pc[0] / 100, pc[1] / 100), (math.cos(yaw), math.sin(yaw)), sz[0] / 200, sz[1] / 200)


def building_box(l):
    loc, fp = l["transform"]["location"], l["footprint"]
    yaw = math.radians(l["transform"]["yaw"])
    return tg.Box((loc[0] / 100, loc[1] / 100), (math.cos(yaw), math.sin(yaw)), fp[0] / 200, fp[1] / 200)


class TownGenTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.lots_doc, cls.roads_doc, cls.levels_doc = cls.gen.outputs()
        cls.lots = cls.lots_doc["lots"]
        cls.by_addr = {l["address"]: l for l in cls.lots}
        cls.plan, cls.config, cls.kit, cls.narr = tg.load_inputs()

    # --- the files in the repo are what the generator makes
    def test_committed_files_are_current(self):
        self.assertEqual(load("lots.json"), json.loads(tg.dump(self.lots_doc)))
        self.assertEqual(load("roads.json"), json.loads(tg.dump(self.roads_doc)))
        self.assertEqual(load("levels.json"), json.loads(tg.dump(self.levels_doc)))

    def test_deterministic(self):
        again = tg.generate().outputs()
        self.assertEqual(tg.dump(again[0]), tg.dump(self.lots_doc))
        self.assertEqual(tg.dump(again[1]), tg.dump(self.roads_doc))

    # --- the sim contract
    def test_lots_pass_the_sims_loader_rules(self):
        """Mirrors ih::applyTownLots (Sim/Private/ConfigIO.cpp): since SIM-14 the sim takes its
        house addresses from lots.json, so the file must pass the same checks the sim makes."""
        town = self.config["town"]
        workplaces = {w["name"] for w in town["workplaces"]}
        civic = {"TownHall": "Town Hall", "School": "Schoolhouse", "Cemetery": "Cemetery"}
        founding, growth, seen = [], [], set()
        for l in self.lots:
            self.assertIsInstance(l["sim"], bool, l["address"])
            if not l["sim"]:
                continue
            self.assertTrue(l["address"].strip(), "a sim lot has no address")
            self.assertNotIn(l["address"], seen, "address used twice")
            seen.add(l["address"])
            if l["kind"] == "House":
                self.assertIn(l.get("simPhase"), ("founding", "growth"), l["address"])
                (founding if l["simPhase"] == "founding" else growth).append(l["address"])
            elif l["kind"] == "Workplace":
                self.assertIn(l["address"], workplaces)
            else:
                self.assertEqual(civic.get(l["kind"]), l["address"])
        self.assertTrue(self.lots_doc["schema"].startswith("its-history/town/lots@"))
        self.assertGreaterEqual(len(founding), town["initialHouseholds"])
        # The sim's house counts come from these lists, so they keep the config's town size.
        self.assertEqual(len(founding), town["houses"])
        self.assertEqual(len(founding) + len(growth), town["maxHouses"])
        self.assertEqual({w for w in workplaces}, {l["address"] for l in self.lots if l["sim"] and l["kind"] == "Workplace"})

    def test_sim_reads_lots_json(self):
        """The sim's loader for this file still exists under the name the runner and UE use."""
        with open(os.path.join(ROOT, "Sim", "Public", "ItsHistory", "Config.h"), encoding="utf-8") as f:
            self.assertIn("applyTownLots", f.read())

    def test_every_sim_building_has_exactly_one_lot(self):
        names = [n for n, _ in self.gen.sim_house_names(self.config["town"]["houses"], self.config["town"]["maxHouses"])]
        names += ["Town Hall", "Schoolhouse", "Cemetery"] + [w["name"] for w in self.config["town"]["workplaces"]]
        addrs = [l["address"] for l in self.lots]
        self.assertEqual(len(addrs), len(set(addrs)), "addresses must be unique")
        for n in names:
            self.assertIn(n, self.by_addr, n)
            self.assertTrue(self.by_addr[n]["sim"], n)
        self.assertEqual(sum(1 for l in self.lots if l["sim"]), len(names))

    def test_sim_footprints_match_kit(self):
        fp = self.kit["assembly"]["lot_footprints_cm"]
        for l in self.lots:
            if l["sim"]:
                self.assertEqual(l["footprint"], [float(v) for v in fp[l["kind"]]], l["address"])

    # --- geometry
    def test_no_parcels_overlap(self):
        boxes = [(l["address"], lot_box(l)) for l in self.lots]
        for i, (a, ba) in enumerate(boxes):
            for b, bb in boxes[i + 1:]:
                self.assertFalse(ba.overlaps(bb, -0.05), "%s overlaps %s" % (a, b))

    def test_buildings_sit_inside_their_parcels(self):
        for l in self.lots:
            pb = lot_box(l)
            for c in building_box(l).corners():
                d = tg.sub(c, pb.c)
                self.assertLessEqual(abs(tg.dot(d, pb.u)), pb.hu + 0.05, l["address"])
                self.assertLessEqual(abs(tg.dot(d, pb.v)), pb.hv + 0.05, l["address"])

    def test_parcels_clear_roads_river_and_bounds(self):
        b0, b1 = self.plan["bounds"]["min"], self.plan["bounds"]["max"]
        over_water = {lm["id"] for lm in self.plan["landmarks"] if lm.get("overWater")}
        road_boxes = []
        for s in self.plan["streets"]:
            pts = [tuple(p) for p in s["points"]]
            half = self.gen.road_half(s)
            for i in range(len(pts) - 1):
                road_boxes.append((s["id"], tg.seg_box(pts[i], pts[i + 1], half)))
        river = [tg.seg_box(a, b, max(wa, wb) * 0.5 + 2.0) for a, b, wa, wb in self.gen.terrain.river_segs]
        for l in self.lots:
            box = lot_box(l)
            for c in box.corners():
                self.assertTrue(b0[0] <= c[0] <= b1[0] and b0[1] <= c[1] <= b1[1], l["address"])
            for sid, rb in road_boxes:
                self.assertFalse(box.overlaps(rb, -0.05), "%s sits on %s" % (l["address"], sid))
            if l.get("landmark") not in over_water:
                for rb in river:
                    self.assertFalse(box.overlaps(rb, -0.05), "%s is in the river" % l["address"])

    def test_front_doors_face_their_street(self):
        for l in self.lots:
            if not l["street"]:
                continue
            loc = l["transform"]["location"]
            yaw = math.radians(l["transform"]["yaw"])
            c = (loc[0] / 100, loc[1] / 100)
            door = tg.add(c, (math.sin(yaw) * 5, -math.cos(yaw) * 5))  # local -Y, 5 m out
            q, _ = self.gen.nearest_on_street(l["street"], c)
            self.assertLess(tg.length(tg.sub(door, q)), tg.length(tg.sub(c, q)), l["address"])

    def test_wren_lots_stay_in_slices_strip(self):
        wren = [l for l in self.lots if l.get("wren_street")]
        self.assertGreaterEqual(len(wren), 5)
        for l in wren:
            box = lot_box(l)
            for c in box.corners():
                self.assertLessEqual(abs(c[0]), 85.0 + 0.01, l["address"])
                self.assertGreaterEqual(abs(c[1]), 7.0 - 0.01, l["address"])
                self.assertLessEqual(abs(c[1]), 24.0 + 0.01, l["address"])
            self.assertAlmostEqual(l["transform"]["location"][2], 0.0, delta=1.0, msg="Wren is flat at Z 0: " + l["address"])
            self.assertLessEqual(l["parcel"]["slope"], 1.0, l["address"])
        civic = {l["address"] for l in wren if l["sim"]}
        self.assertTrue({"Town Hall", "Newspaper", "Clinic", "Diner", "Corner Store"} <= civic)
        for l in wren:
            if l["address"] in ("Town Hall", "Newspaper", "Clinic"):
                self.assertGreater(l["transform"]["location"][1], 0, "civic side is north (+Y)")

    def test_no_town_lot_inside_slices_box(self):
        r = self.plan["reserved"][0]["rect"]
        box = tg.Box(((r["min"][0] + r["max"][0]) / 2, 0.0), (1, 0), (r["max"][0] - r["min"][0]) / 2,
                     (r["max"][1] - r["min"][1]) / 2)
        for l in self.lots:
            if not l.get("wren_street"):
                self.assertFalse(lot_box(l).overlaps(box, -0.05), l["address"])

    # --- roads
    def test_street_graph_is_connected(self):
        nodes, edges = self.roads_doc["nodes"], self.roads_doc["edges"]
        adj = {n["id"]: set() for n in nodes}
        for e in edges:
            adj[e["from"]].add(e["to"])
            adj[e["to"]].add(e["from"])
        start = next(n["id"] for n in nodes if {"main_street", "wren_street"} <= set(n["streets"]))
        seen, todo = {start}, [start]
        while todo:
            for m in adj[todo.pop()]:
                if m not in seen:
                    seen.add(m)
                    todo.append(m)
        self.assertEqual(seen, set(adj), "every junction reachable from Main and Wren")
        streets_with_edges = {e["street"] for e in edges}
        for l in self.lots:
            if l["street"]:
                self.assertIn(l["street"], streets_with_edges)

    def test_edges_chain_end_to_end(self):
        loc = {n["id"]: n["location"] for n in self.roads_doc["nodes"]}
        for e in self.roads_doc["edges"]:
            self.assertEqual(e["shape"][0][:2], loc[e["from"]][:2], e["id"])
            self.assertEqual(e["shape"][-1][:2], loc[e["to"]][:2], e["id"])
            self.assertGreater(e["length"], 0)

    def test_plan_has_no_warnings(self):
        self.assertEqual(self.gen.warnings, [])

    def test_named_controls(self):
        nodes = self.roads_doc["nodes"]
        mr = next(n for n in nodes if {"main_street_south", "river_street"} <= set(n["streets"]))
        self.assertEqual(mr["control"], "stop_all_way")
        mw = next(n for n in nodes if {"main_street", "wren_street"} <= set(n["streets"]))
        self.assertEqual(mw["control"], "signal_blinking_yellow")
        mc = next(n for n in nodes if {"main_street", "church_lane"} <= set(n["streets"]))
        self.assertEqual(mc["control"], "signal")
        bridge = [e for e in self.roads_doc["edges"] if e["class"] == "bridge"]
        self.assertEqual(len(bridge), 1)
        self.assertEqual(bridge[0]["lanes"], 1)
        self.assertEqual(bridge[0]["control"], "single_lane_yield")

    # --- canon
    def test_every_narrative_landmark_is_placed(self):
        placed = {s["id"] for s in self.levels_doc["landmarkSites"]} | {l.get("landmark") for l in self.lots}
        for lm in self.narr["landmarks"]:
            self.assertIn(lm["id"], placed, lm["id"])
        self.assertEqual(len(self.narr["landmarks"]), 18)

    def test_landmarks_sit_in_their_narrative_district(self):
        want = {lm["id"]: lm["district"] for lm in self.narr["landmarks"]}
        for s in self.levels_doc["landmarkSites"]:
            c = (s["centre"][0] / 100, s["centre"][1] / 100)
            self.assertEqual(self.gen.district_at(c), want[s["id"]], s["id"])

    def test_sim_names_match_narrative_simname(self):
        for lm in self.narr["landmarks"]:
            # Sim landmarks (simBuilding "Landmark:N", TownConfig::landmarks) are places, not lots.
            if lm.get("simName") and not str(lm.get("simBuilding") or "").startswith("Landmark:"):
                self.assertIn(lm["simName"], self.by_addr, lm["id"])

    def test_family_anchors(self):
        fams = {f["id"] for f in self.narr["foundingFamilies"]["families"]}
        anchors = {k: v for k, v in self.plan["familyAnchors"].items() if not k.startswith("_")}
        self.assertEqual(set(anchors), fams)
        lm_ids = {lm["id"] for lm in self.plan["landmarks"]}
        for k, v in anchors.items():
            self.assertIn(v["landmark"], lm_ids, k)

    def test_levels_cover_every_district(self):
        ids = [d["id"] for d in self.levels_doc["districts"]]
        self.assertEqual(sorted(ids), sorted(d["id"] for d in self.narr["districts"]))
        paths = [d["level"] for d in self.levels_doc["districts"]]
        self.assertEqual(len(paths), len(set(paths)))
        for p in paths:
            self.assertTrue(p.startswith("/Game/ItsHistory/Town/Levels/"), p)
        for l in self.lots:
            self.assertIn(l["district"], ids)

    def test_every_street_and_park_has_a_name(self):
        for st in self.plan["streets"]:
            self.assertNotEqual(self.gen.street_name(st["id"]), st["id"], "no name for " + st["id"])
        for pk in self.plan.get("parks", []):
            self.assertNotEqual(self.gen.park_name(pk), pk["id"], "no name for " + pk["id"])
            self.assertIn(pk["district"], [d["id"] for d in self.narr["districts"]])

    def test_credit(self):
        for doc in (self.plan, self.lots_doc, self.roads_doc, self.levels_doc):
            self.assertEqual(doc["credit"], "Apoth/TP")

    def test_heightmap_file_and_sidecar(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "t.r16")
            win = [-330, 280]  # river, Falls crest and bluff foot: height varies along both axes
            info = tg.write_heightmap(self.gen, path, size=127, origin=win)
            self.assertEqual(os.path.getsize(path), 127 * 127 * 2)
            with open(os.path.join(d, "t.json"), encoding="utf-8") as f:
                side = json.load(f)
            self.assertEqual(side, json.loads(json.dumps(info)))
            self.assertAlmostEqual(side["landscapeScale"][2], (side["maxZ_m"] - side["minZ_m"]) / 512 * 100, places=3)
            self.assertEqual(side["planHash"], tg.plan_hash())
            # Z 0 (Wren Street) decodes back to world Z 0 at the actor's location.
            zero = round((0 - side["minZ_m"]) / (side["maxZ_m"] - side["minZ_m"]) * 65535)
            world = side["landscapeLocation_cm"][2] + (zero - 32768) / 128.0 * side["landscapeScale"][2]
            self.assertAlmostEqual(world, 0.0, delta=1.0)
            b0 = win
            self.assertEqual(side["landscapeLocation_cm"][:2], [b0[0] * 100, b0[1] * 100])
            # Little-endian, row 0 = min Y, 1 m per vertex: decode samples and compare to the terrain.
            import struct
            with open(path, "rb") as f:
                raw = f.read()

            def z_at(i, j):
                v = struct.unpack_from("<H", raw, 2 * (j * 127 + i))[0]
                return side["minZ_m"] + v / 65535 * (side["maxZ_m"] - side["minZ_m"])
            samples = ((0, 0), (40, 10), (10, 40), (60, 70), (120, 30))
            self.assertGreater(len({round(z_at(i, j), 1) for i, j in samples}), 3, "window must not be flat")
            for i, j in samples:
                want = min(max(self.gen.terrain.height((b0[0] + i, b0[1] + j)), side["minZ_m"]), side["maxZ_m"])
                self.assertAlmostEqual(z_at(i, j), want, delta=0.01)

    def test_terrain_script_imports_without_unreal(self):
        saved = list(sys.path)
        sys.path.insert(0, os.path.join(ROOT, "SourceArt", "Town", "Editor"))
        try:
            import ith_town_terrain as tt
        finally:
            sys.path[:] = saved
        self.assertEqual(tt.LEVEL, "/Game/ItsHistory/Town/Levels/L_Town_Terrain")
        self.assertTrue(tt.LEVEL.startswith("/Game/ItsHistory/Town/"))

    def test_heightfield_is_sane(self):
        t = self.gen.terrain
        self.assertLess(t.height((-272, 200)), t.height((-92, 0)), "river below downtown")
        self.assertGreater(t.height((-470, 300)), t.height((-92, 0)) + 15, "bluff above downtown")
        self.assertGreater(t.height((300, 0)), t.height((92, 0)), "east slope climbs")
        self.assertGreater(t.river_surface((-272, 400)) - t.river_surface((-272, 300)), 7.0, "the Falls drop")


if __name__ == "__main__":
    unittest.main()
