#!/usr/bin/env python3
"""Marrow Falls town generator (Town studio, cards TWN-01..03).

Reads the hand-authored skeleton Data/Town/town_plan.json plus the sim's
Config/defaults.json and writes, deterministically:

  Data/Town/lots.json    every parcel: address, kind, building transform, parcel box, district
  Data/Town/roads.json   street graph: nodes (junctions, controls), edges (class, width, speed)
  Data/Town/levels.json  district id -> Level Instance path, camera anchors

Optional outputs (not committed; see --help):
  --heightmap PATH.r16   UE Landscape heightfield, 2017x2017, 100 cm per vertex
  --png PATH.png         top-down plan render
  --svg PATH.svg         vector plan (the preview page embeds this)

Plan units are metres; every generated position is UE centimetres.
Axes: +X east, +Y north, +Z up, Wren Street's centre line at the origin.
No randomness: the same plan and config always give byte-identical output.
"""
import argparse
import json
import math
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
PLAN = os.path.join(ROOT, "Data", "Town", "town_plan.json")
CONFIG = os.path.join(ROOT, "Config", "defaults.json")
KIT = os.path.join(ROOT, "Data", "World", "kit.json")
NARRATIVE = os.path.join(ROOT, "Data", "Narrative", "town.json")
OUT_DIR = os.path.join(ROOT, "Data", "Town")

CM = 100.0
EPS = 1e-9


# --------------------------------------------------------------------------- geometry

def sub(a, b): return (a[0] - b[0], a[1] - b[1])
def add(a, b): return (a[0] + b[0], a[1] + b[1])
def mul(a, s): return (a[0] * s, a[1] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1]
def length(a): return math.hypot(a[0], a[1])


def norm(a):
    l = length(a)
    return (a[0] / l, a[1] / l) if l > EPS else (0.0, 0.0)


def right_of(t):
    """Right-hand normal of a travel direction in +X east / +Y north."""
    return (t[1], -t[0])


class Box:
    """Oriented rectangle: centre, unit axis u (half-extent hu), axis v (hv)."""
    __slots__ = ("c", "u", "hu", "hv", "tag")

    def __init__(self, c, u, hu, hv, tag=None):
        self.c, self.u, self.hu, self.hv, self.tag = c, norm(u), hu, hv, tag

    @property
    def v(self):
        return (-self.u[1], self.u[0])

    def corners(self):
        u, v = mul(self.u, self.hu), mul(self.v, self.hv)
        c = self.c
        return [add(add(c, u), v), add(sub(c, u), v), sub(sub(c, u), v), sub(add(c, u), v)]

    def radius(self):
        return math.hypot(self.hu, self.hv)

    def overlaps(self, o, margin=0.0):
        if length(sub(self.c, o.c)) > self.radius() + o.radius() + margin:
            return False
        d = sub(o.c, self.c)
        for axis in (self.u, self.v, o.u, o.v):
            ra = abs(dot(self.u, axis)) * self.hu + abs(dot(self.v, axis)) * self.hv
            rb = abs(dot(o.u, axis)) * o.hu + abs(dot(o.v, axis)) * o.hv
            if abs(dot(d, axis)) > ra + rb + margin:
                return False
        return True

    def contains_point(self, p):
        d = sub(p, self.c)
        return abs(dot(d, self.u)) <= self.hu + EPS and abs(dot(d, self.v)) <= self.hv + EPS


def seg_box(a, b, half_width, tag=None, extend=0.0):
    t = norm(sub(b, a))
    a2, b2 = sub(a, mul(t, extend)), add(b, mul(t, extend))
    return Box(mul(add(a2, b2), 0.5), t, length(sub(b2, a2)) * 0.5, half_width, tag)


def seg_intersect(p, p2, q, q2):
    r, s = sub(p2, p), sub(q2, q)
    den = r[0] * s[1] - r[1] * s[0]
    if abs(den) < EPS:
        return None
    qp = sub(q, p)
    t = (qp[0] * s[1] - qp[1] * s[0]) / den
    u = (qp[0] * r[1] - qp[1] * r[0]) / den
    if -1e-6 <= t <= 1 + 1e-6 and -1e-6 <= u <= 1 + 1e-6:
        return add(p, mul(r, t)), t, u
    return None


def point_in_poly(p, poly):
    inside = False
    n = len(poly)
    for i in range(n):
        a, b = poly[i], poly[(i + 1) % n]
        if (a[1] > p[1]) != (b[1] > p[1]):
            x = a[0] + (p[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1])
            if p[0] < x:
                inside = not inside
    return inside


def polyline_length(pts):
    return sum(length(sub(pts[i + 1], pts[i])) for i in range(len(pts) - 1))


def point_at(pts, s):
    """Position and unit tangent at arc length s along a polyline."""
    for i in range(len(pts) - 1):
        a, b = pts[i], pts[i + 1]
        l = length(sub(b, a))
        if s <= l or i == len(pts) - 2:
            t = norm(sub(b, a))
            return add(a, mul(t, min(max(s, 0.0), l))), t, i
        s -= l
    raise ValueError("empty polyline")


def smoothstep(e0, e1, x):
    if e0 == e1:
        return 1.0 if x >= e1 else 0.0
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3 - 2 * t)


def r2(x):
    """Round for output so files are stable and small."""
    v = round(x, 1)
    return 0.0 if v == 0 else v


# --------------------------------------------------------------------------- terrain

