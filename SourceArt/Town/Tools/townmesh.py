#!/usr/bin/env python3
"""Street and water meshes for Marrow Falls (Town studio, TWN-09).

Builds, from Data/Town/roads.json and the plan's terrain and river:

  SM_ITH_Town_Streets.glb   every street except Slice's Wren Street, draped on the valley: asphalt with a 3 cm crown,
                            15 cm curbs and raised sidewalks where the road class has curbs,
                            flush gravel verges where it doesn't (the Flats, county roads),
                            gravel footpaths, junction pads, and the Iron Bridge deck
  SM_ITH_Town_Water.glb     the Marrow from north to south (the Falls are where the surface
                            drops 7.9 m over the crest) and the quarry lake

Material slots (World art can swap the placeholder materials by slot name):
Road, Curb, Sidewalk, Verge, Path, BridgeDeck, Water, Falls.
Water UVs: U = metres downstream (world X on the quarry lake), V = metres in from the
mesh's edge (0 under the banks); Editor/ith_town_water.py's ice reads V.

Units: written as glTF metres, Y up; Unreal's importer maps glTF (x, y, z) to UE (X, Z, Y)
(same convention as SourceArt/World/Tools/kitgen.py), so the meshes import at world
position with their pivot at the world origin: place each actor at (0, 0, 0).

Pure Python, no randomness. Run:
  python3 SourceArt/Town/Tools/townmesh.py --out SourceArt/Town/Generated
"""
import argparse
import json
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import towngen as tg  # noqa: E402

GENERATOR = "its-history townmesh.py (Town studio, A game by Apoth/TP)"
ROAD_LIFT = 0.04      # m above the terrain so the landscape never pokes through
CROWN = 0.03          # m: centre of the road higher than its edges, so it sheds rain
CURB = 0.15           # m
PAD_LIFT = 0.045      # junction pads sit a hair above the road ends they cover
SKIRT = 1.2           # m: outer edge drops this far so slopes never show a gap under a road
SLICE_STREETS = {"wren_street"}
SLICE_WREN_X = 85.0   # m: Slice's hand-built Wren runs X -85..+85; the end junctions at +-92 are Town's
SLICE_TOWN_X, SLICE_TOWN_Y = 92.0, 26.0  # m: the box round Wren no Town corner paving enters (districts.WREN_BOX)
EASE = 8.0            # m over which a street's height eases into its junction pad
BRIDGE_ARCH = 0.6     # m rise at mid-span
DECK_DEPTH = 0.5      # m: bridge slab thickness
STEP = 4.0            # m between cross-sections along a street
WATER_STEP = 2.0

# Linear-colour placeholders (World art replaces these by slot).
SLOTS = {
    "Road":       {"base": [0.035, 0.035, 0.038], "rough": 0.85},
    "Curb":       {"base": [0.30, 0.29, 0.27],    "rough": 0.9},
    "Sidewalk":   {"base": [0.36, 0.35, 0.32],    "rough": 0.9},
    "Verge":      {"base": [0.22, 0.19, 0.14],    "rough": 1.0},
    "Path":       {"base": [0.30, 0.25, 0.18],    "rough": 1.0},
    "BridgeDeck": {"base": [0.12, 0.10, 0.09],    "rough": 0.8},
    "Water":      {"base": [0.02, 0.05, 0.05],    "rough": 0.04, "alpha": 0.82},
    "Falls":      {"base": [0.70, 0.74, 0.74],    "rough": 0.3,  "alpha": 0.9},
}


# --------------------------------------------------------------------------- mesh

class Mesh:
    """Triangles per slot in UE metres (X east, Y north, Z up)."""

    def __init__(self, name):
        self.name = name
        self.slots = {}  # slot -> (positions, uvs, tris, hints)

    def _slot(self, slot):
        return self.slots.setdefault(slot, ([], [], [], []))

    def strip(self, slot, rows, uvs, hint):
        """rows: list of cross-sections, each a list of (x, y, z); quads join row i to i+1.
        hint: wanted facing, a vector or a function (row index, column index) -> vector."""
        pos, uv, tris, hints = self._slot(slot)
        base = len(pos)
        ncol = len(rows[0])
        for r, row in enumerate(rows):
            assert len(row) == ncol
            pos.extend(row)
            uv.extend(uvs[r])
        for r in range(len(rows) - 1):
            for c in range(ncol - 1):
                a = base + r * ncol + c
                b, cc, d = a + 1, a + ncol, a + ncol + 1
                h = hint(r, c) if callable(hint) else hint
                tris.append((a, b, d))
                hints.append(h)
                tris.append((a, d, cc))
                hints.append(h)

    def fan(self, slot, centre, ring, hint=(0, 0, 1), centre_uv=None, ring_uvs=None):
        """Triangle fan. UVs default to world (x, y) metres."""
        pos, uv, tris, hints = self._slot(slot)
        base = len(pos)
        pos.append(centre)
        uv.append(centre_uv if centre_uv is not None else (centre[0], centre[1]))
        for i, p in enumerate(ring):
            pos.append(p)
            uv.append(ring_uvs[i] if ring_uvs is not None else (p[0], p[1]))
        n = len(ring)
        for i in range(n):
            tris.append((base, base + 1 + i, base + 1 + (i + 1) % n))
            hints.append(hint)

    def polygon(self, slot, ring, hint=(0, 0, 1)):
        """A simple polygon (x, y, z points, either winding) by ear clipping on x, y.
        Returns False (and adds nothing) if the outline crosses itself."""
        xy = [(p[0], p[1]) for p in ring]
        n = len(xy)
        if n < 3 or _self_crossing(xy):
            return False
        area = sum(xy[i][0] * xy[(i + 1) % n][1] - xy[(i + 1) % n][0] * xy[i][1] for i in range(n))
        idx = list(range(n)) if area > 0 else list(range(n - 1, -1, -1))
        out = []
        guard = 0
        while len(idx) > 3 and guard < 4 * n * n:
            guard += 1
            for k in range(len(idx)):
                i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
                a, b, c = xy[i0], xy[i1], xy[i2]
                if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-9:
                    continue  # reflex or flat
                if any(_in_tri(xy[j], a, b, c) for j in idx if j not in (i0, i1, i2)):
                    continue
                out.append((i0, i1, i2))
                idx.pop(k)
                break
            else:
                return False
        if len(idx) == 3:
            out.append(tuple(idx))
        pos, uv, tris, hints = self._slot(slot)
        base = len(pos)
        for p in ring:
            pos.append(p)
            uv.append((p[0], p[1]))
        for t in out:
            if _thin(xy[t[0]], xy[t[1]], xy[t[2]]):
                continue
            tris.append((base + t[0], base + t[1], base + t[2]))
            hints.append(hint)
        return True

    def fan_open(self, slot, centre, arc, hint=(0, 0, 1)):
        """Triangles from centre to each pair of neighbours on an open arc (not closed)."""
        pos, uv, tris, hints = self._slot(slot)
        base = len(pos)
        pos.append(centre)
        uv.append((centre[0], centre[1]))
        for p in arc:
            pos.append(p)
            uv.append((p[0], p[1]))
        for i in range(len(arc) - 1):
            if _thin(centre, arc[i], arc[i + 1]):
                continue
            tris.append((base, base + 1 + i, base + 2 + i))
            hints.append(hint)

    def triangle_count(self):
        return sum(len(s[2]) for s in self.slots.values())

    # --- glTF
    def primitive(self, slot):
        pos, uv, tris, hints = self.slots[slot]
        # UE (X, Y, Z) m -> glTF (X, Z, Y): a mirror, so winding is fixed after converting.
        g = [(p[0], p[2], p[1]) for p in pos]
        out_tris = []
        normals = [[0.0, 0.0, 0.0] for _ in g]
        for (a, b, c), h in zip(tris, hints):
            hg = (h[0], h[2], h[1])
            n = _cross(_sub(g[b], g[a]), _sub(g[c], g[a]))
            if _dot(n, hg) < 0:
                b, c = c, b
                n = (-n[0], -n[1], -n[2])
            ln = math.sqrt(_dot(n, n))
            if ln < 1e-12:
                continue  # degenerate
            out_tris.append((a, b, c))
            for i in (a, b, c):
                for k in range(3):
                    normals[i][k] += n[k] / ln
        nrm = []
        for n in normals:
            ln = math.sqrt(_dot(n, n)) or 1.0
            nrm.append((n[0] / ln, n[1] / ln, n[2] / ln))
        return g, nrm, uv, out_tris


