#!/usr/bin/env python3
"""Street furniture for Marrow Falls (Town studio).

Dresses every street but Slice's Wren Street from Data/Town/roads.json:

  * street lights every ~30 m, alternating sides: lamp posts on curbed streets, a lamp on a
    wooden pole where the road class has no curb (the Flats, county roads, tracks)
  * power poles every ~35 m on one side of every uncurbed street, wires between their tops
    (a pole on the wire side carries that side's lamp)
  * fire hydrants every ~90 m on curbed streets
  * junctions: a stop sign per stopping approach, signal posts at signals, the one blinker
    at Main and Wren, and a street-name sign post at every junction of two or more streets
  * parked cars, a stable sprinkle along the curbs of curbed streets downtown and on the
    East Slope, clear of junctions, driveways and hydrants
  * a bus stop (sign, shelter, bench) on Main Street and on Elm Street

Outputs:
  Data/Town/street_dressing.json   the instance contract (type, cm, yaw, district) for PCG/HISM
  SM_ITH_Town_Street_<District>.glb one merged grey box per district, under --out

Roadside pieces stand on the sidewalk at the curb where the street has curbs (z = the sidewalk
top, from townmesh.Surface), else just off the back of the verge on the terrain; parked cars
sit on the road surface. Nothing goes in Wren's box, on a bridge (but its one stop sign, on the deck sidewalk), in the river, the Falls'
place volume, the cemetery, a landmark site, a lot's building footprint, or a house's front
walk or driveway mouth (yards.drive_axis). Footpaths (Marrow's Walk, Hundred
Steps) are not dressed. No mailboxes: yards are dressed elsewhere.

Units and axes as townmesh.py (glTF metres, UE (X, Y, Z) -> glTF (X, Z, Y)); pivot at the world
origin. Pure Python, deterministic: every choice is a hash of a stable key.

Run:  python3 SourceArt/Town/Tools/streetdress.py [--out DIR]   (writes the JSON and the .glb files)
      python3 SourceArt/Town/Tools/streetdress.py --check       (fails if the JSON is stale)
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
import districts as dist  # noqa: E402
from landmarks import box  # noqa: E402
import yards as yd  # noqa: E402  (its driveway rule; yards itself runs after this)

CM = 100.0
DATA_OUT = os.path.join(tg.ROOT, "Data", "Town", "street_dressing.json")
LANDMARKS = os.path.join(tg.ROOT, "Data", "Town", "landmarks.json")
WREN_BOX = dist.WREN_BOX            # |x|, |y| metres: Slice's
SKIP_STREETS = {"wren_street"}

LIGHT_STEP = 30.0
POLE_STEP = 35.0
HYDRANT_STEP = 90.0
HYDRANT_SHIFT = 8.0                 # m: keeps hydrants off the lamp stations
BACK_OF_WALK = 0.3                  # m between the sidewalk (or verge) edge and a piece's side
BARE_VERGE = {"county": 1.5, "track": 1.2}  # m of verge where the class has no sidewalk
LANE_CLEAR = 0.2                    # m: furniture clears every road's sidewalk by this
SLIDES = (0.0, 2.0, -2.0, 4.0, -4.0, 6.0, -6.0, 9.0, -9.0, 12.0, -12.0)
WIRE_MAX = 80.0                     # m: longer gaps (a skipped pole) leave the line broken
POLE_TOP = 9.0

CAR_LEN, CAR_W, CAR_H = 4.5, 1.8, 1.4
CAR_SLOT = 6.5                      # m between parking slots
CAR_CURB_GAP = 0.25                 # m between the car's side and the road edge
CAR_FILL = 40                       # % of slots taken
CAR_JUNCTION_CLEAR = 12.0
HYDRANT_CLEAR = 4.5
SIGN_DROP = 0.6                     # m a roadside sign's ground may sit off the road beside it
WALK_BAND = 2.4                     # m across a house's front walk (1.2 m) and its mailbox
DRIVE_BAND = 3.0                    # m across a driveway mouth (2.4 m)
PARKED_DISTRICTS = ("downtown", "east_slope")
BUS_STOPS = (("main_street", "Main Street"), ("elm_street", "Elm Street"))

# footprint_cm: the whole piece seen from above (arms, crossarms, sign blades);
# ground_cm: what stands on the ground (the post), where it differs. Yards and trees keep off ground_cm.
TYPES = {
    "street_lamp":      {"footprint_cm": [180, 30], "ground_cm": [30, 30], "height_cm": 650,
                         "note": "Lamp post, curbed streets. +X points at the road; the arm reaches along +X."},
    "light_pole":       {"footprint_cm": [180, 30], "ground_cm": [40, 40], "height_cm": 800,
                         "note": "Wooden pole with a lamp arm, uncurbed streets. +X points at the road."},
    "power_pole":       {"footprint_cm": [240, 30], "ground_cm": [40, 40], "height_cm": 900,
                         "note": "Wooden power pole, crossarm along local X (+X at the road). Wires: see 'wires'."},
    "power_pole_lamp":  {"footprint_cm": [240, 30], "ground_cm": [40, 40], "height_cm": 900,
                         "note": "Power pole that also carries the street lamp (arm along +X, at the road)."},
    "fire_hydrant":     {"footprint_cm": [40, 40], "height_cm": 80,
                         "note": "Hydrant on the sidewalk at the curb. +X points at the road."},
    "stop_sign":        {"footprint_cm": [20, 80], "ground_cm": [20, 20], "height_cm": 240,
                         "note": "Faces oncoming traffic along +X, on the driver's right of its approach."},
    "signal_post":      {"footprint_cm": [30, 30], "ground_cm": [30, 30], "height_cm": 550,
                         "note": "Signal post: heads face oncoming traffic (+X); mast arm reaches over the lane along -Y."},
    "signal_blinker":   {"footprint_cm": [30, 30], "ground_cm": [30, 30], "height_cm": 550,
                         "note": "Main and Wren's light that blinks yellow forever. Head faces +X, arm over the junction along -Y."},
    "street_name_sign": {"footprint_cm": [90, 90], "ground_cm": [20, 20], "height_cm": 300,
                         "note": "Blade signs; the instance's 7th field lists the junction's street names."},
    "parked_car":       {"footprint_cm": [450, 180], "height_cm": 140,
                         "note": "A hint only, not in the baked mesh: Vehicles (Libs/Vehicles) parks the real fleet at runtime. Parked in the parking lane at the road edge, nose along +X; z is the road under its middle; fields 7 and 8 are rise_x_deg (raises the nose) and rise_y_deg (raises local +Y)."},
    "bus_stop_sign":    {"footprint_cm": [20, 20], "ground_cm": [20, 20], "height_cm": 260,
                         "note": "Bus stop flag; the 7th field names the stop."},
    "bus_shelter":      {"footprint_cm": [150, 360], "height_cm": 250,
                         "note": "Open side faces the road along +X."},
    "bench":            {"footprint_cm": [45, 180], "height_cm": 90,
                         "note": "Seat faces the road along +X; sits inside its bus shelter."},
}

SLOTS = {
    "Metal":      {"base": [0.20, 0.21, 0.22], "rough": 0.5},
    "Wood":       {"base": [0.30, 0.22, 0.15], "rough": 0.8},
    "LampGlow":   {"base": [0.95, 0.85, 0.60], "rough": 0.4},
    "SignRed":    {"base": [0.55, 0.04, 0.03], "rough": 0.6},
    "SignGreen":  {"base": [0.03, 0.25, 0.08], "rough": 0.6},
    "SignYellow": {"base": [0.80, 0.62, 0.05], "rough": 0.6},
    "CarPaint":   {"base": [0.30, 0.30, 0.33], "rough": 0.4},
    "Glass":      {"base": [0.05, 0.07, 0.08], "rough": 0.1},
    "Wire":       {"base": [0.02, 0.02, 0.02], "rough": 0.7},
}
for _k, _v in SLOTS.items():
    tm.SLOTS.setdefault(_k, _v)


def hashn(key, n):
    """Stable choice from a key: same answer on every machine and run."""
    return int(hashlib.sha256(key.encode("utf-8")).hexdigest()[:8], 16) % n


# Rows written as spot hints but never baked: Vehicles (Libs/Vehicles) parks the town's real
# fleet there at runtime, so baked cars would double up and never move.
RUNTIME_ONLY = {"parked_car"}


def mesh_name(district):
    return dist.Districts.mesh_name(district).replace("SM_ITH_Town_District_", "SM_ITH_Town_Street_")


def local(c, yaw, lx, ly):
    a = math.radians(yaw)
    return (c[0] + lx * math.cos(a) - ly * math.sin(a), c[1] + lx * math.sin(a) + ly * math.cos(a))


def seg_dist(p, a, b):
    """Distance from p to segment ab, and the parameter of the nearest point."""
    ab = (b[0] - a[0], b[1] - a[1])
    l2 = ab[0] * ab[0] + ab[1] * ab[1]
    t = 0.0 if l2 < 1e-12 else min(max(((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1]) / l2, 0.0), 1.0)
    return math.hypot(p[0] - a[0] - ab[0] * t, p[1] - a[1] - ab[1] * t), t


def project(pts, p):
    """(station along the polyline, distance, side: +1 left, -1 right) of p's nearest point."""
    best, run = None, 0.0
    for a, b in zip(pts, pts[1:]):
        seg = math.hypot(b[0] - a[0], b[1] - a[1])
        d, t = seg_dist(p, a, b)
        if best is None or d < best[1]:
            cross = (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
            best = (run + seg * t, d, 1 if cross > 0 else -1)
        run += seg
    return best


def along(pts, s):
    """Point and unit tangent at station s of a polyline."""
    run = 0.0
    for a, b in zip(pts, pts[1:]):
        seg = math.hypot(b[0] - a[0], b[1] - a[1])
        if s <= run + seg or b is pts[-1]:
            t = 0.0 if seg < 1e-9 else min(max((s - run) / seg, 0.0), 1.0)
            return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t), ((b[0] - a[0]) / seg, (b[1] - a[1]) / seg)
        run += seg
    raise ValueError("empty polyline")


