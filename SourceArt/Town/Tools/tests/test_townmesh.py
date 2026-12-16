"""Tests for the street and water meshes. Run: python3 -m unittest discover SourceArt/Town/Tools/tests"""
import math
import os
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import towngen as tg  # noqa: E402
import townmesh as tm  # noqa: E402


def accessor(doc, binary, i):
    acc = doc["accessors"][i]
    view = doc["bufferViews"][acc["bufferView"]]
    n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[acc["type"]]
    fmt = "<%d%s" % (acc["count"] * n, "I" if acc["componentType"] == 5125 else "f")
    flat = struct.unpack_from(fmt, binary, view["byteOffset"])
    return [flat[k:k + n] for k in range(0, len(flat), n)] if n > 1 else list(flat)


class TownMeshTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.b = tm.Builder(cls.gen).run()
        cls.dir = tempfile.mkdtemp()
        cls.docs = {}
        for mesh in (cls.b.streets_mesh, cls.b.water_mesh):
            path = os.path.join(cls.dir, mesh.name + ".glb")
            tm.write_glb(mesh, path)
            cls.docs[mesh.name] = tm.read_glb(path)

    def prims(self, name):
        doc, binary = self.docs[name]
        out = {}
        for p in doc["meshes"][0]["primitives"]:
            slot = doc["materials"][p["material"]]["name"]
            pos = accessor(doc, binary, p["attributes"]["POSITION"])
            nrm = accessor(doc, binary, p["attributes"]["NORMAL"])
            idx = accessor(doc, binary, p["indices"])
            out[slot] = (pos, nrm, idx)
        return out

    def test_every_slot_is_built(self):
        self.assertEqual(set(self.prims("SM_ITH_Town_Streets")),
                         {"Road", "Curb", "Sidewalk", "Verge", "Path", "BridgeDeck"})
        self.assertEqual(set(self.prims("SM_ITH_Town_Water")), {"Water", "Falls"})

    def test_buffers_are_valid(self):
        for name in self.docs:
            for slot, (pos, nrm, idx) in self.prims(name).items():
                self.assertEqual(len(pos), len(nrm))
                self.assertEqual(len(idx) % 3, 0)
                self.assertLess(max(idx), len(pos), slot)
                for p in pos:
                    self.assertTrue(all(math.isfinite(v) for v in p))

    def test_top_surfaces_face_up_and_sit_on_the_ground(self):
        # glTF (x, y, z) = UE metres (X, Z, Y)
        for slot in ("Road", "Sidewalk", "Path"):
            pos, nrm, idx = self.prims("SM_ITH_Town_Streets")[slot]
            ups = 0
            for k in range(0, len(idx), 3):
                a, b, c = (pos[i] for i in idx[k:k + 3])
                n = tm._cross(tm._sub(b, a), tm._sub(c, a))
                if abs(n[1]) > 0.9 * math.sqrt(tm._dot(n, n)):  # a flat triangle
                    self.assertGreater(n[1], 0, slot + " top faces down")
                    ups += 1
                    for p in (a, b, c):
                        ground = self.gen.terrain.height((p[0], p[2]))
                        self.assertGreater(p[1], ground - 0.15, "%s under the ground at %s" % (slot, p))
            self.assertGreater(ups, 50, slot)

    def test_wren_street_is_left_to_slice(self):
        # Slice hand-builds Wren over X -85..+85 (road + sidewalks): nothing of Town's in there,
        # in any slot. The end junctions at X +-92 are Town's.
        wren = [e for e in self.gen.roads["edges"] if e["street"] in tm.SLICE_STREETS]
        half = max(e["width"] / 200.0 + e["sidewalk"] / 100.0 for e in wren) - 0.01
        x = tm.SLICE_WREN_X - 0.01
        for slot, (pos, _, _) in self.prims("SM_ITH_Town_Streets").items():
            for p in pos:
                inside = -x < p[0] < x and -half < p[2] < half
                self.assertFalse(inside, "Town %s mesh inside Wren Street at %s" % (slot, p))

    def test_the_falls_drop(self):
        pos, _, _ = self.prims("SM_ITH_Town_Water")["Falls"]
        ys = [p[1] for p in pos]
        self.assertGreater(max(ys) - min(ys), 7.0)
        crest = self.gen.plan["river"]["falls"]["crest"][0][1]
        for p in pos:
            self.assertTrue(crest - 3 <= p[2] <= crest + 15, p)

    def test_river_is_water_everywhere_else(self):
        pos, _, _ = self.prims("SM_ITH_Town_Water")["Water"]
        north = [p for p in pos if p[2] > 400]
        south = [p for p in pos if p[2] < 300]
        self.assertTrue(north and south)
        self.assertGreater(min(p[1] for p in north) - max(p[1] for p in south if abs(p[0] + 270) < 60), 7.0)

    def test_bridge_spans_the_river_above_the_water(self):
        pos, _, _ = self.prims("SM_ITH_Town_Streets")["BridgeDeck"]
        water = self.gen.terrain.river_surface((-270, 200))
        # every point of the slab, underside included, clears the water
        self.assertGreater(min(p[1] for p in pos) - water, 2.0)
        xs = [p[0] for p in pos]
        self.assertLess(min(xs), -280)
        self.assertGreater(max(xs), -245)

    def test_bridge_meets_its_junctions_without_a_step(self):
        b = tm.build(self.gen)
        bridge = [e for e in self.gen.roads["edges"] if e["class"] == "bridge"]
        self.assertTrue(bridge)
        for e in bridge:
            zs = b.edge_z(e, [(q[0] / 100.0, q[1] / 100.0) for q in e["shape"]], 1.0)
            for nid, z in ((e["from"], zs[0]), (e["to"], zs[-1])):
                pad = b.node_z[nid] + tm.PAD_LIFT
                self.assertLess(abs(z - pad), 0.05, "bridge end %s steps %.2f m" % (nid, z - pad))

    def test_lakes_sit_in_their_pits(self):
        pos, _, idx = self.prims("SM_ITH_Town_Water")["Water"]
        for w in self.gen.plan.get("water", []):
            cx, cy = w["centre"]
            rx, ry = w["radius"]
            near = [p for p in pos if math.hypot((p[0] - cx) / rx, (p[2] - cy) / ry) < 1.35]
            self.assertTrue(near, w["id"])
            for p in near:
                ground = self.gen.terrain.height((p[0], p[2]))
                if math.hypot((p[0] - cx) / rx, (p[2] - cy) / ry) > 0.9:  # the rim runs under the banks
                    self.assertLess(p[1], ground, "%s floats at %s (ground %.2f)" % (w["id"], p, ground))
                else:  # the open water is above the pit floor
                    self.assertGreater(p[1], ground, "%s under its floor at %s" % (w["id"], p))

    def test_wren_end_junctions_are_paved(self):
        b = tm.build(self.gen)
        for n in self.gen.roads["nodes"]:
            if "wren_street" in n.get("streets", []):
                self.assertIn(n["id"], b.pad_radius, "no pad at Wren's end junction %s" % n["id"])

    def test_wren_ends_are_paved_up_to_slice(self):
        # Between Slice's seam at X +-85 and the end junctions, every point of Wren's
        # width (road and sidewalks) has a Town surface over it.
        tris = []
        for slot in ("Road", "Sidewalk", "Curb"):
            pos, _, idx = self.prims("SM_ITH_Town_Streets")[slot]
            for k in range(0, len(idx), 3):
                tris.append([(pos[i][0], pos[i][2]) for i in idx[k:k + 3]])

        def covered(x, y):
            for a, b, c in tris:
                if max(a[0], b[0], c[0]) < x - 1e-6 or min(a[0], b[0], c[0]) > x + 1e-6:
                    continue
                if max(a[1], b[1], c[1]) < y - 1e-6 or min(a[1], b[1], c[1]) > y + 1e-6:
                    continue
                d1 = (x - b[0]) * (a[1] - b[1]) - (a[0] - b[0]) * (y - b[1])
                d2 = (x - c[0]) * (b[1] - c[1]) - (b[0] - c[0]) * (y - c[1])
                d3 = (x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])
                if not ((d1 < -1e-9 or d2 < -1e-9 or d3 < -1e-9) and (d1 > 1e-9 or d2 > 1e-9 or d3 > 1e-9)):
                    return True
            return False

        holes = []
        for sgn in (1, -1):
            for i in range(0, 15):
                x = sgn * (tm.SLICE_WREN_X + 0.05 + i * 0.5)
                for j in range(-13, 14):
                    y = j * 0.5
                    if not covered(x, y):
                        holes.append((x, y))
        self.assertEqual(holes, [], "%d holes at Wren's ends, e.g. %s" % (len(holes), holes[:5]))

    def test_no_sidewalk_across_the_wren_end_junctions(self):
        # Wren's stubs carry curbs and sidewalks only up to the cross street's road edge.
        streets = self.prims("SM_ITH_Town_Streets")
        for n in self.gen.roads["nodes"]:
            if "wren_street" not in n.get("streets", []):
                continue
            nx = n["location"][0] / 100.0
            cross = max(e["width"] / 200.0 for e in self.gen.roads["edges"]
                        if n["id"] in (e["from"], e["to"]) and e["street"] != "wren_street")
            for slot in ("Sidewalk", "Curb"):
                for p in streets[slot][0]:
                    on_lanes = abs(p[0] - nx) < cross - 0.01 and abs(p[2]) < 6.8
                    self.assertFalse(on_lanes, "%s across junction %s at %s" % (slot, n["id"], p))

    def test_street_skirts_reach_the_ground(self):
        b = tm.build(self.gen)
        for slot in ("Road", "Sidewalk", "Verge", "Path"):
            pos = b.streets_mesh.slots[slot][0]
            # skirt bottoms come in pairs with their tops straight above them
            for top, bottom in zip(pos[0::2], pos[1::2]):
                if top[0] == bottom[0] and top[1] == bottom[1] and top[2] - bottom[2] >= tm.SKIRT - 1e-9:
                    self.assertLess(bottom[2], b.h((bottom[0], bottom[1])) + 1e-6,
                                    "%s skirt stops above the ground at %s" % (slot, bottom))

    def test_lake_floors_are_under_water(self):
        b = tm.build(self.gen)
        pos, _, _ = self.prims("SM_ITH_Town_Water")["Water"]
        for w in self.gen.plan.get("water", []):
            cx, cy = w["centre"]
            rx, ry = w["radius"]
            z = [p[1] for p in pos if abs(p[0] - cx) < 1e-6 and abs(p[2] - cy) < 1e-6][0]
            dry = 0
            for i in range(-20, 21):
                for j in range(-20, 21):
                    u, v = i / 20.0, j / 20.0
                    if math.hypot(u, v) < 0.85:
                        if self.gen.terrain.height((cx + u * rx, cy + v * ry)) > z:
                            dry += 1
            self.assertEqual(dry, 0, "%s: %d dry points inside the lake" % (w["id"], dry))

    def test_pad_skirts_reach_the_ground(self):
        b = tm.build(self.gen)
        for nid, r in b.pad_radius.items():
            n = [n for n in self.gen.roads["nodes"] if n["id"] == nid][0]
            c = (n["location"][0] / 100.0, n["location"][1] / 100.0)
            z = b.node_z[nid] + tm.PAD_LIFT
            depth = max(tm.SKIRT, z - b.pad_low[nid] + 0.3)
            for p in b.ring(c, r, 20):
                self.assertLess(z - depth, b.h(p), "pad %s skirt stops above the ground" % nid)

    def test_deterministic(self):
        a = os.path.join(self.dir, "a.glb")
        b = os.path.join(self.dir, "b.glb")
        tm.write_glb(tm.build(self.gen).streets_mesh, a)
        tm.write_glb(tm.build(self.gen).streets_mesh, b)
        with open(a, "rb") as fa, open(b, "rb") as fb:
            self.assertEqual(fa.read(), fb.read())

    def test_editor_script_imports_without_unreal(self):
        saved = list(sys.path)
        sys.path.insert(0, os.path.join(tg.ROOT, "SourceArt", "Town", "Editor"))
        try:
            import ith_town_streets as st
        finally:
            sys.path[:] = saved
        self.assertTrue(st.MESH_PATH.startswith("/Game/ItsHistory/Town/"))


if __name__ == "__main__":
    unittest.main()