def _sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def _dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def write_glb(mesh, path, extras=None):
    bin_parts, views, accessors = [], [], []
    offset = 0

    def add(data, target, count, kind, comp, mn=None, mx=None):
        nonlocal offset
        pad = (-offset) % 4
        if pad:
            bin_parts.append(b"\x00" * pad)
            offset += pad
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data), "target": target})
        bin_parts.append(data)
        offset += len(data)
        acc = {"bufferView": len(views) - 1, "byteOffset": 0, "componentType": comp, "count": count, "type": kind}
        if mn is not None:
            acc["min"], acc["max"] = mn, mx
        accessors.append(acc)
        return len(accessors) - 1

    materials, prims = [], []
    for slot in sorted(mesh.slots):
        g, nrm, uv, tris = mesh.primitive(slot)
        if not tris:
            continue
        mn = [min(p[k] for p in g) for k in range(3)]
        mx = [max(p[k] for p in g) for k in range(3)]
        pa = add(b"".join(struct.pack("<3f", *p) for p in g), 34962, len(g), "VEC3", 5126, mn, mx)
        na = add(b"".join(struct.pack("<3f", *n) for n in nrm), 34962, len(nrm), "VEC3", 5126)
        ua = add(b"".join(struct.pack("<2f", u[0], -u[1]) for u in uv), 34962, len(uv), "VEC2", 5126)
        flat = [i for t in tris for i in t]
        ia = add(b"".join(struct.pack("<I", i) for i in flat), 34963, len(flat), "SCALAR", 5125,
                 [min(flat)], [max(flat)])
        spec = SLOTS[slot]
        mat = {"name": slot, "pbrMetallicRoughness": {
            "baseColorFactor": [round(c, 4) for c in spec["base"]] + [spec.get("alpha", 1.0)],
            "metallicFactor": 0.0, "roughnessFactor": spec["rough"]}}
        if "alpha" in spec:
            mat["alphaMode"] = "BLEND"
        materials.append(mat)
        prims.append({"attributes": {"POSITION": pa, "NORMAL": na, "TEXCOORD_0": ua}, "indices": ia,
                      "material": len(materials) - 1, "mode": 4})
    binary = b"".join(bin_parts)
    binary += b"\x00" * ((-len(binary)) % 4)
    node_extras = {"ith_axes": "glTF(x,y,z) = UE(X,Z,Y) * 0.01", "ith_pivot": "world origin",
                   "credit": "A game by Apoth/TP"}
    node_extras.update(extras or {})
    doc = {
        "asset": {"version": "2.0", "generator": GENERATOR, "copyright": "Apoth/TP"},
        "scene": 0, "scenes": [{"name": mesh.name, "nodes": [0]}],
        "nodes": [{"name": mesh.name, "mesh": 0, "extras": node_extras}],
        "meshes": [{"name": mesh.name, "primitives": prims}],
        "materials": materials, "accessors": accessors, "bufferViews": views,
        "buffers": [{"byteLength": len(binary)}],
    }
    js = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    js += b" " * ((-len(js)) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(binary)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A))
        f.write(js)
        f.write(struct.pack("<II", len(binary), 0x004E4942))
        f.write(binary)


def read_glb(path):
    """(json, binary) of a .glb written by write_glb; used by the tests."""
    with open(path, "rb") as f:
        data = f.read()
    magic, ver, total = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67 and ver == 2 and total == len(data)
    jl, jt = struct.unpack_from("<II", data, 12)
    doc = json.loads(data[20:20 + jl])
    bl, bt = struct.unpack_from("<II", data, 20 + jl)
    return doc, data[28 + jl:28 + jl + bl]


# --------------------------------------------------------------------------- streets

def resample(points, step):
    """Polyline (metres) -> evenly spaced points keeping every corner."""
    out = [points[0]]
    for a, b in zip(points, points[1:]):
        seg = math.hypot(b[0] - a[0], b[1] - a[1])
        n = max(1, int(math.ceil(seg / step)))
        for i in range(1, n + 1):
            t = i / n
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    return out


def trim(points, start, end):
    """Cut `start` metres off the front and `end` off the back of a polyline."""
    def cut(pts, d):
        while len(pts) > 1 and d > 0:
            a, b = pts[0], pts[1]
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            if seg <= d:
                d -= seg
                pts = pts[1:]
            else:
                t = d / seg
                pts = [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)] + pts[1:]
                d = 0
        return pts
    pts = cut(list(points), start)
    pts = list(reversed(cut(list(reversed(pts)), end)))
    return pts