def beam(mesh, slot, a, b, w):
    """A thin square tube from a to b (3D, metres): wires."""
    d = (b[0] - a[0], b[1] - a[1])
    L = math.hypot(*d) or 1.0
    side = (-d[1] / L * w / 2, d[0] / L * w / 2)
    up = w / 2
    ring = [(side[0], side[1], -up), (side[0], side[1], up), (-side[0], -side[1], up), (-side[0], -side[1], -up)]
    for i in range(4):
        o0, o1 = ring[i], ring[(i + 1) % 4]
        hint = ((o0[0] + o1[0]) / 2, (o0[1] + o1[1]) / 2, (o0[2] + o1[2]) / 2)
        rows = [[(a[0] + o0[0], a[1] + o0[1], a[2] + o0[2]), (a[0] + o1[0], a[1] + o1[1], a[2] + o1[2])],
                [(b[0] + o0[0], b[1] + o0[1], b[2] + o0[2]), (b[0] + o1[0], b[1] + o1[1], b[2] + o1[2])]]
        mesh.strip(slot, rows, [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], hint)


# --------------------------------------------------------------------------- builder

class StreetDress:
    def __init__(self, gen, landmarks_doc=None):
        self.gen = gen
        self.t = gen.terrain
        self.classes = gen.classes
        self.roads = gen.roads
        self.nodes = {n["id"]: n for n in self.roads["nodes"]}
        self.edges = self.roads["edges"]
        self.pts = {e["id"]: [(q[0] / CM, q[1] / CM) for q in e["shape"]] for e in self.edges}
        self.len = {e["id"]: tg.polyline_length(self.pts[e["id"]]) for e in self.edges}
        if landmarks_doc is None:
            with open(LANDMARKS, encoding="utf-8") as f:
                landmarks_doc = json.load(f)
        pv = landmarks_doc["landmarks"]["the_falls"]["placeVolume"]
        self.falls_box = (pv["centre"][0] / CM, pv["centre"][1] / CM, pv["size"][0] / 200.0, pv["size"][1] / 200.0)
        cem = [l for l in gen.lots if l["kind"] == "Cemetery"][0]["parcel"]
        self.cemetery_box = (cem["centre"][0] / CM, cem["centre"][1] / CM, cem["size"][0] / 200.0, cem["size"][1] / 200.0)
        self.footprints = []
        for l in gen.lots:
            loc = l["transform"]["location"]
            self.footprints.append(((loc[0] / CM, loc[1] / CM), l["transform"]["yaw"],
                                    l["footprint"][0] / 200.0, l["footprint"][1] / 200.0))
        # each house's front walk (yards.py runs it straight from the door, local -Y, to the
        # street) and driveway mouth (yards.drive_axis): no furniture or parked car in them
        self.bands = []
        for l in gen.lots:
            if l["kind"] != "House" or l.get("wren_street"):
                continue
            loc, yaw = l["transform"]["location"], l["transform"]["yaw"]
            c = (loc[0] / CM, loc[1] / CM)
            front = l["footprint"][1] / 200.0
            reach = min((project(self.pts[e["id"]], c)[1] for e in self.edges if e["street"] == l["street"]),
                        default=front + 14.0)
            if reach <= front:
                continue
            mid = -(front + reach) / 2
            self.bands.append((local(c, yaw, 0.0, mid), yaw, WALK_BAND / 2, (reach - front) / 2))
            dx = yd.drive_axis(l)
            if dx is not None:
                self.bands.append((local(c, yaw, dx, mid), yaw, DRIVE_BAND / 2, (reach - front) / 2))
        self.sf = tm.Surface(gen)
        self.instances = []  # [type, x, y, z, yaw, district(, note)] in metres while building
        self.radii = []      # (x, y, r) of everything placed but cars, for spacing
        self.wires = []      # index pairs into instances
        self.skipped = []    # (type, why) for the report
        self.signed = {}     # node id -> types placed for it
        self.approach_signs = {}  # (node, edge) -> type

    # ------------------------------------------------------------------ helpers
    def h(self, p):
        return self.t.height(p)

    def cls(self, e):
        return self.classes[e["class"]]

    def outer(self, e):
        """Half width out to the back of the sidewalk or verge (m)."""
        sw = e["sidewalk"] / CM or BARE_VERGE.get(e["class"], 0.0)
        return e["width"] / 200.0 + sw

    def dressed(self, e):
        return e["street"] not in SKIP_STREETS and e["class"] != "bridge" and not e["pedestrianOnly"]

    def ends(self, e):
        return [(e["from"], 0), (e["to"], -1)]

    def approach(self, nid, e):
        """Unit vector from the node out along the edge."""
        pts = self.pts[e["id"]]
        a, b = (pts[0], pts[1]) if e["from"] == nid else (pts[-1], pts[-2])
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        return a, ((b[0] - a[0]) / L, (b[1] - a[1]) / L)

    def incident(self, nid, roads_only=True):
        return [e for e in self.edges if nid in (e["from"], e["to"]) and not (roads_only and e["pedestrianOnly"])]

    def pad_radius(self, nid):
        inc = self.incident(nid)
        return max(e["width"] / 200.0 + e["sidewalk"] / CM for e in inc) + 0.3 if inc else 0.0

    @staticmethod
    def in_box(p, b, r=0.0):
        return abs(p[0] - b[0]) < b[2] + r and abs(p[1] - b[1]) < b[3] + r

    def blocked(self, p, r, at_curb=False):
        """Why p (with radius r) can't take furniture, or None. at_curb: on a sidewalk, so
        only the travel lanes (not the sidewalks) of every road are out of bounds."""
        if abs(p[0]) < WREN_BOX[0] + r and abs(p[1]) < WREN_BOX[1] + r:
            return "wren"
        d, hw = self.t.river_dist(p)
        if d < hw + 2.0 + r:
            return "river"
        if self.in_box(p, self.falls_box, r):
            return "falls"
        if self.in_box(p, self.cemetery_box, r):
            return "cemetery"
        for st in self.gen.sites:
            if st["kind"] == "bridge":
                continue  # the deck is a road (skipped above); its truss stands on the deck
            bx = st["box"]
            dx, dy = p[0] - bx.c[0], p[1] - bx.c[1]
            if abs(dx * bx.u[0] + dy * bx.u[1]) < bx.hu + r and abs(-dx * bx.u[1] + dy * bx.u[0]) < bx.hv + r:
                return "site"
        for c, yaw, hx, hy in self.footprints:
            a = math.radians(yaw)
            dx, dy = p[0] - c[0], p[1] - c[1]
            lx = dx * math.cos(a) + dy * math.sin(a)
            ly = -dx * math.sin(a) + dy * math.cos(a)
            if abs(lx) < hx + 0.5 + r and abs(ly) < hy + 0.5 + r:
                return "footprint"
        if self.in_band(p, r):
            return "walk_or_drive"
        for e in self.edges:
            half = e["width"] / 200.0 + (0.0 if at_curb else e["sidewalk"] / CM) + LANE_CLEAR + r
            if at_curb and e["class"] == "bridge":
                half += e["sidewalk"] / CM + 1.0
            pts = self.pts[e["id"]]
            for a, b in zip(pts, pts[1:]):
                if seg_dist(p, a, b)[0] < half:
                    return "road"
        for x, y, rr in self.radii:
            if math.hypot(p[0] - x, p[1] - y) < r + rr + 0.3:
                return "crowded"
        return None

    def offsets(self, e, r):
        """Where a roadside piece may stand, by preference: off the back of the sidewalk or
        verge, else (curbed streets, e.g. shopfronts on the walk) on the sidewalk at the curb."""
        out = []
        if self.cls(e).get("curb") and e["sidewalk"] > 0:
            # On the sidewalk at the curb, like a real town: the back of the walk is the
            # yards' (fences, front walks, driveways, mailboxes).
            out.append((e["width"] / 200.0 + LANE_CLEAR + r + 0.25, True))
        out.append((self.outer(e) + BACK_OF_WALK + r, False))
        return out

    def in_band(self, p, r):
        for c, yaw, hx, hy in self.bands:
            a = math.radians(yaw)
            dx, dy = p[0] - c[0], p[1] - c[1]
            if abs(dx * math.cos(a) + dy * math.sin(a)) < hx + r and abs(-dx * math.sin(a) + dy * math.cos(a)) < hy + r:
                return True
        return False

    def paving_z(self, p):
        """Top of the built street (townmesh sections, eased into the pads) at p, else the ground."""
        z, _ = self.sf.top(p)
        return self.h(p) if z is None else z

    def add(self, typ, p, yaw, r, note=None, z=None):
        row = [typ, p[0], p[1], self.h(p) if z is None else z, yaw % 360.0, self.gen.district_at(p)]
        if note:
            row.append(note)
        self.instances.append(row)
        if typ != "parked_car":
            self.radii.append((p[0], p[1], r))
        return len(self.instances) - 1

    # ------------------------------------------------------------------ junctions
    def stopping_streets(self, n):
        rank = {"arterial": 6, "downtown": 5, "county": 5, "residential": 4, "flats": 3, "hill": 3, "bridge": 2,
                "track": 1, "path": 0}
        if n.get("stopFor"):
            return set(n["stopFor"])
        inc = self.incident(n["id"])
        top = max(rank[e["class"]] for e in inc)
        best = {}
        for e in inc:
            best[e["street"]] = max(best.get(e["street"], -1), rank[e["class"]])
        return {s for s, r in best.items() if r < top}

    def corner_spot(self, nid, e, side, back, r):
        """A spot `back` m out along the approach past the junction, `side` +1 on the
        driver's right of the approach (arriving traffic), -1 on its left."""
        node, u = self.approach(nid, e)
        right = (-u[1], u[0])  # arriving traffic travels -u; its right is u's left
        d = self.pad_radius(nid) + back
        c = (node[0] + u[0] * d, node[1] + u[1] * d)
        road_z = self.sf.top(c)[0]
        for off, curb in self.offsets(e, r):
            p = (c[0] + right[0] * off * side, c[1] + right[1] * off * side)
            if self.blocked(p, r, curb):
                continue
            if not curb and road_z is not None and abs(self.h(p) - road_z) > SIGN_DROP:
                continue  # e.g. beside a bridge deck, down the bank: drivers would never see it
            return p, u, (self.paving_z(p) if curb else None)
        return None, u, None

    def bridge_spot(self, nid, e, side):
        """On a bridge the bank beside the pad is cut away below the deck, so the sign stands
        on the deck's sidewalk, midway between the truss's first two posts (districts.py:
        posts every townmesh.STEP from the deck's trimmed end, on the sidewalk's outer edge)."""
        node, u = self.approach(nid, e)
        right = (-u[1], u[0])
        d = self.pad_radius(nid) * 0.9 + tm.STEP / 2
        off = e["width"] / 200.0 + e["sidewalk"] / CM / 2
        c = (node[0] + u[0] * d, node[1] + u[1] * d)
        p = (c[0] + right[0] * off * side, c[1] + right[1] * off * side)
        return p, u, self.paving_z(p)

    def sign_approach(self, n, e, typ, r):
        if e["class"] == "bridge" and e["sidewalk"] > 0:
            p, u, z = self.bridge_spot(n["id"], e, 1)
            self.add(typ, p, math.degrees(math.atan2(u[1], u[0])), r, z=z)
            self.signed.setdefault(n["id"], []).append(typ)
            self.approach_signs[(n["id"], e["id"])] = typ
            return True
        for back in (1.5, 3.0, 5.0, 8.0):
            for side in (1, -1):
                p, u, z = self.corner_spot(n["id"], e, side, back, r)
                if p:
                    yaw = math.degrees(math.atan2(u[1], u[0]))
                    self.add(typ, p, yaw, r, z=z)
                    self.signed.setdefault(n["id"], []).append(typ)
                    self.approach_signs[(n["id"], e["id"])] = typ
                    return True
        self.skipped.append((typ, "node %d edge %d" % (n["id"], e["id"])))
        return False

    def junctions(self):
        for n in self.roads["nodes"]:
            ctrl = n.get("control")
            inc = [e for e in self.incident(n["id"]) if e["street"] not in SKIP_STREETS]
            if ctrl in ("stop_all_way", "stop_minor", "signal"):
                stops = self.stopping_streets(n) if ctrl == "stop_minor" else None
                typ = "signal_post" if ctrl == "signal" else "stop_sign"
                for e in inc:
                    if stops is None or e["street"] in stops:
                        self.sign_approach(n, e, typ, 0.4)
            elif ctrl == "signal_blinking_yellow":
                for e in inc:
                    if self.sign_approach(n, e, "signal_blinker", 0.4):
                        break
            streets = [s for s in n["streets"]]
            if len(streets) >= 2:
                names = []
                for s in sorted(streets, key=lambda s: (s in SKIP_STREETS, s)):
                    nm = self.gen.street_name(s)
                    if nm not in names:
                        names.append(nm)
                note = " / ".join(names)
                cands = [e for e in self.incident(n["id"], roads_only=False) if e["street"] not in SKIP_STREETS]
                cands.sort(key=lambda e: (e["pedestrianOnly"], e["id"]))
                done = False
                for back in (0.8, 2.5, 5.0, 8.0):
                    for e in cands:
                        for side in (-1, 1):
                            p, u, z = self.corner_spot(n["id"], e, side, back, 0.5)
                            if p and not done:
                                self.add("street_name_sign", p, math.degrees(math.atan2(u[1], u[0])) + 45.0, 0.5, note,
                                         z=z)
                                self.signed.setdefault(n["id"], []).append("street_name_sign")
                                done = True
                if not done:
                    self.skipped.append(("street_name_sign", "node %d" % n["id"]))

    # ------------------------------------------------------------------ bus stops
    def bus_stops(self):
        self.bus = []
        for sid, name in BUS_STOPS:
            edges = [e for e in self.edges if e["street"] == sid and self.dressed(e)]
            placed = False
            for e in edges:
                pts, L = self.pts[e["id"]], self.len[e["id"]]
                for k in range(1, 12):
                    s = L * (0.5 + (k // 2) * 0.06 * (1 if k % 2 else -1))
                    for side in (-1, 1):
                        c, t = along(pts, s)
                        left = (-t[1], t[0])
                        off = self.outer(e) + BACK_OF_WALK + 1.9
                        q = (c[0] + left[0] * off * side, c[1] + left[1] * off * side)
                        sign = (q[0] + t[0] * 3.0 - left[0] * 0.5 * side, q[1] + t[1] * 3.0 - left[1] * 0.5 * side)
                        if placed or self.blocked(q, 1.9) or self.blocked(sign, 0.3):
                            continue
                        yaw = math.degrees(math.atan2(-left[1] * side, -left[0] * side))
                        self.add("bus_shelter", q, yaw, 1.9, name)
                        self.instances.append(["bench", q[0], q[1], self.h(q), yaw % 360.0,
                                               self.gen.district_at(q)])
                        self.add("bus_stop_sign", sign, yaw, 0.3, name)
                        self.bus.append((e["id"], s, side))
                        placed = True
            if not placed:
                self.skipped.append(("bus_shelter", sid))

    # ------------------------------------------------------------------ along the streets
    def try_place(self, typ, e, s, side, r, extra=0.0, slides=SLIDES):
        pts, L = self.pts[e["id"]], self.len[e["id"]]
        reasons = []
        for ds in slides:
            ss = s + ds
            if ss < 1.0 or ss > L - 1.0:
                continue
            c, t = along(pts, ss)
            left = (-t[1], t[0])
            for off, curb in self.offsets(e, r):
                p = (c[0] + left[0] * off * side, c[1] + left[1] * off * side)
                why = self.blocked(p, r, curb)
                if why:
                    reasons.append(why)
                    continue
                yaw = math.degrees(math.atan2(-left[1] * side, -left[0] * side))  # +X at the road
                return self.add(typ, p, yaw, r, z=self.paving_z(p) if curb else None), ss
        self.skipped.append((typ, "edge %d at %.0f m: %s" % (e["id"], s, ",".join(sorted(set(reasons))))))
        return None, None

    def wire_side(self, e):
        """Uncurbed streets carry their line on one side: away from the river where it runs
        beside one, else by a hash of the street."""
        if e["street"] == "river_street":
            mid, t = along(self.pts[e["id"]], self.len[e["id"]] / 2)
            l = (mid[0] - t[1] * 10, mid[1] + t[0] * 10)
            r = (mid[0] + t[1] * 10, mid[1] - t[0] * 10)
            return 1 if self.t.river_dist(l)[0] > self.t.river_dist(r)[0] else -1
        return 1 if hashn(e["street"] + ":wire", 2) else -1

    def streets(self):
        self.lights = {}   # edge id -> [(station, side, index)]
        self.poles = {}    # edge id -> [(station, index)]
        counter = {}
        for e in self.edges:
            if not self.dressed(e):
                continue
            L = self.len[e["id"]]
            curbed = self.cls(e).get("curb", False)
            self.lights[e["id"]] = []
            pole_at = []
            if not curbed:
                ws = self.wire_side(e)
                n = max(1, int(round(L / POLE_STEP)))
                row = []
                for i in range(n):
                    idx, ss = self.try_place("power_pole", e, L * (i + 0.5) / n, ws, 0.4)
                    if idx is not None:
                        row.append((ss, idx))
                self.poles[e["id"]] = row
                for (sa, ia), (sb, ib) in zip(row, row[1:]):
                    if sb - sa <= WIRE_MAX:
                        self.wires.append([ia, ib])
                pole_at = row
            n = max(1, int(round(L / LIGHT_STEP)))
            k = counter.get(e["street"], 0)
            for i in range(n):
                s = L * (i + 0.5) / n
                side = 1 if (k + i) % 2 == 0 else -1
                if not curbed and side == self.wire_side(e) and pole_at:
                    ps, pi = min(pole_at, key=lambda q: abs(q[0] - s))
                    if abs(ps - s) <= POLE_STEP / 2 + 1.0 and self.instances[pi][0] == "power_pole":
                        self.instances[pi][0] = "power_pole_lamp"
                        self.lights[e["id"]].append((ps, side, pi))
                        continue
                idx, ss = self.try_place("street_lamp" if curbed else "light_pole", e, s, side, 0.3)
                if idx is not None:
                    self.lights[e["id"]].append((ss, side, idx))
            counter[e["street"]] = k + n
            if curbed:
                n = max(1, int(round(L / HYDRANT_STEP)))
                for i in range(n):
                    s = L * (i + 0.5) / n + HYDRANT_SHIFT
                    side = 1 if hashn("%s:%d:hydrant:%d" % (e["street"], e["id"], i), 2) else -1
                    self.try_place("fire_hydrant", e, s, side, 0.3)

    # ------------------------------------------------------------------ parked cars
    def cars(self):
        junctions = [(n["location"][0] / CM, n["location"][1] / CM) for n in self.roads["nodes"]
                     if len(n["streets"]) >= 2 or n.get("degree", 0) >= 2]
        hydrants = [(r[1], r[2]) for r in self.instances if r[0] == "fire_hydrant"]
        stops = [(r[1], r[2]) for r in self.instances if r[0] in ("bus_shelter", "bus_stop_sign")]
        self.car_meta = []
        for e in self.edges:
            if not self.dressed(e) or not self.cls(e).get("curb"):
                continue
            parking = self.cls(e).get("parking", "none")
            if parking == "none":
                continue
            sides = (1, -1) if parking == "both" else (-1,)  # "one": the right of the edge's direction
            pts, L = self.pts[e["id"]], self.len[e["id"]]
            off = e["width"] / 200.0 - CAR_W / 2 - CAR_CURB_GAP
            nslots = int(L // CAR_SLOT)
            for side in sides:
                for i in range(nslots):
                    s = (i + 0.5) * L / nslots
                    c, t = along(pts, s)
                    if self.gen.district_at(c) not in PARKED_DISTRICTS:
                        continue
                    if hashn("%s:%d:%d:car:%d" % (e["street"], e["id"], side, i), 100) >= CAR_FILL:
                        continue
                    left = (-t[1], t[0])
                    p = (c[0] + left[0] * off * side, c[1] + left[1] * off * side)
                    if abs(p[0]) < WREN_BOX[0] + CAR_LEN / 2 and abs(p[1]) < WREN_BOX[1] + CAR_LEN / 2:
                        continue
                    if any(math.hypot(p[0] - q[0], p[1] - q[1]) < CAR_JUNCTION_CLEAR + CAR_LEN / 2 for q in junctions):
                        continue
                    if self.in_band(p, CAR_LEN / 2):
                        continue
                    if any(math.hypot(p[0] - q[0], p[1] - q[1]) < HYDRANT_CLEAR + CAR_LEN / 2 for q in hydrants + stops):
                        continue
                    d, hw = self.t.river_dist(p)
                    if d < hw + 2.0 + CAR_LEN / 2:
                        continue
                    fwd = t if side < 0 else (-t[0], -t[1])  # parked with the traffic on its side
                    cyaw = math.degrees(math.atan2(fwd[1], fwd[0]))
                    corners = self.car_corners(p, cyaw)
                    zf, zb = (corners[1] + corners[2]) / 2, (corners[0] + corners[3]) / 2
                    zl, zr = (corners[2] + corners[3]) / 2, (corners[0] + corners[1]) / 2
                    k = self.add("parked_car", p, cyaw, CAR_LEN / 2, z=(zf + zb) / 2)
                    self.instances[k] += [round(math.degrees(math.atan2(zf - zb, CAR_LEN)), 1),
                                          round(math.degrees(math.atan2(zl - zr, CAR_W)), 1)]
                    self.car_meta.append((e["id"], s, side))

    def car_corners(self, p, yaw):
        """Paving heights under a parked car's (-,-), (+,-), (+,+), (-,+) corners (local X along it)."""
        return [self.paving_z(local(p, yaw, a * CAR_LEN / 2, b * CAR_W / 2))
                for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]

    # ------------------------------------------------------------------ meshes
    def build_meshes(self):
        self.meshes = {}
        for k, row in enumerate(self.instances):
            typ, x, y, z, yaw, did = row[:6]
            m = self.meshes.setdefault(did, tm.Mesh(mesh_name(did)))
            if typ in RUNTIME_ONLY:
                continue  # Vehicles parks the real fleet here at runtime; the row is a hint
            self.geometry(m, typ, (x, y), z, yaw)
        for a, b in self.wires:
            ra, rb = self.instances[a], self.instances[b]
            m = self.meshes[ra[5]]
            pa = local((ra[1], ra[2]), ra[4], 0, 0)
            pb = local((rb[1], rb[2]), rb[4], 0, 0)
            beam(m, "Wire", (pa[0], pa[1], ra[3] + POLE_TOP - 0.3), (pb[0], pb[1], rb[3] + POLE_TOP - 0.3), 0.04)

    def geometry(self, m, typ, c, z, yaw):
        L = lambda lx, ly: local(c, yaw, lx, ly)
        if typ == "street_lamp":
            box(m, "Metal", c, (0.2, 0.2), z - 0.3, z + 6.5, yaw)
            box(m, "Metal", L(0.75, 0), (1.5, 0.08), z + 6.3, z + 6.4, yaw)
            box(m, "LampGlow", L(1.5, 0), (0.5, 0.3), z + 6.05, z + 6.35, yaw)
        elif typ in ("light_pole", "power_pole", "power_pole_lamp"):
            top = 8.0 if typ == "light_pole" else POLE_TOP
            box(m, "Wood", c, (0.28, 0.28), z - 0.5, z + top, yaw)
            if typ != "light_pole":
                box(m, "Wood", L(0, 0), (2.4, 0.12), z + top - 0.6, z + top - 0.45, yaw)
            if typ != "power_pole":
                box(m, "Metal", L(0.75, 0), (1.5, 0.08), z + 6.9, z + 7.0, yaw)
                box(m, "LampGlow", L(1.5, 0), (0.5, 0.3), z + 6.65, z + 6.95, yaw)
        elif typ == "fire_hydrant":
            box(m, "SignRed", c, (0.3, 0.3), z - 0.2, z + 0.65, yaw)
            box(m, "SignRed", c, (0.4, 0.14), z + 0.35, z + 0.5, yaw)
            box(m, "SignRed", c, (0.22, 0.22), z + 0.65, z + 0.8, yaw)
        elif typ == "stop_sign":
            box(m, "Metal", c, (0.07, 0.07), z - 0.4, z + 2.2, yaw)
            box(m, "SignRed", L(0.05, 0), (0.03, 0.75), z + 1.6, z + 2.35, yaw)
        elif typ in ("signal_post", "signal_blinker"):
            box(m, "Metal", c, (0.25, 0.25), z - 0.4, z + 5.5, yaw)
            box(m, "Metal", L(0, -2.5), (0.12, 5.0), z + 5.3, z + 5.45, yaw)
            head = "SignYellow" if typ == "signal_blinker" else "Metal"
            box(m, head, L(0, -4.0), (0.35, 0.35), z + 4.2, z + 5.3, yaw)
            if typ == "signal_post":
                box(m, "Metal", L(0.15, 0), (0.3, 0.3), z + 2.4, z + 3.4, yaw)
        elif typ == "street_name_sign":
            box(m, "Metal", c, (0.07, 0.07), z - 0.4, z + 2.9, yaw)
            box(m, "SignGreen", L(0, 0), (0.9, 0.03), z + 2.6, z + 2.8, yaw)
            box(m, "SignGreen", L(0, 0), (0.03, 0.9), z + 2.82, z + 3.0, yaw)
        elif typ == "parked_car":  # tilted with the road under it
            W = lambda lx, ly: local(c, yaw, lx, ly)
            corners = self.car_corners(c, yaw)
            yd.slanted_box(m, "CarPaint", W, 0.0, 0.0, CAR_LEN, CAR_W, corners, 0.0, 0.85)
            g = [self.paving_z(local(c, yaw, -0.2 + a * 1.2, b * (CAR_W - 0.15) / 2))
                 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            yd.slanted_box(m, "Glass", W, -0.2, 0.0, 2.4, CAR_W - 0.15, g, 0.85, CAR_H)
        elif typ == "bus_stop_sign":
            box(m, "Metal", c, (0.08, 0.08), z - 0.4, z + 2.6, yaw)
            box(m, "SignGreen", L(0, 0.2), (0.03, 0.4), z + 2.0, z + 2.6, yaw)
        elif typ == "bus_shelter":
            box(m, "Metal", c, (1.5, 3.6), z - 0.2, z + 0.05, yaw)  # pad
            box(m, "Glass", L(-0.7, 0), (0.06, 3.6), z + 0.05, z + 2.3, yaw)  # back panel
            for sy in (-1, 1):
                box(m, "Glass", L(0, sy * 1.77), (1.5, 0.06), z + 0.05, z + 2.3, yaw)
            box(m, "Metal", c, (1.6, 3.7), z + 2.3, z + 2.5, yaw)  # roof
        elif typ == "bench":
            box(m, "Wood", L(-0.3, 0), (0.45, 1.8), z + 0.05, z + 0.45, yaw)
            box(m, "Wood", L(-0.5, 0), (0.08, 1.8), z + 0.45, z + 0.9, yaw)
        else:
            raise ValueError(typ)

    def run(self):
        self.junctions()
        self.bus_stops()
        self.streets()
        self.cars()
        self.build_meshes()
        return self

    # ------------------------------------------------------------------ output
    def rows(self):
        out = []
        for r in self.instances:
            row = [r[0], round(r[1] * CM, 1), round(r[2] * CM, 1), round(r[3] * CM, 1), round(r[4], 1), r[5]]
            out.append(row + r[6:])
        return out

    def counts(self):
        c = {}
        for r in self.instances:
            c[r[0]] = c.get(r[0], 0) + 1
        return dict(sorted(c.items()))

    def doc(self):
        return {
            "schema": 1,
            "credit": "A game by Apoth/TP",
            "_doc": "Generated by SourceArt/Town/Tools/streetdress.py from roads.json, lots.json and landmarks.json; "
                    "do not edit. instances: [type, x_cm, y_cm, z_cm, yaw_deg, district(, note)] (parked_car: (, rise_x_deg, "
                    "rise_y_deg), the angles that raise its local +X and +Y); cm, UE axes "
                    "(+X east, +Y north, Z 0 = Wren Street), z = what the piece stands on, yaw points local +X (see "
                    "each type's note). On curbed streets roadside pieces stand on the sidewalk at the curb (z = the "
                    "sidewalk top); elsewhere just off the verge (z = the terrain). Parked cars stand on the road "
                    "surface. Nothing stands in a house's front walk or driveway mouth. wires: pairs of instance indices (power poles) "
                    "strung pole top to pole top. Every street but Wren Street; footpaths are not dressed.",
            "planHash": tg.plan_hash(),
            "types": TYPES,
            "counts": self.counts(),
            "wires": self.wires,
            "instances": self.rows(),
        }


def dumps(doc):
    """Indented JSON, but one instance per line."""
    rows, wires = doc["instances"], doc["wires"]
    doc["instances"], doc["wires"] = "@ROWS@", "@WIRES@"
    text = json.dumps(doc, indent=1, ensure_ascii=False) + "\n"
    doc["instances"], doc["wires"] = rows, wires
    text = text.replace('"@WIRES@"', json.dumps(wires, separators=(",", ":")))
    return text.replace('"@ROWS@"', "[\n  " + ",\n  ".join(json.dumps(r, ensure_ascii=False) for r in rows) + "\n ]")


def build(gen=None):
    return StreetDress(gen or tg.generate()).run()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(tg.ROOT, "SourceArt", "Town", "Generated"))
    ap.add_argument("--check", action="store_true", help="fail if Data/Town/street_dressing.json would change")
    ap.add_argument("--meshes-only", action="store_true", help="write the .glb files, leave Data/Town alone")
    args = ap.parse_args(argv)
    b = build()
    text = dumps(b.doc())
    if args.check:
        try:
            with open(DATA_OUT, encoding="utf-8") as f:
                current = f.read().replace("\r\n", "\n")
        except OSError:
            current = None
        if current != text:
            print("Data/Town/street_dressing.json is stale: run SourceArt/Town/Tools/streetdress.py")
            return 1
        print("street_dressing.json current: %d instances" % len(b.instances))
        return 0
    if not args.meshes_only:
        with open(DATA_OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    os.makedirs(args.out, exist_ok=True)
    for did, mesh in sorted(b.meshes.items()):
        path = os.path.join(args.out, mesh.name + ".glb")
        tm.write_glb(mesh, path, {"planHash": tg.plan_hash(), "district": did})
        print("%s: %d triangles" % (path, mesh.triangle_count()))
    print("%s: %d instances %s" % (DATA_OUT, len(b.instances), b.counts()))
    for typ, why in b.skipped:
        print("  skipped %s: %s" % (typ, why))
    return 0


if __name__ == "__main__":
    sys.exit(main())
