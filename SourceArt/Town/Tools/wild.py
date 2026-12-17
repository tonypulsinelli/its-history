#!/usr/bin/env python3
"""The wild land outside the lots for Marrow Falls (Town studio, the plan's "Wild graph").

Scatters trees, shrubs and reeds over the valley outside every lot, road, site and the water,
and lays out the south fields, the co-op's orchard and a few fallow meadows:

  Data/Town/wild.json                 every instance [type, x, y, z, yaw, scale, zone] (cm, UE
                                      axes, z on the terrain; street trees on the sidewalk top) and the field / orchard / meadow
                                      polygons, for the PCG wild graph (or for placing instances
                                      straight from the file)
  SM_ITH_Town_Wild_<Zone>.glb         one merged grey-box mesh per zone: each tree a trunk box and
                                      a crown (a prism with a cone, or a box)

Zones: bluff_woods, valley_woods, riverbank, south_fields, orchard, founders_green, street_trees.
Spacing is a jittered grid (jitter from sha256 of the zone and cell, never `random`), then a
minimum trunk spacing per type. Every crown keeps clear of the plan's sightlines and of the
Falls and the overlook's view of it.

Units and axes as townmesh.py (glTF metres, UE (X, Y, Z) -> glTF (X, Z, Y)); pivot at the world
origin, so place each actor at (0, 0, 0). Pure Python, deterministic.

Run:  python3 SourceArt/Town/Tools/wild.py                 (writes Data/Town/wild.json and the .glb)
      python3 SourceArt/Town/Tools/wild.py --check         (fails if wild.json is stale)
"""
import argparse
import hashlib
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import towngen as tg  # noqa: E402
import townmesh as tm  # noqa: E402
from landmarks import box  # noqa: E402
from districts import WREN_BOX, prism  # noqa: E402

CM = 100.0
DATA_OUT = os.path.join(tg.ROOT, "Data", "Town", "wild.json")
LANDMARKS = os.path.join(tg.ROOT, "Data", "Town", "landmarks.json")
STREET_DRESSING = os.path.join(tg.ROOT, "Data", "Town", "street_dressing.json")
YARD_DRESSING = os.path.join(tg.ROOT, "Data", "Town", "yard_dressing.json")
PIECE_CLEAR = 0.4        # m between a trunk's side and a street or yard piece

ROAD_MARGIN = 1.0             # m past a road's sidewalk
BANK = 16.0                   # m past the river's half width: the carved banks, riverbank zone only
EYE = 1.7                     # m: sightline eye height
TARGET = 10.0                 # m: sightline target above the ground
SIGHT_MARGIN = 0.5            # m added to every crown radius against a sightline
TRI_BUDGET = 60000

SLOTS = {
    "Bark":    {"base": [0.16, 0.12, 0.09], "rough": 0.95},
    "Leaves":  {"base": [0.09, 0.17, 0.05], "rough": 1.0},
    "Needles": {"base": [0.04, 0.11, 0.05], "rough": 1.0},
    "Shrub":   {"base": [0.10, 0.15, 0.06], "rough": 1.0},
    "Reeds":   {"base": [0.30, 0.31, 0.15], "rough": 1.0},
}
for _k, _v in SLOTS.items():
    tm.SLOTS.setdefault(_k, _v)

# height and crown radius (m, scale 1), crown base as a fraction of height, trunk width (m),
# minimum trunk spacing (m; two instances keep the mean of their spacings apart), crown shape
TYPES = {
    "oak":           (16.0, 6.5, 0.32, 0.7, 7.0, "round", "Broad and old: the Bluff, Founders' Green, Oak Avenue, hedgerows."),
    "maple":         (15.0, 5.5, 0.35, 0.5, 6.0, "round", "Valley woods and hedgerows; stands in for Elm Street's elms until World art has one."),
    "pine":          (18.0, 3.5, 0.18, 0.45, 4.5, "pine", "White pine: the woods' dark mass on the Bluff and the valley edges."),
    "birch":         (13.0, 3.5, 0.40, 0.3, 4.0, "round", "Light, thin; mixed into the woods."),
    "willow":        (11.0, 6.0, 0.22, 0.6, 7.0, "willow", "On the carved river banks, crowns over the water."),
    "shrub":         (1.8, 1.5, 0.0, 0.0, 2.0, "box", "Understory and hedgerow scrub."),
    "reeds":         (1.5, 0.8, 0.0, 0.0, 1.2, "reeds", "At the river's waterline, never in the water."),
    "orchard_apple": (5.0, 2.5, 0.35, 0.25, 5.5, "box", "The co-op's orchard, planted in rows."),
}
MOUTH = 6.0              # m a walk's or driveway's keep-out runs on toward the street (its mouth)
TREE_LAWN = 0.9          # m from the curb face to a street tree's centre
TRUNK_HALF_MAX = max(t[3] for t in TYPES.values()) * 1.15 / 2  # m: widest trunk at the largest street-tree scale
ZONES = ("bluff_woods", "valley_woods", "riverbank", "south_fields", "orchard", "founders_green", "street_trees")
# Zones written to wild.json but never baked: Slice's IHTownDirector places the street trees (World's
# seasonal kit maples); the rows stay as position hints and keep the woods off the tree lawns.
RUNTIME_ZONES = ("street_trees",)
STREET_TREES = (("elm_street", "maple"), ("oak_avenue", "oak"))