class Terrain:
    def __init__(self, plan):
        self.t = plan["terrain"]
        self.river = plan["river"]
        self.water = plan.get("water", [])
        rc = self.river["centre"]
        self.river_segs = [(tuple(rc[i]), tuple(rc[i + 1]), self.river["width"][i], self.river["width"][i + 1])
                           for i in range(len(rc) - 1)]
        # Datum: Z = 0 on Wren Street's centre line, where Slice's hand-built street sits.
        self.datum = 0.0
        self.datum_ready = False
        self.datum = self.raw_ground((0.0, 0.0))
        self.datum_ready = True
        # Lakes on a slope get a flat floor: depthM under the lowest point of the rim.
        self.water_floor = {}
        for w in self.water:
            cx, cy = w["centre"]
            rx, ry = w["radius"]
            rim = [self.ground((cx + rx * math.cos(2 * math.pi * i / 96), cy + ry * math.sin(2 * math.pi * i / 96)))
                   for i in range(96)]
            self.water_floor[w["id"]] = min(rim) - w["depthM"]
        # The Falls stair's trench (TWN-08): from the ledge behind the curtain, east up the bank.
        self.stair = None
        f = self.river["falls"]
        if "stair" in f:
            crest = f["crest"][0][1]
            cx = (f["crest"][0][0] + f["crest"][1][0]) / 2.0
            _, hw = self.river_dist((cx, crest))
            pool = self.river_surface((cx, crest - 10))
            b0, b1 = f["stair"]["band"]
            self.stair = (cx + hw + 2.0, crest + b0, crest + b1, pool + 0.9, f["stair"]["grade"])
            # the floor of the cave behind the curtain stays under the ledge, bank to bank
            self.cave = (cx - hw - 2.0, cx + hw + 2.0, crest + b0, crest + f.get("caveDepthM", 5.0) - 1.5, pool + 0.6)
        # Graded pads (sports fields): level at the ground height of a named point.
        self.grading = []
        for g in self.t.get("grading", []):
            self.grading.append((tuple(g["rect"]), self.ground(tuple(g["zAt"])), g.get("blend", 8.0)))

    def river_dist(self, p):
        """Distance to the river centre line and the local half width."""
        best = (1e18, 20.0)
        for a, b, wa, wb in self.river_segs:
            ab = sub(b, a)
            l2 = dot(ab, ab)
            t = 0.0 if l2 < EPS else min(max(dot(sub(p, a), ab) / l2, 0.0), 1.0)
            d = length(sub(p, add(a, mul(ab, t))))
            if d < best[0]:
                best = (d, (wa + (wb - wa) * t) * 0.5)
        return best

    def ground(self, p):
        """Ground height in metres above Wren Street, ignoring the river cut."""
        z = self.raw_ground(p) - self.datum
        bb = self.t["aboveFallsRise"].get("bankBoost")
        if bb and self.datum_ready:
            # above the crest, the banks within `near` m of the water stand at least `above` m
            # over the upper river, fading out by `far`
            crest = self.river["falls"]["crest"][0][1]
            if p[1] > crest - 3.0:
                d, hw = self.river_dist(p)
                w = smoothstep(hw + bb["far"], hw + bb["near"], d) * smoothstep(crest - 3.0, crest, p[1])
                if w > 0:
                    need = self.river_surface((p[0], crest + 20.0)) + bb["above"]
                    z += max(0.0, need - z) * w
        return z

    def raw_ground(self, p):
        t = self.t
        x, y = p
        # Flats rise gently to downtown, then the East Slope climbs.
        fx = t.get("flatsX", [-400, -100])
        z = t["flatsZ"] + (t["downtownZ"] - t["flatsZ"]) * smoothstep(fx[0], fx[1], x)
        es = t["eastSlope"]
        if x > es["startX"]:
            z = min(t["downtownZ"] + (x - es["startX"]) * es["rise"], es["maxZ"])
        b = t["bluff"]
        z += (b["topZ"] - t["flatsZ"]) * smoothstep(b["toeX"], b["topX"], x)
        a = t["aboveFallsRise"]
        # the escarpment crosses the valley floor; the bluff top (cemetery, Church Lane) is
        # already above it and stays as it was
        valley = (1.0 - smoothstep(-120, 60, x)) * (1.0 - smoothstep(b["toeX"], b["topX"], x)) if a.get("valleyOnly") \
            else (1.0 - smoothstep(-120, 60, x))
        z += a["dz"] * smoothstep(a["fromY"], a["toY"], y) * valley
        sf = t["southFields"]
        z += (sf["z"] - z) * smoothstep(sf["fromY"], sf["toY"], y) * (1.0 - smoothstep(b["toeX"], b["topX"], x))
        return z

    def graded(self, p, z):
        for (x0, y0, x1, y1), level, blend in self.grading:
            dx = max(x0 - p[0], 0.0, p[0] - x1)
            dy = max(y0 - p[1], 0.0, p[1] - y1)
            d = math.hypot(dx, dy)
            if d < blend:
                z = z + (level - z) * smoothstep(blend, 0.0, d)
        return z

    def height(self, p):
        z = self.graded(p, self.ground(p))
        d, hw = self.river_dist(p)
        water = self.river_surface(p)
        bank = 14.0
        if d < hw + bank:
            # under the water the bed (with the cave under the lip); the banks carve toward
            # the ordinary bed under the water level, so no pit opens beside the lip
            bank_bed = water - self.t["riverBedDepth"]
            bed = self.river_bed(p) + (bank_bed - self.river_bed(p)) * smoothstep(hw - 2.0, hw + 2.0, d)
            k = smoothstep(hw + bank, hw * 0.7, d)
            z = z + (bed - z) * k
        if self.stair:
            x0, y0, y1, z0, grade = self.stair
            if x0 - 0.5 <= p[0] <= x0 + 30.0 and y0 - 0.75 <= p[1] <= y1 + 0.75:
                z = min(z, z0 + grade * (p[0] - x0) - 0.1)
            cx0, cx1, cy0, cy1, cz = self.cave
            if cx0 <= p[0] <= cx1 + 0.5 and cy0 - 0.5 <= p[1] <= cy1 + 0.5:
                z = min(z, cz)
        for w in self.water:
            cx, cy = w["centre"]
            rx, ry = w["radius"]
            q = math.hypot((p[0] - cx) / rx, (p[1] - cy) / ry)
            if q < 1.25:
                z = z + (self.water_floor[w["id"]] - z) * smoothstep(1.25, 0.8, q)
        return z

    def river_surface(self, p):
        """Water level: the pool below the Falls, the upper river above. The curtain is a
        near-vertical drop between curtainY offsets from the crest (see the plan's falls)."""
        a = self.t["aboveFallsRise"]
        f = self.river["falls"]
        crest = f["crest"][0][1]
        lip, foot = f.get("curtainY", [-1.0, -2.2])
        k = min(max((p[1] - (crest + foot)) / (lip - foot), 0.0), 1.0)
        return 0.6 + a["dz"] * k - self.datum

    def river_bed(self, p):
        """River bed. Under the limestone lip it stays at the pool's depth back to the cave
        wall (crest + caveDepthM), then steps up to the upper river's bed."""
        a = self.t["aboveFallsRise"]
        f = self.river["falls"]
        crest = f["crest"][0][1]
        cave = f.get("caveDepthM", 0.0)
        k = smoothstep(crest + cave - 1.0, crest + cave, p[1]) if cave > 0 else smoothstep(crest - 2.2, crest - 1.0, p[1])
        return 0.6 + a["dz"] * k - self.datum - self.t["riverBedDepth"]


# --------------------------------------------------------------------------- generator