def _in_tri(p, a, b, c):
    def side(u, v, w):
        return (v[0] - u[0]) * (w[1] - u[1]) - (v[1] - u[1]) * (w[0] - u[0])
    return side(a, b, p) >= -1e-9 and side(b, c, p) >= -1e-9 and side(c, a, p) >= -1e-9


def _thin(a, b, c):
    """True for a sliver: under 0.005 m2, or under 3 cm wide (twice the area / longest edge)."""
    area2 = abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]))
    longest = max(math.hypot(b[0] - a[0], b[1] - a[1]), math.hypot(c[0] - b[0], c[1] - b[1]),
                  math.hypot(a[0] - c[0], a[1] - c[1]))
    return area2 < 0.01 or area2 / max(longest, 1e-9) < 0.03


class _Tops:
    """Heights of a mesh's up-facing triangles at a point (what lies under a new piece)."""
    CELL = 4.0

    def __init__(self, mesh):
        self.tris, self.grid = [], {}
        for slot in sorted(mesh.slots):
            pos, _, tris, _ = mesh.slots[slot]
            for t in tris:
                A, B, C = pos[t[0]], pos[t[1]], pos[t[2]]
                if abs((B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0])) < 1e-9:
                    continue
                k = len(self.tris)
                self.tris.append((A, B, C))
                xs, ys = (A[0], B[0], C[0]), (A[1], B[1], C[1])
                for i in range(int(math.floor(min(xs) / self.CELL)), int(math.floor(max(xs) / self.CELL)) + 1):
                    for j in range(int(math.floor(min(ys) / self.CELL)), int(math.floor(max(ys) / self.CELL)) + 1):
                        self.grid.setdefault((i, j), []).append(k)

    def lowest(self, p, pad=0.3):
        """Lowest top within pad metres of p (sampled at p and 8 points round it), or None."""
        out = None
        for dx, dy in ((0, 0), (pad, 0), (-pad, 0), (0, pad), (0, -pad),
                       (pad, pad), (-pad, pad), (pad, -pad), (-pad, -pad)):
            q = (p[0] + dx, p[1] + dy)
            for k in self.grid.get((int(math.floor(q[0] / self.CELL)), int(math.floor(q[1] / self.CELL))), ()):
                A, B, C = self.tris[k]
                d = (B[1] - C[1]) * (A[0] - C[0]) + (C[0] - B[0]) * (A[1] - C[1])
                l1 = ((B[1] - C[1]) * (q[0] - C[0]) + (C[0] - B[0]) * (q[1] - C[1])) / d
                l2 = ((C[1] - A[1]) * (q[0] - C[0]) + (A[0] - C[0]) * (q[1] - C[1])) / d
                l3 = 1.0 - l1 - l2
                if min(l1, l2, l3) >= -1e-9:
                    z = l1 * A[2] + l2 * B[2] + l3 * C[2]
                    out = z if out is None else min(out, z)
        return out


def _segments_meet(p, q, r, s_):
    """Where segments p-q and r-s_ cross, or None."""
    d1, d2 = (q[0] - p[0], q[1] - p[1]), (s_[0] - r[0], s_[1] - r[1])
    den = d1[0] * d2[1] - d1[1] * d2[0]
    if abs(den) < 1e-9:
        return None
    w = (r[0] - p[0], r[1] - p[1])
    t = (w[0] * d2[1] - w[1] * d2[0]) / den
    u = (w[0] * d1[1] - w[1] * d1[0]) / den
    if 0.0 < t < 1.0 and 0.0 < u < 1.0:
        return (p[0] + d1[0] * t, p[1] + d1[1] * t)
    return None


def _self_crossing(xy):
    """True if any two non-neighbouring edges of the closed outline cross."""
    n = len(xy)

    def cross(p, q, r, s_):
        def o(a, b, c):
            v = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            return (v > 1e-9) - (v < -1e-9)
        return o(p, q, r) * o(p, q, s_) < 0 and o(r, s_, p) * o(r, s_, q) < 0
    for i in range(n):
        for j in range(i + 2, n):
            if i == 0 and j == n - 1:
                continue
            if cross(xy[i], xy[(i + 1) % n], xy[j], xy[(j + 1) % n]):
                return True
    return False


def frames(pts):
    """Unit tangent and left normal at each point (averaged at corners, mitred)."""
    out = []
    for i, p in enumerate(pts):
        a = pts[max(i - 1, 0)]
        b = pts[min(i + 1, len(pts) - 1)]
        t = tg.norm((b[0] - a[0], b[1] - a[1]))
        left = (-t[1], t[0])
        # mitre: keep the ribbon's width across a corner
        if 0 < i < len(pts) - 1:
            t0 = tg.norm((p[0] - pts[i - 1][0], p[1] - pts[i - 1][1]))
            l0 = (-t0[1], t0[0])
            k = max(tg.dot(left, l0), 0.5)
            left = (left[0] / k, left[1] / k)
        out.append((t, left))
    return out