def rnd(*key):
    """Six stable floats in [0, 1) from a key: same on every machine and run."""
    h = hashlib.sha256("|".join(str(k) for k in key).encode("utf-8")).digest()
    return [int.from_bytes(h[i:i + 4], "little") / 4294967296.0 for i in range(0, 24, 4)]


def pick(u, table):
    """table: [(weight, item)]; u in [0, 1)."""
    tot = sum(w for w, _ in table)
    acc = 0.0
    for w, it in table:
        acc += w / tot
        if u < acc:
            return it
    return table[-1][1]


def mesh_name(zone):
    return "SM_ITH_Town_Wild_" + "".join(w.capitalize() for w in zone.split("_"))


def seg_dist(p, a, b):
    ab = (b[0] - a[0], b[1] - a[1])
    l2 = ab[0] * ab[0] + ab[1] * ab[1]
    t = 0.0 if l2 < 1e-12 else min(max(((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1]) / l2, 0.0), 1.0)
    return math.hypot(p[0] - a[0] - ab[0] * t, p[1] - a[1] - ab[1] * t)


def in_obox(p, c, u, hu, hv, margin=0.0):
    dx, dy = p[0] - c[0], p[1] - c[1]
    return abs(dx * u[0] + dy * u[1]) <= hu + margin and abs(-dx * u[1] + dy * u[0]) <= hv + margin


def seg_hits_cylinder(a, b, c, r, z0, z1):
    """Does the 3D segment a-b pass through the upright cylinder (centre c, radius r, z0..z1)?"""
    dx, dy, dz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    # z range -> t range
    if abs(dz) < 1e-12:
        if not (z0 <= a[2] <= z1):
            return False
        t0, t1 = 0.0, 1.0
    else:
        ta, tb = (z0 - a[2]) / dz, (z1 - a[2]) / dz
        t0, t1 = max(min(ta, tb), 0.0), min(max(ta, tb), 1.0)
        if t0 > t1:
            return False
    # horizontal distance^2 < r^2 -> quadratic in t
    fx, fy = a[0] - c[0], a[1] - c[1]
    qa = dx * dx + dy * dy
    qb = 2 * (fx * dx + fy * dy)
    qc = fx * fx + fy * fy - r * r
    if qa < 1e-12:
        return qc < 0
    disc = qb * qb - 4 * qa * qc
    if disc < 0:
        return False
    s = math.sqrt(disc)
    u0, u1 = (-qb - s) / (2 * qa), (-qb + s) / (2 * qa)
    return max(u0, t0) <= min(u1, t1)


def crown_of(kind, x, y, z, scale):
    """(centre, radius, z0, z1) of an instance's crown, metres."""
    h, r, base = TYPES[kind][0], TYPES[kind][1], TYPES[kind][2]
    return (x, y), r * scale, z + h * base * scale, z + h * scale