class Gen:
    def __init__(self, plan, config, kit, narrative):
        self.plan, self.config, self.kit, self.narr = plan, config, kit, narrative
        self.terrain = Terrain(plan)
        self.classes = plan["roadClasses"]
        self.streets = {s["id"]: s for s in plan["streets"]}
        self.footprints = kit["assembly"]["lot_footprints_cm"]
        self.lots = []          # dicts, output order fixed below
        self.blockers = []      # Box: roads, river, water, sites, lots
        self.warnings = []
        self.narr_names = {s["id"]: s["name"] for s in narrative["streets"]}
        self.park_names = {p["id"]: p["name"] for p in narrative.get("parks", [])}

    # ---- helpers
    def street_name(self, sid):
        """Narrative's name wins (Data/Narrative/town.json); the plan's own name is a fallback."""
        s = self.streets[sid]
        key = s.get("addressAs", sid)
        if key in self.narr_names:
            return self.narr_names[key]
        return s.get("name", sid)

    def park_name(self, pk):
        return self.park_names.get(pk["id"], pk.get("name", pk["id"]))

    def road_half(self, s):
        c = self.classes[s["class"]]
        return c["width"] * 0.5 + c["sidewalk"]

    def district_at(self, p):
        for d in self.plan["districts"]:
            if d["polygon"] and point_in_poly(p, d["polygon"]):
                return d["id"]
        return "outskirts"

    def blocker_of(self, box, margin=0.1, ignore_tags=()):
        for o in self.blockers:
            if o.tag not in ignore_tags and box.overlaps(o, margin):
                return o.tag
        return None

    def free(self, box, margin=0.1, ignore_tags=()):
        b0, b1 = self.plan["bounds"]["min"], self.plan["bounds"]["max"]
        for c in box.corners():
            if not (b0[0] <= c[0] <= b1[0] and b0[1] <= c[1] <= b1[1]):
                return False
        for o in self.blockers:
            if o.tag in ignore_tags:
                continue
            if box.overlaps(o, margin):
                return False
        return True

    # ---- blockers
    def add_static_blockers(self):
        for s in self.plan["streets"]:
            pts = [tuple(p) for p in s["points"]]
            half = self.road_half(s)
            for i in range(len(pts) - 1):
                self.blockers.append(seg_box(pts[i], pts[i + 1], half, tag=("road", s["id"]), extend=half * 0.5))
        for a, b, wa, wb in self.terrain.river_segs:
            self.blockers.append(seg_box(a, b, max(wa, wb) * 0.5 + 6.0, tag=("river",), extend=4.0))
        for w in self.plan.get("water", []):
            self.blockers.append(Box(tuple(w["centre"]), (1, 0), w["radius"][0] + 8, w["radius"][1] + 8, tag=("water", w["id"])))
        for pk in self.plan.get("parks", []):
            xs = [q[0] for q in pk["polygon"]]
            ys = [q[1] for q in pk["polygon"]]
            self.blockers.append(Box(((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2), (1, 0),
                                     (max(xs) - min(xs)) / 2, (max(ys) - min(ys)) / 2, tag=("park", pk["id"])))
        for r in self.plan["reserved"]:
            mn, mx = r["rect"]["min"], r["rect"]["max"]
            self.blockers.append(Box(((mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2), (1, 0),
                                     (mx[0] - mn[0]) / 2, (mx[1] - mn[1]) / 2, tag=("reserved", r["id"])))

    # ---- lots
    def make_lot(self, *, address, street, side, station, p, t, n, frontage, depth, setback, kind,
                 sim, zoning, district=None, wren=False, landmark=None, footprint=None, extra=None):
        """p: point on the street centre line; n: unit normal pointing from the street into the lot."""
        off = self.road_half(self.streets[street]) + 0.2 if street else 0.0
        parcel_c = add(p, mul(n, off + depth * 0.5))
        if footprint is None:
            fp = self.footprints.get(kind, self.footprints["House"])
            footprint = (fp[0] / CM, fp[1] / CM)
        fx, fy = footprint
        bld_c = add(p, mul(n, off + setback + fy * 0.5))
        # Yaw so local -Y (the front door) faces the street: (sin yaw, -cos yaw) == -n.
        yaw = math.degrees(math.atan2(-n[0], n[1]))
        yaw = (yaw + 360.0) % 360.0
        zs = [self.terrain.height(c) for c in Box(parcel_c, t, frontage / 2, depth / 2).corners()]
        lot = {
            "address": address,
            "kind": kind,
            "sim": sim,
            "zoning": zoning,
            "street": street,
            "side": side,
            "station": r2(station * CM),
            "district": district or self.district_at(bld_c),
            "transform": {
                "location": [r2(bld_c[0] * CM), r2(bld_c[1] * CM), r2(self.terrain.height(bld_c) * CM)],
                "yaw": r2(yaw),
            },
            "footprint": [r2(fx * CM), r2(fy * CM)],
            "parcel": {
                "centre": [r2(parcel_c[0] * CM), r2(parcel_c[1] * CM)],
                "size": [r2(frontage * CM), r2(depth * CM)],
                "slope": r2((max(zs) - min(zs)) * CM),
            },
        }
        if wren:
            lot["wren_street"] = True
        if landmark:
            lot["landmark"] = landmark
        if extra:
            lot.update(extra)
        return lot, Box(parcel_c, t, frontage * 0.5, depth * 0.5, tag=("lot", address))

    def place_landmarks(self):
        sites = []
        for lm in self.plan["landmarks"]:
            if lm.get("bridgeOf"):
                s = self.streets[lm["bridgeOf"]]
                i0, i1 = s["bridgeSpan"]
                a, b = tuple(s["points"][i0]), tuple(s["points"][i1])
                sites.append({"id": lm["id"], "kind": "bridge", "box": seg_box(a, b, self.road_half(s) + 1, extend=6)})
                continue
            frontage, depth = lm.get("site", [20, 20])
            street = lm.get("street")
            kind = lm.get("kind", "Landmark")
            if lm.get("point") and not lm.get("side"):
                c = tuple(lm["point"])
                t, n = (1.0, 0.0), (0.0, 1.0)
                if street:  # face the nearest point of that street
                    q, tq = self.nearest_on_street(street, c)
                    n = norm(sub(c, q))
                    t = (n[1], -n[0])
                box = Box(c, t, frontage / 2, depth / 2, tag=("site", lm["id"]))
                ign = self.wren_ignore(lm) + [("water", lm["id"])]
                if not self.free(box, ignore_tags=ign):
                    self.warnings.append("landmark %s overlaps %s" % (lm["id"], self.blocker_of(box, ignore_tags=ign)))
                sites.append({"id": lm["id"], "kind": "site", "box": box, "district": self.district_at(c)})
                self.blockers.append(box)
                continue
            s = self.streets[street]
            pts = [tuple(p) for p in s["points"]]
            if lm.get("end") or lm.get("start"):
                if lm.get("end"):
                    end, before = pts[-1], pts[-2]
                    station, side = polyline_length(pts), "end"
                else:
                    end, before = pts[0], pts[1]
                    station, side = 0.0, "start"
                n = norm(sub(end, before))
                p = end
                t = (-n[1], n[0])
            else:
                station = lm["at"]
                p, t, _ = point_at(pts, station)
                r = right_of(t)
                side = lm["side"]
                n = r if side == "right" else mul(r, -1)
            setback = lm.get("setback", 1.0 if lm.get("wren") else 3.0)
            fp = None
            if lm.get("sim"):
                k = self.footprints[kind]
                fp = (k[0] / CM, k[1] / CM)
            if lm.get("end") or lm.get("start"):
                off = 2.0  # sites at a street's end start just past the pavement
                parcel_c = add(p, mul(n, off + depth * 0.5))
                box = Box(parcel_c, t, frontage / 2, depth / 2, tag=("site", lm["id"]))
                if lm.get("sim"):
                    bld_c = add(p, mul(n, off + setback + fp[1] * 0.5))
                    yaw = (math.degrees(math.atan2(-n[0], n[1])) + 360.0) % 360.0
                    lot = self.lot_record(lm, kind, street, side, station, bld_c, yaw, fp, parcel_c, frontage, depth, t)
                    self.lots.append(lot)
                own_road = [b.tag for b in self.blockers if b.tag == ("road", street)]
                if not self.free(box, ignore_tags=self.wren_ignore(lm) + own_road):
                    self.warnings.append("landmark %s overlaps %s" % (
                        lm["id"], self.blocker_of(box, ignore_tags=self.wren_ignore(lm) + own_road)))
                sites.append({"id": lm["id"], "kind": "site", "box": box, "district": self.district_at(parcel_c)})
                self.blockers.append(box)
                continue
            if lm.get("sim"):
                lot, box = self.make_lot(address=lm["sim"], street=street, side=side, station=station, p=p, t=t, n=n,
                                         frontage=frontage, depth=depth, setback=setback, kind=kind, sim=True,
                                         zoning="civic" if kind != "Workplace" else "work",
                                         wren=bool(lm.get("wren")), landmark=lm["id"], footprint=fp)
                box.tag = ("site", lm["id"])
                if not self.free(box, ignore_tags=self.wren_ignore(lm)):
                    self.warnings.append("landmark %s overlaps %s" % (lm["id"], self.blocker_of(box, ignore_tags=self.wren_ignore(lm))))
                self.lots.append(lot)
            else:
                off = self.road_half(s) + 0.2
                box = Box(add(p, mul(n, off + depth * 0.5)), t, frontage / 2, depth / 2, tag=("site", lm["id"]))
                if not self.free(box, ignore_tags=self.wren_ignore(lm)):
                    self.warnings.append("landmark %s overlaps %s" % (lm["id"], self.blocker_of(box, ignore_tags=self.wren_ignore(lm))))
            sites.append({"id": lm["id"], "kind": "site", "box": box, "district": self.district_at(box.c)})
            self.blockers.append(box)
        self.sites = sites

    def wren_ignore(self, lm):
        tags = [("reserved", "wren_street_set")] if lm.get("wren") else []
        if lm.get("overWater"):
            tags.append(("river",))
        return tags

    def lot_record(self, lm, kind, street, side, station, bld_c, yaw, fp, parcel_c, frontage, depth, t):
        zs = [self.terrain.height(c) for c in Box(parcel_c, t, frontage / 2, depth / 2).corners()]
        return {
            "address": lm["sim"], "kind": kind, "sim": True,
            "zoning": "civic" if kind != "Workplace" else "work",
            "street": street, "side": side, "station": r2(station * CM),
            "district": self.district_at(bld_c),
            "transform": {"location": [r2(bld_c[0] * CM), r2(bld_c[1] * CM), r2(self.terrain.height(bld_c) * CM)],
                          "yaw": r2(yaw)},
            "footprint": [r2(fp[0] * CM), r2(fp[1] * CM)],
            "parcel": {"centre": [r2(parcel_c[0] * CM), r2(parcel_c[1] * CM)],
                       "size": [r2(frontage * CM), r2(depth * CM)], "slope": r2((max(zs) - min(zs)) * CM)},
            "landmark": lm["id"],
        }

    def nearest_on_street(self, sid, c):
        pts = [tuple(p) for p in self.streets[sid]["points"]]
        best = None
        for i in range(len(pts) - 1):
            a, b = pts[i], pts[i + 1]
            ab = sub(b, a)
            tt = min(max(dot(sub(c, a), ab) / dot(ab, ab), 0.0), 1.0)
            q = add(a, mul(ab, tt))
            d = length(sub(c, q))
            if best is None or d < best[0]:
                best = (d, q, norm(ab))
        return best[1], best[2]

    def candidates(self, sid, side):
        """Parcels that fit along one side of a street, in station order."""
        s = self.streets[sid]
        style = self.plan["parcelStyles"][s["parcel"]]
        pts = [tuple(p) for p in s["points"]]
        out = []
        base = 0.0
        stf = s.get("storefronts")
        for i in range(len(pts) - 1):
            a, b = pts[i], pts[i + 1]
            seg = length(sub(b, a))
            t = norm(sub(b, a))
            r = right_of(t)
            n = r if side == "right" else mul(r, -1)
            st = 0.0
            while True:
                # shops downtown are narrower and sit on the pavement
                p_try = add(a, mul(t, st))
                shop = bool(stf) and stf["from"] <= p_try[1] <= stf["to"]
                sty = self.plan["parcelStyles"]["downtown_shop"] if shop else style
                f, dpt = sty["frontage"], sty["depth"]
                if st + f > seg:
                    break
                if base + st < s.get("lotsFrom", 0.0):  # e.g. Mill Road's climb up the escarpment
                    st = s["lotsFrom"] - base
                    continue
                c = add(a, mul(t, st + f * 0.5))
                kind = "House" if sty["zoning"] == "house" else "Shop"
                lot, box = self.make_lot(address=None, street=sid, side=side, station=base + st + f * 0.5, p=c, t=t, n=n,
                                         frontage=f, depth=dpt, setback=sty["setback"], kind=kind,
                                         sim=False, zoning=sty["zoning"],
                                         footprint=None if kind == "House" else (f - 1.0, min(dpt - 2.0, 18.0)))
                if self.free(box):
                    out.append((lot, box))
                    self.blockers.append(box)
                    st += f + 0.6
                else:
                    st += 2.0
            base += seg
        return out

    def place_streets(self):
        sc = self.plan["simContract"]
        town = self.config["town"]
        houses, max_houses = town["houses"], town["maxHouses"]
        order = list(sc["foundingStreets"]) + [s["id"] for s in self.plan["streets"]
                                               if s.get("parcel") and s["id"] not in sc["foundingStreets"]]
        even = "right" if sc["evenSide"] == "right" else "left"
        groups = {}
        # Even sides first for every street (they carry the sim's houses), then odd sides.
        for parity in ("even", "odd"):
            for sid in order:
                s = self.streets[sid]
                key = s.get("addressAs", sid)
                ev = s.get("evenSide", even)
                side = ev if parity == "even" else ("left" if ev == "right" else "right")
                groups.setdefault((key, parity), []).extend(self.candidates(sid, side))
        self.street_lots = {}
        for (key, parity), items in groups.items():
            name = self.narr_names.get(key, key)
            houses_only = [(l, b) for l, b in items if l["zoning"] == "house"]
            shops = [(l, b) for l, b in items if l["zoning"] == "shop"]
            start = sc["numberStart"]
            if key == sc["growthStreet"]:
                start += sc["numberStep"] * houses  # the sim numbers New Road by its count of houses
            if parity == "odd":
                start -= 1
            for k, (lot, box) in enumerate(houses_only):
                num = start + 2 * k
                lot["address"] = "%d %s" % (num, name)
                box.tag = ("lot", lot["address"])
            for k, (lot, box) in enumerate(shops):
                num = 100 + 2 * k + (1 if parity == "odd" else 0)
                lot["address"] = "%d %s" % (num, name)
                lot["kind"] = "Shop"
                box.tag = ("lot", lot["address"])
            for l, _ in items:
                l["parity"] = parity
            self.street_lots[(key, parity)] = [l for l, _ in houses_only]
            self.lots.extend(l for l, _ in items)

        # Which lots are the sim's houses. The sim reads these from lots.json (SIM-14); the names
        # keep the ones it used before (and its built-in fallback).
        sim_names = self.sim_house_names(houses, max_houses)
        by_addr = {l["address"]: l for l in self.lots}
        self.missing = []
        for nm, founding in sim_names:
            l = by_addr.get(nm)
            if l is None:
                self.missing.append(nm)
                continue
            l["sim"] = True
            l["simPhase"] = "founding" if founding else "growth"
        # Keep the town compact: a street's house parcels stop one parcel past its last sim house,
        # on both sides. Beyond that the road runs on through fields and woods (PCG scatter).
        reach = {}
        for l in self.lots:
            if l["zoning"] == "house" and l["sim"]:
                reach[l["street"]] = max(reach.get(l["street"], -1.0), l["station"])
        keep = []
        for l in self.lots:
            if l["zoning"] == "house" and not l["sim"]:
                if l["street"] not in reach or l["station"] > reach[l["street"]] + l["parcel"]["size"][0] * 1.05:
                    continue
                l["reserve"] = True
            keep.append(l)
        dropped = {l["address"] for l in self.lots} - {l["address"] for l in keep}
        self.blockers = [b for b in self.blockers if not (b.tag and b.tag[0] == "lot" and b.tag[1] in dropped)]
        self.lots = keep

    def sim_house_names(self, houses, max_houses):
        sc = self.plan["simContract"]
        names = []
        streets = sc["foundingStreets"]
        for i in range(houses):
            names.append(("%d %s" % (2 + 2 * (i // len(streets)), self.narr_names[streets[i % len(streets)]]), True))
        for h in range(houses, max_houses):
            names.append(("%d %s" % (2 + 2 * h, self.narr_names[sc["growthStreet"]]), False))
        return names

    def place_wren_fill(self):
        """Wren Street frontage left over after its landmarks: apartments over shops (Slice dresses them)."""
        s = self.streets["wren_street"]
        pts = [tuple(p) for p in s["points"]]
        a, b = pts[0], pts[1]
        t = norm(sub(b, a))
        num = {"left": 2, "right": 1}
        for side in ("left", "right"):
            r = right_of(t)
            n = r if side == "right" else mul(r, -1)
            st = 7.0
            while st + 13 <= length(sub(b, a)) - 7.0:
                c = add(a, mul(t, st + 6.5))
                lot, box = self.make_lot(address="%d Wren Street" % num[side], street="wren_street", side=side,
                                         station=st + 6.5, p=c, t=t, n=n, frontage=13, depth=17, setback=0,
                                         kind="Shop", sim=False, zoning="shop", wren=True, footprint=(12.0, 14.0))
                if self.free(box, ignore_tags=[("reserved", "wren_street_set")]):
                    self.lots.append(lot)
                    self.blockers.append(box)
                    num[side] += 2
                    st += 13.6
                else:
                    st += 1.0

    # ---- roads
    def build_roads(self):
        streets = self.plan["streets"]
        cuts = {s["id"]: [] for s in streets}  # (segment index, t, point)
        ids = [s["id"] for s in streets]
        for i, sa in enumerate(streets):
            pa = [tuple(p) for p in sa["points"]]
            for sb in streets[i + 1:]:
                pb = [tuple(p) for p in sb["points"]]
                for ia in range(len(pa) - 1):
                    for ib in range(len(pb) - 1):
                        hit = seg_intersect(pa[ia], pa[ia + 1], pb[ib], pb[ib + 1])
                        if hit:
                            pt, ta, tb = hit
                            cuts[sa["id"]].append((ia + ta, pt))
                            cuts[sb["id"]].append((ib + tb, pt))
        nodes, node_index = [], {}

        def node_for(pt):
            key = (round(pt[0], 0), round(pt[1], 0))
            for k, idx in node_index.items():
                if abs(k[0] - key[0]) <= 1.5 and abs(k[1] - key[1]) <= 1.5:
                    return idx
            idx = len(nodes)
            node_index[key] = idx
            nodes.append({"id": idx, "p": pt, "streets": []})
            return idx

        edges = []
        chains = {}
        for s in streets:
            pts = [tuple(p) for p in s["points"]]
            marks = sorted([(float(i), p) for i, p in enumerate(pts)] + cuts[s["id"]], key=lambda m: m[0])
            chain = []
            for u, p in marks:
                nid = node_for(p)
                if not chain or chain[-1][1] != nid:
                    chain.append((u, nid, nodes[nid]["p"]))
                if s["id"] not in nodes[nid]["streets"]:
                    nodes[nid]["streets"].append(s["id"])
            chains[s["id"]] = chain
        for s in streets:
            chain = chains[s["id"]]
            # keep only junction/end nodes as graph nodes; interior vertices become edge shape points
            junction = lambda nid: len(nodes[nid]["streets"]) > 1
            start = 0
            span = s.get("bridgeSpan")
            for k in range(1, len(chain)):
                if junction(chain[k][1]) or k == len(chain) - 1 or (span and chain[k][0] in (float(span[0]), float(span[1]))):
                    seg = chain[start:k + 1]
                    shape = [c[2] for c in seg]
                    cls = s["class"]
                    if span and seg[0][0] >= span[0] - 1e-6 and seg[-1][0] <= span[1] + 1e-6:
                        cls = "bridge"
                    c = self.classes[cls]
                    edges.append({
                        "id": len(edges), "street": s["id"], "name": self.street_name(s["id"]),
                        "from": seg[0][1], "to": seg[-1][1], "class": cls,
                        "width": r2(c["width"] * CM), "sidewalk": r2(c["sidewalk"] * CM),
                        "lanes": c["lanes"], "speedKph": c["speedKph"],
                        "pedestrianOnly": bool(c.get("pedestrianOnly")),
                        "length": r2(polyline_length(shape) * CM),
                        "shape": [[r2(p[0] * CM), r2(p[1] * CM), r2(self.terrain.height(p) * CM)] for p in shape],
                    })
                    start = k
        used = sorted({e["from"] for e in edges} | {e["to"] for e in edges})
        remap = {old: new for new, old in enumerate(used)}
        for e in edges:
            e["from"], e["to"] = remap[e["from"]], remap[e["to"]]
        out_nodes = []
        for old in used:
            n = nodes[old]
            out_nodes.append({"id": remap[old], "location": [r2(n["p"][0] * CM), r2(n["p"][1] * CM),
                                                             r2(self.terrain.height(n["p"]) * CM)],
                              "streets": sorted(n["streets"])})
        self.apply_controls(out_nodes, edges)
        self.roads = {"nodes": out_nodes, "edges": edges}

    def apply_controls(self, nodes, edges):
        rank = {"arterial": 6, "downtown": 5, "county": 5, "residential": 4, "flats": 3, "hill": 3, "bridge": 2,
                "track": 1, "path": 0}
        named = {}
        for c in self.plan["trafficControls"]:
            m = re.match(r"^(\w+) x (\w+)$", c.get("at", ""))
            if m:
                named[frozenset(m.groups())] = c["kind"]
        matched = set()
        for n in nodes:
            inc = [e for e in edges if (e["from"] == n["id"] or e["to"] == n["id"]) and not e["pedestrianOnly"]]
            n["degree"] = len(inc)
            streets = {e["street"] for e in inc}
            ctrl = None
            for pair, kind in named.items():
                if pair <= streets:
                    ctrl = kind
                    matched.add(pair)
            if ctrl is None and len(inc) >= 3:
                top = max(rank[e["class"]] for e in inc)
                minor = sorted({e["street"] for e in inc if rank[e["class"]] < top})
                ctrl = "stop_minor"
                if minor:
                    n["stopFor"] = minor
                else:
                    ctrl = "stop_all_way"
            if ctrl:
                n["control"] = ctrl
                n["crosswalks"] = ctrl in ("signal", "signal_blinking_yellow", "stop_all_way")
        for pair in named:
            if pair not in matched:
                self.warnings.append("traffic control %s matches no junction" % " x ".join(sorted(pair)))
        for e in edges:
            if e["class"] == "bridge":
                e["control"] = "single_lane_yield"

    # ---- run
    def run(self):
        self.add_static_blockers()
        self.place_landmarks()
        self.place_wren_fill()
        self.place_streets()
        self.build_roads()
        self.lots.sort(key=lambda l: (not l["sim"], l["street"] or "", l["side"], l["station"], l["address"]))
        return self

    def outputs(self):
        credit = self.plan["credit"]
        lots_doc = {
            "schema": "its-history/town/lots@1", "credit": credit,
            "_doc": "GENERATED by SourceArt/Town/Tools/towngen.py from Data/Town/town_plan.json. Do not edit. "
                    "Units cm, +X east, +Y north. transform = building pivot at its ground centre, front door on local -Y "
                    "facing the street, footprint X along the frontage, Y in depth (kit.json lot_footprints_cm). "
                    "address equals the sim's Building::name for sim lots. reserve = a parcel the sim does not use yet.",
            "count": len(self.lots),
            "simLots": sum(1 for l in self.lots if l["sim"]),
            "lots": self.lots,
        }
        roads_doc = {
            "schema": "its-history/town/roads@1", "credit": credit,
            "_doc": "GENERATED street graph. Nodes are junctions and street ends; edges carry the centre-line shape "
                    "(cm, z from the terrain), class, width, sidewalk width, lanes and speed. control: signal, "
                    "signal_blinking_yellow, stop_all_way, stop_minor (stopFor lists the streets that stop), "
                    "single_lane_yield (edges).",
            "classes": {k: {kk: (r2(vv * CM) if kk in ("width", "sidewalk") else vv) for kk, vv in v.items()}
                        for k, v in self.classes.items()},
            **self.roads,
        }
        levels_doc = {
            "schema": "its-history/town/levels@1", "credit": credit,
            "_doc": "GENERATED. District id -> Level Instance the Town studio owns. Slice loads these; never hard-code level names.",
            "districts": [{
                "id": d["id"],
                "name": next((x["name"] for x in self.narr["districts"] if x["id"] == d["id"]), d["id"]),
                "level": d["level"],
                "camera": {"anchor": [r2(d["camera"]["anchor"][0] * CM), r2(d["camera"]["anchor"][1] * CM),
                                      r2(self.terrain.height(tuple(d["camera"]["anchor"])) * CM)],
                           "height": d["camera"]["height"], "pitch": d["camera"]["pitch"]},
                "lots": sum(1 for l in self.lots if l["district"] == d["id"]),
            } for d in self.plan["districts"]],
            "landmarkSites": [{
                "id": s["id"], "kind": s["kind"],
                "centre": [r2(s["box"].c[0] * CM), r2(s["box"].c[1] * CM), r2(self.terrain.height(s["box"].c) * CM)],
                "size": [r2(s["box"].hu * 2 * CM), r2(s["box"].hv * 2 * CM)],
                "yaw": r2((math.degrees(math.atan2(s["box"].u[1], s["box"].u[0])) + 360.0) % 360.0),
            } for s in self.sites],
        }
        return lots_doc, roads_doc, levels_doc


def load_inputs():
    with open(PLAN, encoding="utf-8") as f:
        plan = json.load(f)
    with open(CONFIG, encoding="utf-8") as f:
        config = json.load(f)
    with open(KIT, encoding="utf-8") as f:
        kit = json.load(f)
    with open(NARRATIVE, encoding="utf-8") as f:
        narr = json.load(f)
    return plan, config, kit, narr


def generate():
    return Gen(*load_inputs()).run()


def dump(doc):
    return json.dumps(doc, indent=1, ensure_ascii=False, sort_keys=False) + "\n"


# --------------------------------------------------------------------------- renders

def write_heightmap(gen, path, size=2017, origin=None):
    """origin (metres) defaults to the plan's bounds min; tests pass a smaller window."""
    import struct
    b0 = origin or gen.plan["bounds"]["min"]
    lo, hi = -20.0, 60.0  # metres above Wren Street mapped onto 0..65535
    rows = []
    clamped = 0
    for j in range(size):
        y = b0[1] + j  # 1 m per vertex
        row = bytearray()
        for i in range(size):
            z = gen.terrain.height((b0[0] + i, y))
            v = int(round((z - lo) / (hi - lo) * 65535))
            clamped += v < 0 or v > 65535
            row += struct.pack("<H", min(max(v, 0), 65535))
        rows.append(bytes(row))
    if clamped:
        print("warning: %d heightfield vertices outside %.0f..%.0f m were clamped" % (clamped, lo, hi), file=sys.stderr)
    with open(path, "wb") as f:
        for r in rows:
            f.write(r)
    z_scale = (hi - lo) / 512.0 * 100.0  # UE: Z scale 100 spreads 0..65535 over 512 m
    info = {"size": size, "minZ_m": lo, "maxZ_m": hi, "landscapeZScale": round(z_scale, 4),
            "landscapeScale": [100.0, 100.0, round(z_scale, 4)],
            "landscapeLocation_cm": [b0[0] * CM, b0[1] * CM, (lo + (hi - lo) / 2) * CM],
            "planHash": plan_hash()}
    with open(os.path.splitext(path)[0] + ".json", "w", encoding="utf-8") as f:
        json.dump(info, f, indent=1)
    return info


def plan_hash():
    """Hash of everything the heightfield depends on, so editor scripts can skip a rebuild."""
    import hashlib
    h = hashlib.sha256()
    for p in (PLAN, os.path.abspath(__file__)):
        with open(p, "rb") as f:
            h.update(f.read().replace(b"\r\n", b"\n"))  # same hash on a CRLF checkout
    return h.hexdigest()[:16]


ZONE_COL = {"house": "#d9c7a6", "shop": "#c98f6a", "civic": "#8fb0d6", "work": "#b5a1c9"}


def terrain_png_b64(gen, cell=6):
    """Hillshaded height tint, one pixel per `cell` metres, north up. Pure Python PNG writer."""
    import base64
    import struct
    import zlib
    b0, b1 = gen.plan["bounds"]["min"], gen.plan["bounds"]["max"]
    w, h = int((b1[0] - b0[0]) / cell), int((b1[1] - b0[1]) / cell)
    zs = [[gen.terrain.ground((b0[0] + (i + 0.5) * cell, b1[1] - (j + 0.5) * cell)) for i in range(w)] for j in range(h)]
    raw = bytearray()
    for j in range(h):
        raw.append(0)
        for i in range(w):
            z = zs[j][i]
            dx = zs[j][min(i + 1, w - 1)] - zs[j][max(i - 1, 0)]
            dy = zs[max(j - 1, 0)][i] - zs[min(j + 1, h - 1)][i]
            shade = max(-1.0, min(1.0, (-dx + dy) / (4 * cell) * 3))  # light from the north-west
            k = min(max((z + 6.0) / 36.0, 0), 1)
            base = (214 - 64 * k, 222 - 44 * k, 188 - 74 * k)
            raw += bytes(int(min(max(c * (1 + 0.22 * shade), 0), 255)) for c in base)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + \
        chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    return base64.b64encode(png).decode("ascii")


def svg(gen, scale=0.5):
    """Vector plan, north up (+Y up), metres * scale px."""
    b0, b1 = gen.plan["bounds"]["min"], gen.plan["bounds"]["max"]
    W, H = (b1[0] - b0[0]) * scale, (b1[1] - b0[1]) * scale

    def P(p):
        return "%.1f,%.1f" % ((p[0] - b0[0]) * scale, (b1[1] - p[1]) * scale)

    o = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %.0f %.0f" width="%.0f" height="%.0f" '
         'font-family="Inter, Arial, sans-serif">' % (W, H, W, H)]
    o.append('<image x="0" y="0" width="%.0f" height="%.0f" preserveAspectRatio="none" href="data:image/png;base64,%s"/>'
             % (W, H, terrain_png_b64(gen)))
    for d in gen.plan["districts"]:
        if d["polygon"]:
            o.append('<polygon points="%s" fill="none" stroke="#6b5f4a" stroke-dasharray="6 5" stroke-width="1.2"/>'
                     % " ".join(P(p) for p in d["polygon"]))
            c = d["polygon"][3]
            o.append('<text x="%s" y="%s" font-size="13" fill="#5a4f3c" font-weight="700">%s</text>' % (
                *P((c[0] + 6, c[1] - 14)).split(","), d["id"].replace("_", " ").upper()))
    for pk in gen.plan.get("parks", []):
        o.append('<polygon points="%s" fill="#a9c98f" stroke="#6f8f55" stroke-width="1"/>' % " ".join(P(q) for q in pk["polygon"]))
        cx = sum(q[0] for q in pk["polygon"]) / len(pk["polygon"])
        cy = sum(q[1] for q in pk["polygon"]) / len(pk["polygon"])
        x, y = P((cx, cy)).split(",")
        o.append('<text x="%s" y="%s" font-size="11" text-anchor="middle" fill="#2f4a22" font-style="italic">%s</text>' % (x, y, gen.park_name(pk)))
    # river
    rc = gen.plan["river"]["centre"]
    for i in range(len(rc) - 1):
        w = gen.plan["river"]["width"][i]
        o.append('<line x1="%s" y1="%s" x2="%s" y2="%s" stroke="#5f93b8" stroke-width="%.1f" stroke-linecap="round"/>' % (
            *P(rc[i]).split(","), *P(rc[i + 1]).split(","), w * scale))
    for w in gen.plan.get("water", []):
        cx, cy = P(w["centre"]).split(",")
        o.append('<ellipse cx="%s" cy="%s" rx="%.1f" ry="%.1f" fill="#5f93b8"/>' % (cx, cy, w["radius"][0] * scale, w["radius"][1] * scale))
    fc = gen.plan["river"]["falls"]["crest"]
    o.append('<line x1="%s" y1="%s" x2="%s" y2="%s" stroke="#fff" stroke-width="4"/>' % (*P(fc[0]).split(","), *P(fc[1]).split(",")))
    # roads
    for e in gen.roads["edges"]:
        pts = " ".join(P((p[0] / CM, p[1] / CM)) for p in e["shape"])
        if e["pedestrianOnly"]:
            o.append('<polyline points="%s" fill="none" stroke="#8a6d45" stroke-width="1.6" stroke-dasharray="4 3"/>' % pts)
            continue
        w = (e["width"] + 2 * e["sidewalk"]) / CM * scale
        o.append('<polyline points="%s" fill="none" stroke="#efe9dc" stroke-width="%.1f" stroke-linejoin="round"/>' % (pts, w))
        o.append('<polyline points="%s" fill="none" stroke="#55524c" stroke-width="%.1f" stroke-linejoin="round"/>' % (
            pts, e["width"] / CM * scale))
    # sites
    for s in gen.sites:
        cs = " ".join(P(c) for c in s["box"].corners())
        o.append('<polygon points="%s" fill="#9cb98a" fill-opacity="0.55" stroke="#4d6b3e" stroke-width="1"/>' % cs)
    # lots
    for l in gen.lots:
        pc, sz = l["parcel"]["centre"], l["parcel"]["size"]
        yaw = math.radians(l["transform"]["yaw"])
        u = (math.cos(yaw), math.sin(yaw))
        b = Box((pc[0] / CM, pc[1] / CM), u, sz[0] / CM / 2, sz[1] / CM / 2)
        fill = ZONE_COL[l["zoning"]]
        op = "1" if l["sim"] else "0.45"
        o.append('<polygon points="%s" fill="%s" fill-opacity="%s" stroke="#7a6a50" stroke-width="0.5"><title>%s</title></polygon>' % (
            " ".join(P(c) for c in b.corners()), fill, op, l["address"]))
        loc, fp = l["transform"]["location"], l["footprint"]
        bb = Box((loc[0] / CM, loc[1] / CM), u, fp[0] / CM / 2, fp[1] / CM / 2)
        o.append('<polygon points="%s" fill="%s" fill-opacity="%s"/>' % (
            " ".join(P(c) for c in bb.corners()), "#3c3a36" if l["sim"] else "#8d877c", op))
    # reserved
    for r in gen.plan["reserved"]:
        mn, mx = r["rect"]["min"], r["rect"]["max"]
        o.append('<polygon points="%s" fill="none" stroke="#E8A33D" stroke-width="2" stroke-dasharray="5 3"/>' % " ".join(
            P(p) for p in [mn, (mx[0], mn[1]), mx, (mn[0], mx[1])]))
    # labels
    names = {x["id"]: x.get("short", x["name"]) for x in gen.narr["landmarks"]}
    for s in gen.sites:
        x, y = P(s["box"].c).split(",")
        label = names.get(s["id"], s["id"])
        o.append('<text x="%s" y="%s" font-size="11" text-anchor="middle" fill="#1f2a1a" stroke="#fff" stroke-width="3" '
                 'paint-order="stroke">%s</text>' % (x, y, label))
    for s in gen.plan["streets"]:
        if s["class"] == "path" and gen.street_name(s["id"]) == s["id"]:
            continue
        pts = s["points"]
        mid = len(pts) // 2
        a, b = pts[mid - 1], pts[mid]
        c = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        ang = -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
        if ang > 90: ang -= 180
        if ang < -90: ang += 180
        x, y = P(c).split(",")
        o.append('<text x="%s" y="%s" font-size="10" fill="#2F7FD1" text-anchor="middle" transform="rotate(%.1f %s %s)" '
                 'stroke="#fff" stroke-width="2.5" paint-order="stroke" dy="-6">%s</text>' % (x, y, ang, x, y, gen.street_name(s["id"])))
    x, y = P((b1[0] - 60, b1[1] - 40)).split(",")
    o.append('<text x="%s" y="%s" font-size="14" font-weight="700" text-anchor="middle">N &#8593;</text>' % (x, y))
    x, y = P((b0[0] + 30, b0[1] + 30)).split(",")
    o.append('<line x1="%s" y1="%s" x2="%.1f" y2="%s" stroke="#222" stroke-width="3"/>' % (x, y, float(x) + 200 * scale, y))
    o.append('<text x="%s" y="%.1f" font-size="11">200 m</text>' % (x, float(y) - 6))
    o.append("</svg>")
    return "\n".join(o)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="fail if Data/Town/*.json would change")
    ap.add_argument("--heightmap", help="write a UE Landscape .r16 heightfield here")
    ap.add_argument("--svg", help="write a vector plan here")
    ap.add_argument("--png", help="write a raster plan here (needs cairosvg or rsvg-convert)")
    args = ap.parse_args(argv)

    gen = generate()
    for w in gen.warnings:
        print("warning:", w, file=sys.stderr)
    if gen.warnings and args.check:
        return 1
    if gen.missing:
        if args.svg:
            with open(args.svg, "w", encoding="utf-8") as f:
                f.write(svg(gen))
        print("error: %d sim house names have no lot, first: %s" % (len(gen.missing), gen.missing[:5]), file=sys.stderr)
        return 2
    lots, roads, levels = gen.outputs()
    files = {"lots.json": dump(lots), "roads.json": dump(roads), "levels.json": dump(levels)}
    stale = []
    for name, text in files.items():
        path = os.path.join(OUT_DIR, name)
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
        if old != text:
            stale.append(name)
            if not args.check:
                with open(path, "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
    if args.check and stale:
        print("stale: %s (run towngen.py)" % ", ".join(stale), file=sys.stderr)
        return 1
    if args.svg or args.png:
        doc = svg(gen)
        if args.svg:
            with open(args.svg, "w", encoding="utf-8") as f:
                f.write(doc)
        if args.png:
            import subprocess
            tmp = args.png + ".svg"
            with open(tmp, "w", encoding="utf-8") as f:
                f.write(doc)
            subprocess.check_call(["rsvg-convert", "-z", "2", "-o", args.png, tmp])
            os.remove(tmp)
    if args.heightmap:
        info = write_heightmap(gen, args.heightmap)
        print("heightmap:", json.dumps(info))
    houses = [l for l in gen.lots if l["zoning"] == "house"]
    print("lots %d (sim %d, house parcels %d, reserve %d, shops %d), road nodes %d, edges %d" % (
        len(gen.lots), sum(l["sim"] for l in gen.lots), len(houses), sum(1 for l in houses if l.get("reserve")),
        sum(1 for l in gen.lots if l["zoning"] == "shop"), len(gen.roads["nodes"]), len(gen.roads["edges"])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