class Builder:
    def __init__(self, gen):
        self.gen = gen
        self.terrain = gen.terrain
        self.roads = gen.roads
        self.classes = gen.classes
        self.streets_mesh = Mesh("SM_ITH_Town_Streets")
        self.water_mesh = Mesh("SM_ITH_Town_Water")
        self.pad_radius = {}
        self.node_z = {}
        self.pad_low = {}

    def h(self, p):
        return self.terrain.height(p)

    def junction_radii(self):
        """Pad radius and height per junction. Pads cover the sidewalks too, so curbed
        streets end on them. Wren's end junctions get pads cut at Slice's X +-85 edge."""
        for n in self.roads["nodes"]:
            inc = [e for e in self.roads["edges"] if (e["from"] == n["id"] or e["to"] == n["id"])
                   and not e["pedestrianOnly"]]
            c = (n["location"][0] / 100.0, n["location"][1] / 100.0)
            if len(inc) >= 2:
                r = max(e["width"] / 200.0 + e["sidewalk"] / 100.0 for e in inc) + 0.3
                own = [e for e in inc if e["street"] in SLICE_STREETS]
                if own:  # reach the corners of Slice's street where its sidewalks stop
                    cross = max([e["width"] / 200.0 for e in inc if e not in own] or [0.0])
                    half = max(e["width"] / 200.0 + e["sidewalk"] / 100.0 for e in own)
                    r = max(r, math.hypot(cross, half) + 0.3)
                self.pad_radius[n["id"]] = r
            else:
                r = max([e["width"] / 200.0 for e in inc] or [1.0])
            heights = [self.h(c)] + [self.h(p) for p in self.ring(c, r, 20)]
            self.node_z[n["id"]] = max(heights) + ROAD_LIFT
            self.pad_low[n["id"]] = min(heights)

    @staticmethod
    def ring(c, r, n, ry=None):
        ry = r if ry is None else ry
        return [(c[0] + r * math.cos(2 * math.pi * i / n), c[1] + ry * math.sin(2 * math.pi * i / n))
                for i in range(n)]

    def end_trim(self, nid):
        return self.pad_radius.get(nid, 0.0) * 0.9

    @staticmethod
    def clip_to_town(p):
        """Keep a point out of Slice's Wren strip (|x| < 85 m, |y| < its half width)."""
        if abs(p[0]) < SLICE_WREN_X and abs(p[1]) < 7.0:
            return (math.copysign(SLICE_WREN_X, p[0]), p[1])
        return p

    def slice_stubs(self, e):
        """The parts of a Slice street outside |x| < SLICE_WREN_X, as untrimmed edges."""
        shape = [tuple(q) for q in e["shape"]]
        out = []
        for end, nid in ((shape[0], e["from"]), (shape[-1], e["to"])):
            if abs(end[0]) / 100.0 <= SLICE_WREN_X:
                continue
            seam = (math.copysign(SLICE_WREN_X * 100.0, end[0]), end[1], 0.0)
            # Curbs and sidewalks stop at the cross street's road edge; only asphalt runs
            # on into the junction, under its pad.
            cross = [c["width"] / 2.0 for c in self.roads["edges"]
                     if nid in (c["from"], c["to"]) and c["street"] not in SLICE_STREETS]
            edge = (math.copysign(abs(end[0]) - max(cross or [0.0]), end[0]), end[1], 0.0)
            walk = dict(e, shape=[seam, edge], stub=True, street=e["street"] + "_town_stub")
            walk["from"], walk["to"] = None, None
            out.append(walk)
            if abs(edge[0]) < abs(end[0]):
                road = dict(e, shape=[edge, end], stub=True, sidewalk=0,
                            street=e["street"] + "_town_stub")
                road["from"], road["to"] = None, nid
                out.append(road)
        return out

    def ease_ends(self, e, pts, zs):
        """Lift a street's last stretch into the pad it ends on, so there is no step:
        over EASE metres, or longer so the added grade stays under 12 %."""
        for nid, order in ((e["from"], range(len(pts))), (e["to"], range(len(pts) - 1, -1, -1))):
            if nid not in self.pad_radius:
                continue
            idx = list(order)
            delta = self.node_z[nid] + PAD_LIFT - zs[idx[0]]
            if delta <= 0:
                continue
            ease = max(EASE, delta / 0.12)
            run = 0.0
            for k, i in enumerate(idx):
                if k:
                    j = idx[k - 1]
                    run += math.hypot(pts[i][0] - pts[j][0], pts[i][1] - pts[j][1])
                if run >= ease:
                    break
                zs[i] = zs[i] + delta * (1.0 - run / ease)

    def edge_z(self, e, pts, half):
        """Height of each cross-section: flat across, never below the ground under either edge."""
        if e["class"] == "bridge":
            # Ends meet the junctions on the bank tops (not the carved bank under the
            # trimmed ends); a gentle 0.6 m arch between them.
            z0 = self.node_z[e["from"]] + PAD_LIFT
            z1 = self.node_z[e["to"]] + PAD_LIFT
            total = tg.polyline_length(pts) or 1.0
            out, run = [], 0.0
            for i, p in enumerate(pts):
                if i:
                    run += math.hypot(p[0] - pts[i - 1][0], p[1] - pts[i - 1][1])
                t = run / total
                out.append(z0 + (z1 - z0) * t + BRIDGE_ARCH * math.sin(math.pi * t))
            return out
        zs = []
        for p, (t, left) in zip(pts, frames(pts)):
            l = (p[0] + left[0] * half, p[1] + left[1] * half)
            r = (p[0] - left[0] * half, p[1] - left[1] * half)
            zs.append(max(self.h(p), self.h(l), self.h(r)) + ROAD_LIFT)
        return zs

    def sections(self, e):
        """The street's cross-sections: (centre points, deck heights), as built."""
        raw = [(p[0] / 100.0, p[1] / 100.0) for p in e["shape"]]
        pts = resample(raw, STEP)
        if not e.get("stub"):
            pts = trim(pts, self.end_trim(e["from"]), self.end_trim(e["to"]))
        if len(pts) < 2:
            return pts, []
        zs = self.edge_z(e, pts, e["width"] / 200.0 + e["sidewalk"] / 100.0)
        if e["class"] != "bridge" and not e.get("stub"):
            self.ease_ends(e, pts, zs)
        return pts, zs

    def build_edge(self, e):
        cls = self.classes[e["class"]]
        w = e["width"] / 100.0
        sw = e["sidewalk"] / 100.0
        pts, zs = self.sections(e)
        if len(pts) < 2:
            return
        half = w / 2 + sw
        fr = frames(pts)
        along = [0.0]
        for a, b in zip(pts, pts[1:]):
            along.append(along[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))

        def row(offsets_z):
            rows, uvs = [], []
            for p, (t, left), z, s in zip(pts, fr, zs, along):
                rows.append([(p[0] + left[0] * o, p[1] + left[1] * o, z + dz) for o, dz in offsets_z])
                uvs.append([(s, o) for o, _ in offsets_z])
            return rows, uvs

        up = (0.0, 0.0, 1.0)
        if e["pedestrianOnly"]:
            rows, uvs = row([(w / 2, 0.0), (0.0, 0.02), (-w / 2, 0.0)])
            self.streets_mesh.strip("Path", rows, uvs, up)
            self.skirts("Path", pts, fr, zs, w / 2)
            return
        slot = "BridgeDeck" if e["class"] == "bridge" else "Road"
        rows, uvs = row([(w / 2, 0.0), (0.0, CROWN), (-w / 2, 0.0)])
        self.streets_mesh.strip(slot, rows, uvs, up)
        if e["class"] == "bridge":
            # a slab: sides up to the sidewalk top, and an underside seen from the river
            top = CURB if sw > 0 else 0.0
            for side in (1, -1):
                o = side * (w / 2 + sw)
                rows, uvs = row([(o, top), (o, -DECK_DEPTH)])
                self.streets_mesh.strip("BridgeDeck", rows, uvs, self.side_hint(fr, side))
            rows, uvs = row([(w / 2 + sw, -DECK_DEPTH), (-(w / 2 + sw), -DECK_DEPTH)])
            self.streets_mesh.strip("BridgeDeck", rows, uvs, (0.0, 0.0, -1.0))
            if sw > 0:
                for side in (1, -1):
                    rows, uvs = row([(side * w / 2, CURB), (side * (w / 2 + sw), CURB)])
                    self.streets_mesh.strip("Sidewalk", rows, uvs, up)
                    self.end_caps(pts, fr, zs, side * w / 2, side * (w / 2 + sw))
                    rows, uvs = row([(side * w / 2, 0.0), (side * w / 2, CURB)])
                    self.streets_mesh.strip("Curb", rows, uvs, self.side_hint(fr, -side))
            return
        if sw <= 0:
            self.skirts("Road", pts, fr, zs, w / 2)
            return
        for side in (1, -1):
            if cls.get("curb"):
                rows, uvs = row([(side * w / 2, 0.0), (side * w / 2, CURB)])
                self.streets_mesh.strip("Curb", rows, uvs, self.side_hint(fr, -side))
                rows, uvs = row([(side * w / 2, CURB), (side * (w / 2 + sw), CURB)])
                self.streets_mesh.strip("Sidewalk", rows, uvs, up)
                self.end_caps(pts, fr, zs, side * w / 2, side * (w / 2 + sw))
            else:
                rows, uvs = row([(side * w / 2, 0.0), (side * (w / 2 + sw), -0.02)])
                self.streets_mesh.strip("Verge", rows, uvs, up)
        self.skirts("Sidewalk" if cls.get("curb") else "Verge", pts, fr, zs, half,
                    lift=CURB if cls.get("curb") else -0.02)

    def end_caps(self, pts, fr, zs, o0, o1):
        """Close the sidewalk's raised ends where a street meets a pad or Wren."""
        for i, sgn in ((0, -1), (len(pts) - 1, 1)):
            p, (t, left), z = pts[i], fr[i], zs[i]
            a = (p[0] + left[0] * o0, p[1] + left[1] * o0)
            b = (p[0] + left[0] * o1, p[1] + left[1] * o1)
            rows = [[(a[0], a[1], z + CURB), (a[0], a[1], z - 0.05)],
                    [(b[0], b[1], z + CURB), (b[0], b[1], z - 0.05)]]
            uvs = [[(0, 0), (0, CURB)], [(1, 0), (1, CURB)]]
            self.streets_mesh.strip("Curb", rows, uvs, (t[0] * sgn, t[1] * sgn, 0.0))

    @staticmethod
    def side_hint(fr, side):
        def hint(r, c):
            left = fr[r][1]
            return (left[0] * side, left[1] * side, 0.0)
        return hint

    def skirts(self, slot, pts, fr, zs, half, lift=0.0):
        """Side walls from the street's edge down into the ground, however high it rides."""
        for side in (1, -1):
            rows, uvs = [], []
            for p, (t, left), z in zip(pts, fr, zs):
                q = (p[0] + left[0] * half * side, p[1] + left[1] * half * side)
                depth = max(SKIRT, z + lift - self.h(q) + 0.3)
                rows.append([(q[0], q[1], z + lift), (q[0], q[1], z + lift - depth)])
                uvs.append([(0, 0), (0, depth)])
            self.streets_mesh.strip(slot, rows, uvs, self.side_hint(fr, side))

    def build_pads(self):
        for n in self.roads["nodes"]:
            r = self.pad_radius.get(n["id"])
            if not r:
                continue
            c = (n["location"][0] / 100.0, n["location"][1] / 100.0)
            ring_xy = [self.clip_to_town(p) for p in self.ring(c, r, 20)]
            z = self.node_z[n["id"]] + PAD_LIFT
            self.streets_mesh.fan("Road", (c[0], c[1], z + CROWN * 0.5), [(p[0], p[1], z) for p in ring_xy])
            # skirt round the pad, deep enough to reach the lowest ground on its rim
            depth = max(SKIRT, z - self.pad_low[n["id"]] + 0.3)
            rows = [[(p[0], p[1], z), (p[0], p[1], z - depth)] for p in ring_xy + ring_xy[:1]]
            uvs = [[(0, 0), (0, depth)] for _ in rows]
            self.streets_mesh.strip("Road", rows, uvs,
                                    lambda r_, c_, rr=rows, cc=c: (rr[r_][0][0] - cc[0], rr[r_][0][1] - cc[1], 0.0))

    # --- corners
    CORNER_PTS = 9          # points along each corner's curb and outer edge
    CORNER_MIN_DEG = 45.0   # narrower gaps are already covered by the two streets

    def junction_ends(self, nid):
        """Every street end at a pad: (outward dir, end point, end z, half road width,
        sidewalk width, curbed, slice). Slice's Wren counts as an end with no corners."""
        c = None
        for n in self.roads["nodes"]:
            if n["id"] == nid:
                c = (n["location"][0] / 100.0, n["location"][1] / 100.0)
        ends = []
        for e in self.roads["edges"]:
            if e["pedestrianOnly"] or nid not in (e["from"], e["to"]):
                continue
            if e["street"] in SLICE_STREETS:
                shape = [(q[0] / 100.0, q[1] / 100.0) for q in e["shape"]]
                far = shape[1] if e["from"] == nid else shape[-2]
                d = tg.norm((far[0] - c[0], far[1] - c[1]))
                ends.append({"d": d, "slice": True})
                continue
            pts, zs = self.sections(e)
            if len(pts) < 2:
                continue
            if e["from"] == nid:
                p, z, q = pts[0], zs[0], pts[1]
            else:
                p, z, q = pts[-1], zs[-1], pts[-2]
            d = tg.norm((q[0] - p[0], q[1] - p[1]))
            ends.append({"nid": nid, "d": d, "p": p, "z": z, "hw": e["width"] / 200.0, "sw": e["sidewalk"] / 100.0,
                         "curb": bool(self.classes[e["class"]].get("curb")) or e["class"] == "bridge",
                         "slice": False})
        ends.sort(key=lambda en: math.atan2(en["d"][1], en["d"][0]))
        return c, ends

    @staticmethod
    def _cross_lines(a, da, b, db):
        """Where a + s*da meets b + u*db: (point, s, u), or None if parallel."""
        den = da[0] * db[1] - da[1] * db[0]
        if abs(den) < 1e-6:
            return None
        w = (b[0] - a[0], b[1] - a[1])
        s_ = (w[0] * db[1] - w[1] * db[0]) / den
        u_ = (w[0] * da[1] - w[1] * da[0]) / den
        return (a[0] + da[0] * s_, a[1] + da[1] * s_), s_, u_

    def corner_edges(self, c, A, B):
        """The curb line and the outer line of the corner between end A and the next end B
        (counter-clockwise), each a polyline from A's side to B's; None for a gap too narrow
        to pave (the two streets already cover it)."""
        n = self.CORNER_PTS
        gap = (math.atan2(B["d"][1], B["d"][0]) - math.atan2(A["d"][1], A["d"][0])) % (2 * math.pi)
        if math.degrees(gap) < self.CORNER_MIN_DEG:
            return None
        la = (-A["d"][1], A["d"][0])   # A's side facing B
        lb = (B["d"][1], -B["d"][0])   # B's side facing A
        wa, wb = A["hw"] + A["sw"], B["hw"] + B["sw"]

        def off(e, l, w):
            return (e["p"][0] + l[0] * w, e["p"][1] + l[1] * w)
        a_curb, b_curb, a_out, b_out = off(A, la, A["hw"]), off(B, lb, B["hw"]), off(A, la, wa), off(B, lb, wb)
        reach = 3.0 * self.pad_radius.get(A["nid"], 10.0)

        def near(x):
            return x and math.hypot(x[0][0] - c[0], x[0][1] - c[1]) <= reach
        if math.degrees(gap) <= 180.0:
            xo = self._cross_lines(a_out, A["d"], b_out, B["d"])
            if near(xo):
                # to a point where the two outer edges meet (behind an end if a narrow
                # street meets a wide one), and a rounded curb tucked into the corner
                xc = self._cross_lines(a_curb, A["d"], b_curb, B["d"])
                y = xc[0] if near(xc) else ((a_curb[0] + b_curb[0]) / 2, (a_curb[1] + b_curb[1]) / 2)
                curb = []
                for i in range(n):
                    t = i / (n - 1)
                    curb.append(((1 - t) ** 2 * a_curb[0] + 2 * (1 - t) * t * y[0] + t * t * b_curb[0],
                                 (1 - t) ** 2 * a_curb[1] + 2 * (1 - t) * t * y[1] + t * t * b_curb[1]))
                return curb, [a_out, xo[0], b_out]
        # Round the outside of a bend (or a near-straight side whose edges don't meet): back
        # along each edge to where it passes the junction, then an arc round the centre.
        a0 = math.atan2(la[1], la[0])
        span = (math.atan2(lb[1], lb[0]) - a0 + math.pi) % (2 * math.pi) - math.pi

        def arc(ra, rb):
            return [(c[0] + (ra + (rb - ra) * i / (n - 1)) * math.cos(a0 + span * i / (n - 1)),
                     c[1] + (ra + (rb - ra) * i / (n - 1)) * math.sin(a0 + span * i / (n - 1))) for i in range(n)]
        return [a_curb] + arc(A["hw"], B["hw"]) + [b_curb], [a_out] + arc(wa, wb) + [b_out]

    @staticmethod
    def _top(e):
        """Height of an end's outer band over its deck: sidewalk, verge, or none."""
        if e["sw"] <= 0:
            return 0.0
        return CURB if e["curb"] else -0.02

    @staticmethod
    def _clean(ring):
        """Drop repeated and collinear points from a closed outline of ((x, y), z)."""
        out = []
        for pz in ring:
            if out and math.hypot(pz[0][0] - out[-1][0][0], pz[0][1] - out[-1][0][1]) < 0.02:
                continue
            out.append(pz)
        if len(out) > 1 and math.hypot(out[0][0][0] - out[-1][0][0], out[0][0][1] - out[-1][0][1]) < 0.02:
            out.pop()
        changed = True
        while changed and len(out) > 3:
            changed = False
            for i in range(len(out)):
                a, b, c = out[i - 1][0], out[i][0], out[(i + 1) % len(out)][0]
                if abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) < 1e-4:
                    out.pop(i)
                    changed = True
                    break
        return out

    @staticmethod
    def _out_of_wren(p):
        """Push a point out of the box round Slice's Wren (onto its X edge)."""
        if abs(p[0]) < SLICE_TOWN_X and abs(p[1]) < SLICE_TOWN_Y:
            return (math.copysign(SLICE_TOWN_X, p[0] if p[0] else 1.0), p[1])
        return p

    def build_corners(self):
        """Pave the corners between the streets at each junction pad: road from the pad out
        to each street's end and to a rounded curb, then the corner's sidewalk (raised where
        either street has curbs, ramping to a flush verge where the other has none) out to
        where the two streets' outer edges meet, and skirts into the ground."""
        self.corners = []
        up = (0.0, 0.0, 1.0)
        below = _Tops(self.streets_mesh)  # the streets and pads as built, before any corner
        for nid in sorted(self.pad_radius):
            c, ends = self.junction_ends(nid)
            real = [e for e in ends if not e["slice"]]
            if len(ends) < 2 or not real:
                continue
            # the road fill sits a hair under the pad and under every street end and verge
            fill_z = min(self.node_z[nid] + PAD_LIFT - 0.01, min(e["z"] for e in real) - 0.05)

            def under(q):
                """A fill point: under the pad and under every street top already there."""
                q = self._out_of_wren(q)
                zs_ = below.lowest(q)
                return (q[0], q[1], fill_z if zs_ is None else min(fill_z, zs_ - 0.02))

            def fill(points):
                self.streets_mesh.fan_open("Road", under(c), [under(q) for q in points])
            for A in real:
                # The pad is a circle and a street's end is square: fill the street's whole
                # band from the junction centre out to its end line.
                left = (-A["d"][1], A["d"][0])
                w = A["hw"] + A["sw"]
                band = [(c[0] - left[0] * w, c[1] - left[1] * w), (A["p"][0] - left[0] * w, A["p"][1] - left[1] * w),
                        (A["p"][0] + left[0] * w, A["p"][1] + left[1] * w), (c[0] + left[0] * w, c[1] + left[1] * w)]
                self.streets_mesh.polygon("Road", [under(q) for q in band])
            for k, A in enumerate(ends):
                B = ends[(k + 1) % len(ends)]
                if A["slice"] or B["slice"] or A is B:
                    continue
                got = self.corner_edges(c, A, B)
                if not got:
                    continue
                curb, outer = got
                if any(abs(q[0]) < SLICE_TOWN_X and abs(q[1]) < SLICE_TOWN_Y for q in curb + outer):
                    continue  # Slice's Wren Street box
                fill(curb)
                if A["sw"] <= 0 and B["sw"] <= 0:
                    self.corners.append({"node": nid, "curb": curb, "outer": outer, "kind": "road"})
                    continue
                raised = [e for e in (A, B) if e["curb"] and e["sw"] > 0]
                curbed = bool(raised)
                ta, tb = A["z"] + self._top(A), B["z"] + self._top(B)
                flush_end = None
                if len(raised) == 1:
                    # A sidewalk street meets one without: the corner stays raised all round
                    # and ends in a curb along the other street's end, like a sidewalk's end.
                    flush_end = B if raised[0] is A else A
                    ta = tb = max(raised[0]["z"] + CURB, flush_end["z"] + 0.01)

                def zq(q):
                    """Blend the two ends' tops by how far q is from each end's line."""
                    da = abs((q[0] - A["p"][0]) * A["d"][0] + (q[1] - A["p"][1]) * A["d"][1])
                    db = abs((q[0] - B["p"][0]) * B["d"][0] + (q[1] - B["p"][1]) * B["d"][1])
                    # squared, so the top is level for a while off each end's line
                    z = ta if da + db < 1e-6 else ta + (tb - ta) * da * da / (da * da + db * db)
                    if not curbed:
                        # a flush verge corner sits 1 cm under the street verges it meets,
                        # so where it overlaps them the two never shimmer
                        z = min(z, min(A["z"], B["z"]) - 0.03)
                        lo = below.lowest(q, pad=0.0)
                        if lo is not None:  # over a street that falls away: follow it down
                            z = min(z, lo - 0.01)
                    return z
                slot = "Sidewalk" if curbed else "Verge"
                nc, no = len(curb), len(outer)
                hit = _segments_meet(curb[0], outer[0], curb[-1], outer[-1])
                if hit:  # the two ends' cross-sections cross: only the nook inside them is bare
                    ring, edge = [(hit, (ta + tb) / 2)], []
                else:
                    edge = [(q, zq(q)) for q in outer]
                    ring = list(edge)
                ring += [(q, zq(q)) for q in reversed(curb)]
                ring = self._clean(ring)
                if not self.streets_mesh.polygon(slot, [(q[0], q[1], z) for q, z in ring], up):
                    # an outline that crosses itself: pave flush out to the outer line instead
                    fill(outer)
                    self.corners.append({"node": nid, "curb": outer, "outer": outer, "kind": "road"})
                    continue
                if curbed:  # curb face down to the road fill, where the corner stands above it
                    rows = [[(q[0], q[1], zq(q)), (q[0], q[1], fill_z - 0.02)] for q in curb]
                    uvs = [[(i, 0.0), (i, CURB)] for i in range(nc)]
                    self.streets_mesh.strip("Curb", rows, uvs,
                                            lambda r_, c_, rr=rows, cc=c: (cc[0] - rr[r_][0][0], cc[1] - rr[r_][0][1], 0.0))
                if flush_end is not None:  # the curb at the flush street's end
                    q0 = curb[0] if flush_end is A else curb[-1]
                    q1 = hit or (outer[0] if flush_end is A else outer[-1])
                    zl = flush_end["z"] - 0.05
                    rows = [[(q0[0], q0[1], ta), (q0[0], q0[1], zl)], [(q1[0], q1[1], ta), (q1[0], q1[1], zl)]]
                    self.streets_mesh.strip("Curb", rows, [[(0, 0), (0, 1)], [(1, 0), (1, 1)]],
                                            (flush_end["d"][0], flush_end["d"][1], 0.0))
                if edge:
                    self._skirt_corner(c, edge, slot)
                self.corners.append({"node": nid, "curb": curb, "outer": outer,
                                     "kind": "sidewalk" if curbed else "verge"})

    def _skirt_corner(self, c, edge, slot):
        """A corner's outer edge ((x, y), top z), walled down into the ground."""
        rows = []
        for q, z in edge:
            depth = max(SKIRT, z - self.h(q) + 0.3)
            rows.append([(q[0], q[1], z), (q[0], q[1], z - depth)])
        uvs = [[(i, 0.0), (i, 1.0)] for i in range(len(rows))]
        self.streets_mesh.strip(slot, rows, uvs,
                                lambda r_, c_, rr=rows, cc=c: (rr[r_][0][0] - cc[0], rr[r_][0][1] - cc[1], 0.0))

    # --- water
    def build_river(self):
        river = self.gen.plan["river"]
        centre = [tuple(p) for p in river["centre"]]
        widths = river["width"]
        pts = resample(centre, WATER_STEP)
        # exact cross-sections where the water leaves the lip and where it lands, so the
        # curtain is one clean, near-vertical strip
        f = river["falls"]
        crest = f["crest"][0][1]
        for off in f.get("curtainY", [-1.0, -2.2]):
            ty = crest + off
            for i in range(len(pts) - 1):
                a, b = pts[i], pts[i + 1]
                if (a[1] - ty) * (b[1] - ty) < 0:
                    t = (ty - a[1]) / (b[1] - a[1])
                    pts.insert(i + 1, (a[0] + (b[0] - a[0]) * t, ty))
                    break
        # width per resampled point: interpolate by nearest original segment
        seg_len = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(centre, centre[1:])]
        def width_at(p):
            best = None
            for i, (a, b) in enumerate(zip(centre, centre[1:])):
                ab = (b[0] - a[0], b[1] - a[1])
                t = min(max(((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1]) / (seg_len[i] ** 2), 0.0), 1.0)
                q = (a[0] + ab[0] * t, a[1] + ab[1] * t)
                d = math.hypot(p[0] - q[0], p[1] - q[1])
                if best is None or d < best[0]:
                    best = (d, widths[i] + (widths[i + 1] - widths[i]) * t)
            return best[1]
        fr = frames(pts)
        # Near the crest the cross-sections run straight along it (x), so the lip and the
        # curtain are level from bank to bank even though the river bends there.
        for i, p in enumerate(pts):
            if abs(p[1] - crest) <= 8.0:
                t, left = fr[i]
                fr[i] = (t, (math.copysign(1.0, left[0]), 0.0))
        rows, uvs, along = [], [], 0.0
        for i, (p, (t, left)) in enumerate(zip(pts, fr)):
            if i:
                along += math.hypot(p[0] - pts[i - 1][0], p[1] - pts[i - 1][1])
            hw = width_at(p) / 2 + 2.0  # run under the banks
            z = self.terrain.river_surface(p)
            rows.append([(p[0] + left[0] * hw, p[1] + left[1] * hw, z), (p[0], p[1], z),
                         (p[0] - left[0] * hw, p[1] - left[1] * hw, z)])
            # Water UVs: U = metres along the river, V = metres in from the mesh edge
            # (0 under the banks, hw mid-stream). M_ITH_Town_River grows ice in from V 0.
            uvs.append([(along, 0.0), (along, hw), (along, 0.0)])
        # split rows into calm water and the Falls (where the surface drops steeply)
        calm, falls = [], []
        for i in range(len(rows) - 1):
            dz = abs(rows[i][1][2] - rows[i + 1][1][2])
            (falls if dz > 0.25 * WATER_STEP else calm).append(i)
        for idxs, slot in ((calm, "Water"), (falls, "Falls")):
            for run in _runs(idxs):
                sub_rows = rows[run[0]:run[-1] + 2]
                sub_uvs = uvs[run[0]:run[-1] + 2]
                self.water_mesh.strip(slot, sub_rows, sub_uvs, (0.0, 0.0, 1.0))
        self.falls_rows = falls
        # the pool runs on under the curtain into the cave, up to the back wall
        foot = crest + f.get("curtainY", [-1.0, -2.2])[1]
        back = crest + f.get("caveDepthM", 5.0) - 1.0
        cx = (f["crest"][0][0] + f["crest"][1][0]) / 2.0
        _, hw = self.terrain.river_dist((cx, crest))
        zp = self.terrain.river_surface((cx, foot - 1.0))
        xa, xb = cx - hw - 2.0, cx + hw + 2.0
        rows = [[(xa, y, zp), (cx, y, zp), (xb, y, zp)] for y in (foot, back)]
        self.water_mesh.strip("Water", rows, [[(y, 0.0), (y, hw + 2.0), (y, 0.0)] for y in (foot, back)],
                              (0.0, 0.0, 1.0))

    def build_lakes(self):
        for w in self.gen.plan.get("water", []):
            cx, cy = w["centre"]
            rx, ry = w["radius"]
            # The pit is carved into a slope: the surface sits just under the lowest
            # point of the rim, and its edge runs out under the banks all round.
            z = min(self.h(p) for p in self.ring((cx, cy), rx, 96, ry)) - 0.3
            ring = []
            for i in range(48):
                a = 2 * math.pi * i / 48
                k = 0.95
                while k < 1.25 and self.h((cx + rx * k * math.cos(a), cy + ry * k * math.sin(a))) < z + 0.3:
                    k += 0.02
                k = min(k + 0.04, 1.3)
                ring.append((cx + rx * k * math.cos(a), cy + ry * k * math.sin(a), z))
            # V = metres in from the edge (0 on the ring, the radius at the centre)
            self.water_mesh.fan("Water", (cx, cy, z), ring, centre_uv=(cx, min(rx, ry)),
                                ring_uvs=[(p[0], 0.0) for p in ring])

    def run(self):
        self.junction_radii()
        for e in self.roads["edges"]:
            if e["street"] in SLICE_STREETS:
                # Slice hand-builds Wren over X -85..+85 (SLC-04); Town paves the short
                # stubs from there to the end junctions.
                for stub in self.slice_stubs(e):
                    self.build_edge(stub)
                continue
            self.build_edge(e)
        self.build_pads()
        self.build_corners()
        self.build_river()
        self.build_lakes()
        return self


