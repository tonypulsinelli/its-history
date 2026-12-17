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


class JunctionCornerTests(unittest.TestCase):
    """TWN-14: the corners between streets at a junction pad are paved. Measured on the
    built mesh (townmesh.Surface), from roads.json's own street bands."""

    @classmethod
    def setUpClass(cls):
        cls.gen = tg.generate()
        cls.surface = tm.Surface(cls.gen)
        cls.b = tm.Builder(cls.gen).run()

    def gaps(self):
        """(node centre, end A, end B, gap angle) for neighbouring streets at each pad node."""
        roads = self.gen.roads if hasattr(self.gen, "roads") else self.b.roads
        for n in roads["nodes"]:
            if n["id"] not in self.b.pad_radius:
                continue
            c = (n["location"][0] / 100.0, n["location"][1] / 100.0)
            ends = []
            for e in roads["edges"]:
                if e["pedestrianOnly"] or n["id"] not in (e["from"], e["to"]):
                    continue
                sh = [(q[0] / 100.0, q[1] / 100.0) for q in e["shape"]]
                far = sh[1] if e["from"] == n["id"] else sh[-2]
                d = tg.norm((far[0] - c[0], far[1] - c[1]))
                ends.append((math.atan2(d[1], d[0]), d, e["width"] / 200.0 + e["sidewalk"] / 100.0, e["street"]))
            ends.sort()
            for k, A in enumerate(ends):
                B = ends[(k + 1) % len(ends)]
                if A is not B:
                    yield n["id"], c, A, B, (B[0] - A[0]) % (2 * math.pi)

    def test_no_bare_ground_between_two_streets(self):
        # every point within both streets' bands (to the point where their outer edges meet)
        # or, round the outside of a bend, within the narrower band's half-width of the
        # junction, is paved; 0.25 m grid, every gap of 45 degrees or more
        bare, total = [], 0
        for nid, c, A, B, gap in self.gaps():
            if gap < math.radians(45):
                continue
            la, lb = (-A[1][1], A[1][0]), (B[1][1], -B[1][0])
            for i in range(-64, 65):
                for j in range(-64, 65):
                    p = (c[0] + i * 0.25, c[1] + j * 0.25)
                    v = (p[0] - c[0], p[1] - c[1])
                    if not 0 < (math.atan2(v[1], v[0]) - A[0]) % (2 * math.pi) < gap:
                        continue
                    if gap <= math.pi:
                        inside = (v[0] * la[0] + v[1] * la[1] < A[2] - 0.1
                                  and v[0] * lb[0] + v[1] * lb[1] < B[2] - 0.1)
                    else:
                        inside = math.hypot(v[0], v[1]) < min(A[2], B[2]) - 0.1
                    if not inside or (abs(p[0]) < tm.SLICE_TOWN_X + 0.2 and abs(p[1]) < tm.SLICE_TOWN_Y + 0.2):
                        continue
                    total += 1
                    if self.surface.top(p)[0] is None:
                        bare.append((nid, A[3], B[3], round(p[0], 2), round(p[1], 2)))
        self.assertGreater(total, 20000)
        self.assertEqual(bare[:10], [])

    def test_whole_band_behind_each_end_is_paved(self):
        # from the junction centre out to each street's end line, across its full width
        bare, total = [], 0
        for nid, c, A, B, gap in self.gaps():
            if A[3] in tm.SLICE_STREETS:
                continue
            e = next(e for e in self.b.roads["edges"] if e["street"] == A[3] and nid in (e["from"], e["to"])
                     and not e["pedestrianOnly"])
            pts, _ = self.b.sections(e)
            end = pts[0] if e["from"] == nid else pts[-1]
            reach = math.hypot(end[0] - c[0], end[1] - c[1])
            left = (-A[1][1], A[1][0])
            for i in range(0, int(reach / 0.25)):
                for j in range(-40, 41):
                    o = j * 0.25
                    if abs(o) > A[2] - 0.1:
                        continue
                    p = (c[0] + A[1][0] * i * 0.25 + left[0] * o, c[1] + A[1][1] * i * 0.25 + left[1] * o)
                    if abs(p[0]) < tm.SLICE_TOWN_X + 0.2 and abs(p[1]) < tm.SLICE_TOWN_Y + 0.2:
                        continue
                    total += 1
                    if self.surface.top(p)[0] is None:
                        bare.append((nid, A[3], round(p[0], 2), round(p[1], 2)))
        self.assertGreater(total, 5000)
        self.assertEqual(bare[:10], [])

    def test_new_road_never_floats_over_a_street(self):
        # the road fill goes under what was there; it may only show where nothing was
        plain = tm.Builder(self.gen)
        plain.build_corners = lambda: setattr(plain, "corners", [])
        old = tm.Surface(self.gen, plain.run().streets_mesh)
        worst = []
        for nid in self.b.pad_radius:
            c = next((n["location"][0] / 100.0, n["location"][1] / 100.0) for n in self.b.roads["nodes"] if n["id"] == nid)
            for i in range(-48, 49):
                for j in range(-48, 49):
                    p = (c[0] + i * 0.25 + 0.013, c[1] + j * 0.25 + 0.007)
                    z0, _ = old.top(p)
                    z1, what = self.surface.top(p)
                    if z0 is not None and what == "road" and z1 > z0 + 0.05:
                        worst.append((nid, round(p[0], 2), round(p[1], 2), round(z1 - z0, 3)))
        self.assertEqual(worst[:10], [])

    def _verts(self, b):
        out = set()
        for slot, (pos, _, tris, _) in b.streets_mesh.slots.items():
            for t in tris:
                for i in t:
                    out.add((slot,) + tuple(round(x, 4) for x in pos[i]))
        return out

    def test_corners_stay_out_of_wrens_box(self):
        # every vertex the corners add (measured against a build without them)
        bare_build = tm.Builder(self.gen)
        bare_build.build_corners = lambda: setattr(bare_build, "corners", [])
        added = self._verts(self.b) - self._verts(bare_build.run())
        self.assertGreater(len(added), 500)
        inside = [v for v in added if abs(v[1]) < tm.SLICE_TOWN_X - 1e-6 and abs(v[2]) < tm.SLICE_TOWN_Y]
        self.assertEqual(inside[:5], [])

    def test_corner_sidewalks_meet_the_streets_sidewalks(self):
        # Across each street end's sidewalk, 15 cm either side of the end line, the top is
        # level: no step between a street's sidewalk and the corner beyond it. Allowed:
        # an end beside Wren, beside a street without a sidewalk, or in a gap under 45
        # degrees (there the sidewalk ends in a curb, as it would in town).
        roads = self.b.roads
        steps, checked = [], 0
        for e in roads["edges"]:
            if e["pedestrianOnly"] or e["street"] in tm.SLICE_STREETS or e["sidewalk"] <= 0:
                continue
            pts, _ = self.b.sections(e)
            for nid, p, q in ((e["from"], pts[0], pts[1]), (e["to"], pts[-1], pts[-2])):
                if nid not in self.b.pad_radius:
                    continue
                d = tg.norm((q[0] - p[0], q[1] - p[1]))
                left = (-d[1], d[0])
                for side in (1, -1):
                    o = (e["width"] / 200.0 + e["sidewalk"] / 200.0) * side
                    m = (p[0] + left[0] * o, p[1] + left[1] * o)
                    pin, pout = (m[0] - d[0] * 0.15, m[1] - d[1] * 0.15), (m[0] + d[0] * 0.15, m[1] + d[1] * 0.15)
                    zi, wi = self.surface.top(pin)
                    zo, wo = self.surface.top(pout)
                    self.assertIsNotNone(zo)
                    if zi is None or wi != wo:
                        continue  # a curb end (beside Wren, a street without sidewalks, a narrow gap)
                    # the street's own sidewalk may slope (eased into the pad): carry its
                    # grade on to the end line before comparing
                    zo2, _ = self.surface.top((m[0] + d[0] * 0.3, m[1] + d[1] * 0.3))
                    zo = zo + (zo - zo2) if zo2 is not None else zo
                    checked += 1
                    if abs(zi - zo) > 0.03:
                        steps.append((nid, e["street"], round(zi - zo, 3), round(pin[0], 1), round(pin[1], 1)))
        self.assertGreater(checked, 25)
        self.assertEqual(steps, [])