class Wild:
    def __init__(self, gen, landmarks_doc=None):
        self.gen = gen
        self.t = gen.terrain
        self.plan = gen.plan
        if landmarks_doc is None:
            with open(LANDMARKS, encoding="utf-8") as f:
                landmarks_doc = json.load(f)
        self.lmk = landmarks_doc
        b0, b1 = self.plan["bounds"]["min"], self.plan["bounds"]["max"]
        self.bounds = (b0[0], b0[1], b1[0], b1[1])
        self.instances = []           # [type, x_cm, y_cm, z_cm, yaw, scale, zone]
        self.areas = []
        self.spatial = {}             # (i, j) -> [instance index]; lookups only
        self.rejected = {}
        self.sf = tm.Surface(gen)
        self.build_exclusions()
        self.build_sightlines()

    # ------------------------------------------------------------------ exclusions
    def build_exclusions(self):
        """Static keep-outs, bucketed in a 40 m grid (looked up, never iterated)."""
        self.cell = 40.0
        self.buckets = {}
        shapes = []
        for e in self.gen.roads["edges"]:
            half = e["width"] / 200.0 + e["sidewalk"] / 100.0 + ROAD_MARGIN
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            for a, b in zip(pts, pts[1:]):
                shapes.append(("road", e["street"], a, b, half, e["width"] / 200.0))
        for l in self.gen.lots:
            pc, ps, yaw = l["parcel"]["centre"], l["parcel"]["size"], math.radians(l["transform"]["yaw"])
            shapes.append(("box", ("lot", l["address"]), (pc[0] / CM, pc[1] / CM), (math.cos(yaw), math.sin(yaw)),
                           ps[0] / 200.0, ps[1] / 200.0))
        for s in self.gen.sites:
            bx = s["box"]
            shapes.append(("box", ("site", s["id"]), bx.c, bx.u, bx.hu, bx.hv))
        for g in self.plan["terrain"].get("grading", []):
            x0, y0, x1, y1 = g["rect"]
            shapes.append(("box", ("grading", g["id"]), ((x0 + x1) / 2, (y0 + y1) / 2), (1.0, 0.0),
                           (x1 - x0) / 2 + 2.0, (y1 - y0) / 2 + 2.0))
        # street furniture and yard pieces (streetdress.py and yards.py run first)
        for path, tag in ((STREET_DRESSING, "street"), (YARD_DRESSING, "yard")):
            with open(path, encoding="utf-8") as f:
                doc = json.load(f)
            for row in doc["instances"]:
                typ, x, y, _, yaw = row[:5]
                fx, fy = doc["types"][typ].get("ground_cm", doc["types"][typ]["footprint_cm"])
                a = math.radians(yaw)
                pad = PIECE_CLEAR + TRUNK_HALF_MAX
                u = (math.cos(a), math.sin(a))
                c = (x / CM, y / CM)
                if typ in ("walk_slab", "drive_slab"):
                    # the slab and its mouth across the sidewalk: the run's local -Y is the street
                    c = (c[0] + u[1] * MOUTH / 2, c[1] - u[0] * MOUTH / 2)
                    fy += MOUTH * CM
                shapes.append(("box", (tag, typ), c, u, fx / 200.0 + pad, fy / 200.0 + pad))
        pv = self.lmk["landmarks"]["the_falls"]["placeVolume"]
        self.falls_box = ((pv["centre"][0] / CM, pv["centre"][1] / CM), (1.0, 0.0),
                          pv["size"][0] / 200.0, pv["size"][1] / 200.0)
        shapes.append(("box", ("falls",),) + self.falls_box)
        for pk in self.plan.get("parks", []):
            if pk["id"] == "founders_green":
                continue
            xs, ys = [q[0] for q in pk["polygon"]], [q[1] for q in pk["polygon"]]
            shapes.append(("box", ("park", pk["id"]), ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2), (1.0, 0.0),
                           (max(xs) - min(xs)) / 2 + 2.0, (max(ys) - min(ys)) / 2 + 2.0))
        self.shapes = shapes
        for k, s in enumerate(shapes):
            if s[0] == "road":
                a, b, half = s[2], s[3], s[4]
                lo = (min(a[0], b[0]) - half, min(a[1], b[1]) - half)
                hi = (max(a[0], b[0]) + half, max(a[1], b[1]) + half)
            else:
                c, u, hu, hv = s[2], s[3], s[4], s[5]
                ex = abs(u[0]) * hu + abs(u[1]) * hv
                ey = abs(u[1]) * hu + abs(u[0]) * hv
                lo, hi = (c[0] - ex, c[1] - ey), (c[0] + ex, c[1] + ey)
            for i in range(int(math.floor((lo[0] - 2) / self.cell)), int(math.floor((hi[0] + 2) / self.cell)) + 1):
                for j in range(int(math.floor((lo[1] - 2) / self.cell)), int(math.floor((hi[1] + 2) / self.cell)) + 1):
                    self.buckets.setdefault((i, j), []).append(k)

    def in_water(self, p, bank=0.0):
        """The river (with `bank` m of its carved banks), the quarry lake's carved shore, or any
        ground under the river's surface."""
        d, hw = self.t.river_dist(p)
        if d < hw + bank:
            return True
        if d < hw + BANK and self.t.height(p) < self.t.river_surface(p) + 0.05:
            return True
        for w in self.plan.get("water", []):
            cx, cy = w["centre"]
            rx, ry = w["radius"]
            if math.hypot((p[0] - cx) / rx, (p[1] - cy) / ry) < 1.3:
                return True
        return False

    def blocked(self, p, margin=0.5, own_street=None, bank=BANK):
        """Why a trunk at p (metres) may not stand there, or None."""
        x0, y0, x1, y1 = self.bounds
        if not (x0 + 2 <= p[0] <= x1 - 2 and y0 + 2 <= p[1] <= y1 - 2):
            return "bounds"
        if abs(p[0]) < WREN_BOX[0] + margin and abs(p[1]) < WREN_BOX[1] + margin:
            return "wren"
        for k in self.buckets.get((int(math.floor(p[0] / self.cell)), int(math.floor(p[1] / self.cell))), ()):
            s = self.shapes[k]
            if s[0] == "road":
                if s[1] == own_street:
                    if seg_dist(p, s[2], s[3]) < s[5] + 0.5:  # keep off the carriageway and curb
                        return "road"
                elif seg_dist(p, s[2], s[3]) < s[4] + margin:
                    return "road"
            elif in_obox(p, s[2], s[3], s[4], s[5], margin):
                return s[1][0]
        if self.in_water(p, bank):
            return "water"
        return None

    # ------------------------------------------------------------------ crowns
    def build_sightlines(self):
        h = self.t.height
        self.sightlines = []
        for s in self.plan["sightlines"]:
            a, b = tuple(s["from"]), tuple(s["to"])
            self.sightlines.append(((a[0], a[1], h(a) + EYE), (b[0], b[1], h(b) + TARGET)))
        # the overlook's view of the Falls: the railing and the coin viewer to the lip and the spray
        an = self.lmk["landmarks"]["the_falls"]["anchors"]
        for frm in ("railing_carving", "coin_viewer", "stair_top"):
            fa = an[frm]["location"]
            for to in ("curtain_top", "spray"):
                ta = an[to]["location"]
                self.sightlines.append(((fa[0] / CM, fa[1] / CM, fa[2] / CM + EYE), (ta[0] / CM, ta[1] / CM, ta[2] / CM)))

    def crown_clear(self, kind, p, z, scale):
        c, r, z0, z1 = crown_of(kind, p[0], p[1], z, scale)
        for a, b in self.sightlines:
            if seg_hits_cylinder(a, b, c, r + SIGHT_MARGIN, z0, z1):
                return False
        fc, fu, fhu, fhv = self.falls_box
        if in_obox(c, fc, fu, fhu, fhv, r):
            return False
        return True

    # ------------------------------------------------------------------ placing
    def near(self, p, kind):
        sp = TYPES[kind][4]
        i0, j0 = int(math.floor(p[0] / 10.0)), int(math.floor(p[1] / 10.0))
        for i in range(i0 - 1, i0 + 2):
            for j in range(j0 - 1, j0 + 2):
                for k in self.spatial.get((i, j), ()):
                    q = self.instances[k]
                    need = (sp + TYPES[q[0]][4]) / 2.0
                    if math.hypot(q[1] / CM - p[0], q[2] / CM - p[1]) < need:
                        return True
        return False

    def place(self, zone, kind, p, yaw, scale, own_street=None, bank=BANK, margin=0.5):
        """Try one instance; True if it stands."""
        p = (round(p[0] * CM) / CM, round(p[1] * CM) / CM)
        why = self.blocked(p, margin, own_street, bank)
        crown = TYPES[kind][1] * scale
        if why is None and abs(p[0]) < WREN_BOX[0] + crown and abs(p[1]) < WREN_BOX[1] + crown:
            why = "wren"  # its crown would hang over Slice's street
        if why is None and self.near(p, kind):
            why = "spacing"
        z = None
        if why is None:
            z = self.t.height(p)
            if zone == "street_trees":  # on the raised sidewalk: stand on its top
                top, _ = self.sf.top(p)
                if top is None:
                    why = "no_sidewalk"  # a gap in the paving (a junction's corner)
                else:
                    z = max(z, top)
            z = round(z * CM) / CM
            if not self.crown_clear(kind, p, z, scale):
                why = "sightline"
        if why:
            self.rejected[why] = self.rejected.get(why, 0) + 1
            return False
        k = len(self.instances)
        self.instances.append([kind, int(round(p[0] * CM)), int(round(p[1] * CM)), int(round(z * CM)),
                               int(round(yaw)) % 360, round(scale, 2), zone])
        self.spatial.setdefault((int(math.floor(p[0] / 10.0)), int(math.floor(p[1] / 10.0))), []).append(k)
        return True

    def scatter(self, zone, rect, step, inside, species, shrubs=0.0):
        """Jittered grid over rect (x0, y0, x1, y1) where inside(p) holds."""
        x0, y0, x1, y1 = rect
        nx, ny = int(math.ceil((x1 - x0) / step)), int(math.ceil((y1 - y0) / step))
        for j in range(ny):
            for i in range(nx):
                u = rnd(zone, i, j)
                p = (x0 + (i + 0.15 + 0.7 * u[0]) * step, y0 + (j + 0.15 + 0.7 * u[1]) * step)
                if not inside(p):
                    continue
                kind = pick(u[2], species)
                self.place(zone, kind, p, u[3] * 360.0, 0.8 + 0.4 * u[4])
                if u[5] < shrubs:
                    v = rnd(zone, "shrub", i, j)
                    q = (p[0] + (v[0] - 0.5) * step * 0.6, p[1] + (v[1] - 0.5) * step * 0.6)
                    if inside(q):
                        self.place(zone, "shrub", q, v[3] * 360.0, 0.7 + 0.6 * v[4])

    # ------------------------------------------------------------------ zones
    def founders_green(self):
        pk = [p for p in self.plan["parks"] if p["id"] == "founders_green"][0]
        xs, ys = [q[0] for q in pk["polygon"]], [q[1] for q in pk["polygon"]]
        c = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2)
        rx, ry = (max(xs) - min(xs)) / 2 - 16.0, (max(ys) - min(ys)) / 2 - 16.0
        self.green_clear = (c, rx * 0.62, ry * 0.62)  # bandstand and ball diamond: nothing within
        for k in range(8):
            u = rnd("founders_green", k)
            a = 2 * math.pi * (k + 0.5 + 0.3 * (u[0] - 0.5)) / 8
            f = 0.9 + 0.1 * u[1]
            p = (c[0] + rx * f * math.cos(a), c[1] + ry * f * math.sin(a))
            self.place("founders_green", "oak", p, u[3] * 360.0, 1.3 + 0.2 * u[4])

    def street_trees(self):
        for sid, kind in STREET_TREES:
            s = self.gen.streets[sid]
            curb = self.gen.classes[s["class"]]["width"] * 0.5  # the tree lawn: just in from the curb
            off = curb + TREE_LAWN
            pts = [tuple(q) for q in s["points"]]
            total = tg.polyline_length(pts)
            for side in (-1, 1):
                st = 12.0
                k = 0
                while st < total - 12.0:
                    p, t, _ = tg.point_at(pts, st)
                    n = tg.right_of(t)
                    u = rnd(sid, side, k)
                    for ds in (0.0, 2.0, -2.0, 4.0, -4.0):  # slide off a lamp, hydrant or sign
                        pp, tt, _ = tg.point_at(pts, st + ds)
                        nn = tg.right_of(tt)
                        q = (pp[0] + nn[0] * side * off, pp[1] + nn[1] * side * off)
                        if self.place("street_trees", kind, q, u[3] * 360.0, 0.85 + 0.3 * u[4], own_street=sid,
                                      margin=0.0):
                            break
                    st += 15.0
                    k += 1

    def orchard(self):
        site = [s for s in self.gen.sites if s["id"] == "farm_coop"][0]["box"]
        u, v = site.u, site.v
        L, W = 96.0, 72.0
        best = None
        for side in (1, -1):  # beside the co-op, on whichever side has room
            c = (site.c[0] + u[0] * side * (site.hu + 10 + L / 2), site.c[1] + u[1] * side * (site.hu + 10 + L / 2))
            ok = sum(1 for i in range(13) for j in range(10)
                     if self.blocked((c[0] + u[0] * (i - 6) * 7.0 + v[0] * (j - 4.5) * 7.0,
                                      c[1] + u[1] * (i - 6) * 7.0 + v[1] * (j - 4.5) * 7.0)) is None)
            if best is None or ok > best[0]:
                best = (ok, c)
        c = best[1]
        corners = [(c[0] + u[0] * sx * L / 2 + v[0] * sy * W / 2, c[1] + u[1] * sx * L / 2 + v[1] * sy * W / 2)
                   for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        self.orchard_box = (c, u, L / 2, W / 2)
        self.areas.append({"id": "coop_orchard", "kind": "orchard",
                           "polygon": [[int(round(q[0] * CM)), int(round(q[1] * CM))] for q in corners]})
        yaw = math.degrees(math.atan2(u[1], u[0]))
        for i in range(13):
            for j in range(10):
                w = rnd("orchard", i, j)
                p = (c[0] + u[0] * (i - 6) * 7.0 + v[0] * (j - 4.5) * 7.0,
                     c[1] + u[1] * (i - 6) * 7.0 + v[1] * (j - 4.5) * 7.0)
                self.place("orchard", "orchard_apple", p, yaw + 20 * (w[0] - 0.5), 0.85 + 0.3 * w[1])

    def riverbank(self):
        rc = [tuple(q) for q in self.plan["river"]["centre"]]
        pts = tm.resample(rc, 2.5)
        fr = tm.frames(pts)
        for k, (p, (t, left)) in enumerate(zip(pts, fr)):
            ln = math.hypot(left[0], left[1])
            n = (left[0] / ln, left[1] / ln)
            for side in (-1, 1):
                u = rnd("riverbank", k, side)
                d, hw = self.t.river_dist(p)
                surf = self.t.river_surface(p)
                # reeds: first ground just above the water, out from the centre line
                if k % 2 == 0 and u[0] < 0.8:
                    off = hw - 2.0
                    while off < hw + BANK:
                        q = (p[0] + n[0] * side * off, p[1] + n[1] * side * off)
                        if self.t.height(q) > surf + 0.15:
                            break
                        off += 0.25
                    off += 0.3 + 1.2 * u[1]
                    q = (p[0] + n[0] * side * off, p[1] + n[1] * side * off)
                    if self.t.height(q) < surf + 1.2:
                        self.place("riverbank", "reeds", q, u[2] * 360.0, 0.7 + 0.6 * u[3], bank=0.0, margin=0.2)
                # willows on the carved bank, every ~15 m
                if k % 5 == 2 and u[4] < 0.8:
                    off = hw + 4.0 + 9.0 * u[5]
                    q = (p[0] + n[0] * side * off, p[1] + n[1] * side * off)
                    if self.t.height(q) > surf + 0.8:
                        self.place("riverbank", "willow", q, u[2] * 360.0, 0.8 + 0.4 * u[3], bank=0.0)

    def south_fields(self):
        sf = self.plan["terrain"]["southFields"]
        x0, y0, x1, y1 = self.bounds
        cw, ch = 80.0, 60.0
        fy1 = sf["fromY"] - 40.0               # fields start where the land has levelled out
        fy0 = y0 + 150.0                       # the valley woods hold the plan's south edge
        fx0 = self.plan["terrain"]["bluff"]["toeX"]
        fx1 = x1 - 150.0
        nx, ny = int((fx1 - fx0) // cw), int((fy1 - fy0) // ch)
        oc, ou, ohu, ohv = self.orchard_box
        kept = {}
        for j in range(ny):
            for i in range(nx):
                ax, ay = fx0 + i * cw, fy0 + j * ch
                ok = True
                for sx in range(9):
                    for sy in range(7):
                        q = (ax + cw * sx / 8.0, ay + ch * sy / 6.0)
                        if self.blocked(q, margin=2.0) or in_obox(q, oc, ou, ohu, ohv, 6.0):
                            ok = False
                            break
                    if not ok:
                        break
                if ok:
                    kept[(i, j)] = (ax, ay)
        n = 0
        for j in range(ny):
            for i in range(nx):
                if (i, j) not in kept:
                    continue
                ax, ay = kept[(i, j)]
                kind = "meadow" if rnd("field", i, j)[0] < 0.22 else "field"
                poly = [(ax + 4, ay + 4), (ax + cw - 4, ay + 4), (ax + cw - 4, ay + ch - 4), (ax + 4, ay + ch - 4)]
                n += 1
                self.areas.append({"id": "south_%s_%02d_%02d" % (kind, i, j), "kind": kind,
                                   "polygon": [[int(round(q[0] * CM)), int(round(q[1] * CM))] for q in poly]})
        # hedgerows on the cell lines round the kept fields (each line once)
        lines = []
        for j in range(ny + 1):
            for i in range(nx + 1):
                if (i, j) in kept or (i, j - 1) in kept:      # the line along the cell's south edge
                    if i < nx:
                        lines.append(("h", i, j, (fx0 + i * cw, fy0 + j * ch), (fx0 + (i + 1) * cw, fy0 + j * ch)))
                if (i, j) in kept or (i - 1, j) in kept:      # the line along its west edge
                    if j < ny:
                        lines.append(("v", i, j, (fx0 + i * cw, fy0 + j * ch), (fx0 + i * cw, fy0 + (j + 1) * ch)))
        table = [(3, "oak"), (2, "maple"), (5, "shrub")]
        for tag, i, j, a, b in lines:
            L = math.hypot(b[0] - a[0], b[1] - a[1])
            m = int(L // 10.0)
            for k in range(m):
                u = rnd("hedge", tag, i, j, k)
                if u[0] < 0.2:
                    continue  # gaps and gates
                f = (k + 0.5 + 0.4 * (u[1] - 0.5)) / m
                p = (a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f)
                off = 1.2 * (u[2] - 0.5)
                p = (p[0] + off, p[1]) if tag == "v" else (p[0], p[1] + off)
                self.place("south_fields", pick(u[3], table), p, u[4] * 360.0, 0.8 + 0.4 * u[5])
        self.field_count = n

    def bluff_woods(self):
        x0, y0, x1, y1 = self.bounds
        toe = self.plan["terrain"]["bluff"]["toeX"]
        species = [(35, "oak"), (25, "maple"), (25, "pine"), (15, "birch")]
        self.scatter("bluff_woods", (x0, y0, toe, y1), 27.0, lambda p: p[0] < toe, species, shrubs=0.25)

    def valley_woods(self):
        x0, y0, x1, y1 = self.bounds
        toe = self.plan["terrain"]["bluff"]["toeX"]
        es = self.plan["terrain"]["eastSlope"]
        upper = es["startX"] + 0.85 * (es["maxZ"] - self.plan["terrain"]["downtownZ"]) / es["rise"]  # near the top
        fields_top = self.plan["terrain"]["southFields"]["fromY"]
        edge = 150.0

        def inside(p):
            if p[0] < toe:
                return False
            if p[1] > y1 - edge or p[1] < y0 + edge or p[0] > x1 - edge:
                return True
            return p[0] > upper and p[1] > fields_top
        species = [(15, "oak"), (30, "maple"), (35, "pine"), (20, "birch")]
        self.scatter("valley_woods", (toe, y0, x1, y1), 23.0, inside, species, shrubs=0.2)

    def run(self):
        self.founders_green()
        self.street_trees()
        self.orchard()
        self.riverbank()
        self.south_fields()
        self.bluff_woods()
        self.valley_woods()
        return self

    # ------------------------------------------------------------------ output
    def doc(self):
        return {
            "schema": 1,
            "credit": "A game by Apoth/TP",
            "_doc": "Generated by SourceArt/Town/Tools/wild.py from town_plan.json, lots, roads and landmarks.json; do not edit. "
                    "instances: [type, x_cm, y_cm, z_cm, yaw_deg, scale, zone], UE axes (+X east, +Y north, Z 0 = Wren "
                    "Street), z on the terrain (street trees: on the sidewalk's top), yaw turns local +X. types: height_cm and crown radius_cm at scale 1, "
                    "crownBase (fraction of the height where the crown starts) and spacing_cm (two trunks keep the "
                    "mean of their spacings apart). areas: field, orchard and meadow polygons (cm) for the PCG wild graph.",
            "planHash": tg.plan_hash(),
            "types": {k: {"height_cm": int(v[0] * CM), "radius_cm": int(v[1] * CM), "crownBase": v[2],
                          "spacing_cm": int(v[4] * CM), "note": v[6]} for k, v in TYPES.items()},
            "instances": self.instances,
            "areas": self.areas,
        }

    def meshes(self):
        out = {z: tm.Mesh(mesh_name(z)) for z in ZONES}
        for kind, x, y, z, yaw, scale, zone in self.instances:
            if zone in RUNTIME_ZONES:
                continue  # Slice's town director plants the kit street trees (TWN-16)
            tree(out[zone], kind, (x / CM, y / CM), z / CM, yaw, scale)
        return out


def tree(m, kind, c, z, yaw, s):
    h, r, base, tw, _, shape, _ = TYPES[kind]
    h, r, tw = h * s, r * s, tw * s
    zc = z + h * base
    if shape == "box":
        if tw > 0:
            trunk(m, c, tw, z - 0.3, zc + 0.3, yaw)
        sides(m, "Shrub" if kind == "shrub" else "Leaves", c, (2 * r, 2 * r), zc if tw > 0 else z - 0.2, z + h, yaw, top=True)
        return
    if shape == "reeds":
        sides(m, "Reeds", c, (2 * r, 0.6 * r), z - 0.3, z + h, yaw, top=True)
        sides(m, "Reeds", c, (0.6 * r, 2 * r), z - 0.3, z + h * 0.8, yaw + 30, top=True)
        return
    trunk(m, c, tw, z - 0.3, zc + 0.5, yaw)
    if shape == "pine":
        ring = prism(m, "Needles", c, r, 6, zc, zc + 0.4)
        cap(m, "Needles", c, ring, zc + 0.4, z + h)
    elif shape == "willow":
        ring = prism(m, "Leaves", c, r, 6, zc, z + h * 0.8)
        cap(m, "Leaves", c, ring, z + h * 0.8, z + h)
    else:
        ring = prism(m, "Leaves", c, r, 6, zc, zc + (z + h - zc) * 0.6)
        cap(m, "Leaves", c, ring, zc + (z + h - zc) * 0.6, z + h)


def cap(m, slot, c, ring, z0, z1):
    """A cone from a prism's top ring to its apex: one triangle a side (districts.cone makes two,
    one of them degenerate, which the budget would count)."""
    m.fan(slot, (c[0], c[1], z1), [(q[0], q[1], z0) for q in ring])


def trunk(m, c, w, z0, z1, yaw):
    sides(m, "Bark", c, (w, w), z0, z1, yaw, top=False)


def sides(m, slot, c, size, z0, z1, yaw, top):
    """An upright box's four sides (and its top): no bottom, nobody sees it."""
    a = math.radians(yaw)
    ux, uy = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
    hx, hy = size[0] / 2.0, size[1] / 2.0

    def at(sx, sy, z):
        return (c[0] + ux[0] * sx * hx + uy[0] * sy * hy, c[1] + ux[1] * sx * hx + uy[1] * sy * hy, z)

    for sa, sb, n in (((-1, -1), (1, -1), (0, -1)), ((1, -1), (1, 1), (1, 0)),
                      ((1, 1), (-1, 1), (0, 1)), ((-1, 1), (-1, -1), (-1, 0))):
        hint = (ux[0] * n[0] + uy[0] * n[1], ux[1] * n[0] + uy[1] * n[1], 0.0)
        m.strip(slot, [[at(sa[0], sa[1], z0), at(sa[0], sa[1], z1)], [at(sb[0], sb[1], z0), at(sb[0], sb[1], z1)]],
                [[(0, z0), (0, z1)], [(1, z0), (1, z1)]], hint)
    if top:
        t = [at(-1, -1, z1), at(1, -1, z1), at(1, 1, z1), at(-1, 1, z1)]
        m.strip(slot, [[t[0], t[3]], [t[1], t[2]]], [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], (0.0, 0.0, 1.0))


def dumps(doc):
    """Indented JSON, one instance (and one area) per line."""
    inst, areas = doc["instances"], doc["areas"]
    doc["instances"], doc["areas"] = "@INST@", "@AREAS@"
    text = json.dumps(doc, indent=1, ensure_ascii=False) + "\n"
    doc["instances"], doc["areas"] = inst, areas
    rows = ",\n  ".join(json.dumps(i, separators=(",", ":")) for i in inst)
    arows = ",\n  ".join(json.dumps(a, separators=(",", ":")) for a in areas)
    return text.replace('"@INST@"', "[\n  " + rows + "\n ]").replace('"@AREAS@"', "[\n  " + arows + "\n ]")


def build(gen=None):
    return Wild(gen or tg.generate()).run()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(tg.ROOT, "SourceArt", "Town", "Generated"))
    ap.add_argument("--check", action="store_true", help="fail if Data/Town/wild.json would change")
    ap.add_argument("--data-only", action="store_true", help="write wild.json, skip the .glb files")
    ap.add_argument("--meshes-only", action="store_true", help="write the .glb files, leave Data/Town alone")
    args = ap.parse_args(argv)
    w = build()
    text = dumps(w.doc())
    counts = {}
    for i in w.instances:
        counts[i[6]] = counts.get(i[6], 0) + 1
    summary = ", ".join("%s %d" % (z, counts.get(z, 0)) for z in ZONES)
    if args.check:
        old = None
        if os.path.exists(DATA_OUT):
            with open(DATA_OUT, encoding="utf-8") as f:
                old = f.read().replace("\r\n", "\n")
        if old != text:
            print("Data/Town/wild.json is stale: run SourceArt/Town/Tools/wild.py", file=sys.stderr)
            return 1
        print("wild.json current: %d instances (%s)" % (len(w.instances), summary))
        return 0
    if not args.meshes_only:
        with open(DATA_OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print("%s: %d instances (%s), %d areas, %d bytes" % (DATA_OUT, len(w.instances), summary, len(w.areas), len(text)))
    if args.data_only:
        return 0
    os.makedirs(args.out, exist_ok=True)
    for zone, mesh in w.meshes().items():
        if not mesh.triangle_count():
            continue  # nothing there: no empty asset to import
        path = os.path.join(args.out, mesh.name + ".glb")
        tm.write_glb(mesh, path, {"planHash": tg.plan_hash(), "zone": zone})
        print("%s: %d triangles" % (path, mesh.triangle_count()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