def _runs(idxs):
    run = []
    for i in idxs:
        if run and i != run[-1] + 1:
            yield run
            run = []
        run.append(i)
    if run:
        yield run


def build(gen=None):
    gen = gen or tg.generate()
    return Builder(gen).run()


class Surface:
    """Heights of the built street mesh, for things that stand on it (street furniture,
    walks meeting the sidewalk, street trees): a vertical ray against the very triangles
    Builder writes, so placements match the geometry exactly (curves, eased ends, pads)."""

    CELL = 5.0
    WHAT = {"Road": "road", "BridgeDeck": "road", "Sidewalk": "sidewalk", "Verge": "verge", "Path": "path",
            "Curb": "sidewalk"}

    def __init__(self, gen, mesh=None):
        mesh = mesh or Builder(gen).run().streets_mesh
        self.tris, self.grid = [], {}
        for slot in sorted(mesh.slots):
            pos, _, tris, _ = mesh.slots[slot]
            for a, b, c in tris:
                A, B, C = pos[a], pos[b], pos[c]
                if abs((B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0])) < 1e-9:
                    continue  # vertical: curb faces, skirts
                k = len(self.tris)
                self.tris.append((A, B, C, self.WHAT.get(slot, slot)))
                xs, ys = (A[0], B[0], C[0]), (A[1], B[1], C[1])
                for i in range(int(math.floor(min(xs) / self.CELL)), int(math.floor(max(xs) / self.CELL)) + 1):
                    for j in range(int(math.floor(min(ys) / self.CELL)), int(math.floor(max(ys) / self.CELL)) + 1):
                        self.grid.setdefault((i, j), []).append(k)

    def top(self, p):
        """(z, what) of the highest paving over p (metres): what is 'road', 'sidewalk',
        'verge' or 'path'; (None, None) off the paving."""
        best = None
        for k in self.grid.get((int(math.floor(p[0] / self.CELL)), int(math.floor(p[1] / self.CELL))), ()):
            A, B, C, what = self.tris[k]
            d = (B[1] - C[1]) * (A[0] - C[0]) + (C[0] - B[0]) * (A[1] - C[1])
            l1 = ((B[1] - C[1]) * (p[0] - C[0]) + (C[0] - B[0]) * (p[1] - C[1])) / d
            l2 = ((C[1] - A[1]) * (p[0] - C[0]) + (A[0] - C[0]) * (p[1] - C[1])) / d
            l3 = 1.0 - l1 - l2
            if min(l1, l2, l3) >= -1e-9:
                z = l1 * A[2] + l2 * B[2] + l3 * C[2]
                if best is None or z > best[0]:
                    best = (z, what)
        return best if best else (None, None)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(tg.ROOT, "SourceArt", "Town", "Generated"))
    args = ap.parse_args(argv)
    os.makedirs(args.out, exist_ok=True)
    b = build()
    h = tg.plan_hash()
    for mesh in (b.streets_mesh, b.water_mesh):
        path = os.path.join(args.out, mesh.name + ".glb")
        write_glb(mesh, path, {"planHash": h})
        print("%s: %d triangles" % (path, mesh.triangle_count()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
