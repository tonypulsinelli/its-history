#!/usr/bin/env python3
"""dressgen -- deterministic street dressing for "It's History" (A game by Apoth/TP).

Reads the town (Data/Town/roads.json, lots.json), the rules
(Data/World/street_dressing.json) and the merged kit (Data/World/kit.json +
module_files) and writes a placement list:

    SourceArt/World/Generated/Dressing/<scope>.json     (gitignored)
    SourceArt/World/Generated/Dressing/<scope>.png      (top-down preview)

Default scope: Wren Street (found by name in roads.json). --all dresses the
whole town; --street "Elm Street" any other street.

Each placement: module id, variant, mesh name, pivot location (cm, UE axes;
the kit pivot is bottom-left-back), rotation [pitch, yaw, roll] deg, scale,
wear bias, tint, fails_below, layer, zone, rule, source road/node/lot, the
ground footprint centre, and an optional 'show' band:
    show.upkeep   = [lo, hi)  town upkeep 0..1 in which the placement exists
    show.lot_wear = [lo, hi)  building Wear 0..100 of its lot
(null = open end). Nothing is evaluated at one upkeep value: the run-down
states are generated next to the kept ones and the dresser (or the runtime)
picks. Determinism: every random draw comes from random.Random seeded with
sha256(seed | ids | rule) -- never Python's hash() -- and every loop runs over
lists or sorted keys.

    python3 SourceArt/World/Tools/dressgen.py            # Wren Street
    python3 SourceArt/World/Tools/dressgen.py --all      # whole town
    python3 SourceArt/World/Tools/dressgen.py --upkeep 0.3 --lot-wear 60   # preview state
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import random
import re
import sys
from typing import Dict, List, Optional, Sequence, Tuple

HERE = os.path.dirname(os.path.abspath(__file__))
WORLDART = os.path.dirname(HERE)
REPO = os.path.abspath(os.path.join(WORLDART, "..", ".."))
DATA_WORLD = os.path.join(REPO, "Data", "World")
DATA_TOWN = os.path.join(REPO, "Data", "Town")
OUT_DIR = os.path.join(WORLDART, "Generated", "Dressing")
RUNTIME_FILE = os.path.join(REPO, "Data", "World", "dressing_town.txt")   # read by Libs/World at runtime
GENERATOR = "ItsHistory dressgen 1.0 (A game by Apoth/TP)"
ROAD_ZONES = ("roadway", "gutter", "parking")   # zones allowed on a carriageway
SOLID_GAP = 15.0                               # cm kept between two solid props
# street trees keep their crowns this far (cm, ground distance) from lamps, signals and utility poles
TALL_CLEAR = 350.0
TALL_MODULES = ("SM_StreetLight_Cobra", "SM_PostLamp_Acorn", "SM_UtilityPole", "SM_TrafficSignalMast")
EPS = 0.5                                      # cm of slack in containment tests

Vec2 = Tuple[float, float]


# ---------------------------------------------------------------------------
# data
# ---------------------------------------------------------------------------
def load_json(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def load_kit(kit_path: Optional[str] = None) -> dict:
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import kitgen  # noqa: E402  (imports kit_*.py builders too; harmless)
    return kitgen.load_kit(kit_path or os.path.join(DATA_WORLD, "kit.json"))


def variant_mesh_name(module_id: str, variant: Optional[str]) -> str:
    """Same rule as kitgen.variant_mesh_name; the plain id is the first variant."""
    if not variant:
        return module_id
    return module_id + "_" + "".join(p.capitalize() for p in variant.split("_"))


def make_rng(*keys) -> random.Random:
    h = hashlib.sha256("|".join(str(k) for k in keys).encode("utf-8")).digest()
    return random.Random(int.from_bytes(h[:8], "big"))


def slug(name: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


# ---------------------------------------------------------------------------
# geometry
# ---------------------------------------------------------------------------
class Polyline:
    """Street centre-line (cm). s = arc length from the first point."""

    def __init__(self, pts: Sequence[Sequence[float]]):
        self.p = [(float(q[0]), float(q[1]), float(q[2]) if len(q) > 2 else 0.0) for q in pts]
        self.cum = [0.0]
        for a, b in zip(self.p, self.p[1:]):
            self.cum.append(self.cum[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
        self.length = self.cum[-1]
        xs = [q[0] for q in self.p]
        ys = [q[1] for q in self.p]
        self.bbox = (min(xs), min(ys), max(xs), max(ys))

    def _seg(self, s: float) -> int:
        s = max(0.0, min(self.length, s))
        for i in range(len(self.p) - 1):
            if s <= self.cum[i + 1] or i == len(self.p) - 2:
                return i
        return len(self.p) - 2

    def at(self, s: float):
        """(x, y, z, angle_deg of the tangent)."""
        i = self._seg(s)
        a, b = self.p[i], self.p[i + 1]
        seg = max(1e-9, self.cum[i + 1] - self.cum[i])
        t = max(0.0, min(1.0, (s - self.cum[i]) / seg))
        return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t,
                math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])))

    def offset_point(self, s: float, off: float):
        """Point at station s, `off` cm to the LEFT (negative = right). Returns (x, y, z, tangent deg)."""
        x, y, z, ang = self.at(s)
        a = math.radians(ang)
        return x - math.sin(a) * off, y + math.cos(a) * off, z, ang

    def project(self, x: float, y: float):
        """(distance, s, signed lateral offset; + = left)."""
        best = None
        for i in range(len(self.p) - 1):
            a, b = self.p[i], self.p[i + 1]
            dx, dy = b[0] - a[0], b[1] - a[1]
            ll = dx * dx + dy * dy
            t = 0.0 if ll == 0 else max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / ll))
            qx, qy = a[0] + dx * t, a[1] + dy * t
            d = math.hypot(x - qx, y - qy)
            if best is None or d < best[0]:
                cross = dx * (y - a[1]) - dy * (x - a[0])
                best = (d, self.cum[i] + t * math.sqrt(ll), d if cross >= 0 else -d)
        return best


def rot_axes(pitch: float, yaw: float, roll: float):
    """Unreal FRotator -> world directions of the local X, Y, Z axes."""
    p, y, r = (math.radians(v) for v in (pitch, yaw, roll))
    sp, cp, sy, cy, sr, cr = math.sin(p), math.cos(p), math.sin(y), math.cos(y), math.sin(r), math.cos(r)
    ax = (cp * cy, cp * sy, sp)
    ay = (sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp)
    az = (-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp)
    return ax, ay, az


def rect_corners(cx, cy, hx, hy, yaw_deg) -> List[Vec2]:
    a = math.radians(yaw_deg)
    c, s = math.cos(a), math.sin(a)
    out = []
    for (u, v) in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)):
        out.append((cx + u * c - v * s, cy + u * s + v * c))
    return out


def point_in_convex(pt: Vec2, poly: Sequence[Vec2], eps: float = EPS) -> bool:
    """Strictly inside (by more than eps) a convex polygon of either winding."""
    sign = 0
    n = len(poly)
    for i in range(n):
        ax, ay = poly[i]
        bx, by = poly[(i + 1) % n]
        ex, ey = bx - ax, by - ay
        ln = math.hypot(ex, ey) or 1.0
        cr = (ex * (pt[1] - ay) - ey * (pt[0] - ax)) / ln
        if abs(cr) <= eps:
            return False
        sg = 1 if cr > 0 else -1
        if sign == 0:
            sign = sg
        elif sg != sign:
            return False
    return True


def sample_points(poly: Sequence[Vec2]) -> List[Vec2]:
    """Corners, edge midpoints and centre: enough to test small props against big areas."""
    n = len(poly)
    pts = list(poly)
    pts += [((poly[i][0] + poly[(i + 1) % n][0]) / 2, (poly[i][1] + poly[(i + 1) % n][1]) / 2) for i in range(n)]
    pts.append((sum(p[0] for p in poly) / n, sum(p[1] for p in poly) / n))
    return pts


class Grid:
    """Uniform grid of convex polygons or circles for fast rejection (insertion-ordered, deterministic)."""

    def __init__(self, cell: float = 2000.0):
        self.cell = cell
        self.cells: Dict[Tuple[int, int], List[int]] = {}
        self.items: List = []

    def _keys(self, x0, y0, x1, y1):
        c = self.cell
        for i in range(int(math.floor(x0 / c)), int(math.floor(x1 / c)) + 1):
            for j in range(int(math.floor(y0 / c)), int(math.floor(y1 / c)) + 1):
                yield (i, j)

    def add(self, bbox, item):
        idx = len(self.items)
        self.items.append(item)
        for k in self._keys(*bbox):
            self.cells.setdefault(k, []).append(idx)

    def query(self, x0, y0, x1, y1):
        seen = set()
        out = []
        for k in self._keys(x0, y0, x1, y1):
            for idx in self.cells.get(k, ()):
                if idx not in seen:
                    seen.add(idx)
                    out.append(idx)
        out.sort()
        return [self.items[i] for i in out]


def polys_overlap(a: Sequence[Vec2], b: Sequence[Vec2], gap: float = 0.0) -> bool:
    """Separating-axis test for two convex polygons; `gap` cm of required clearance."""
    for poly in (a, b):
        n = len(poly)
        for i in range(n):
            ex, ey = poly[(i + 1) % n][0] - poly[i][0], poly[(i + 1) % n][1] - poly[i][1]
            ln = math.hypot(ex, ey)
            if ln < 1e-9:
                continue
            nx, ny = -ey / ln, ex / ln
            pa = [q[0] * nx + q[1] * ny for q in a]
            pb = [q[0] * nx + q[1] * ny for q in b]
            if max(pa) + gap <= min(pb) or max(pb) + gap <= min(pa):
                return False
    return True


def poly_bbox(poly):
    xs = [p[0] for p in poly]
    ys = [p[1] for p in poly]
    return (min(xs), min(ys), max(xs), max(ys))


# ---------------------------------------------------------------------------
# town model
# ---------------------------------------------------------------------------
class Town:
    def __init__(self, roads: dict, lots: dict, rules: dict, kit: dict):
        self.roads, self.rules, self.kit = roads, rules, kit
        self.classes = roads["classes"]
        self.nodes = {n["id"]: n for n in roads["nodes"]}
        self.edges = sorted(roads["edges"], key=lambda e: e["id"])
        self.lines = {e["id"]: Polyline(e["shape"]) for e in self.edges}
        self.lots = list(lots["lots"])
        self.modules = {m["id"]: m for m in kit["modules"]}
        self.street_edges: Dict[str, List[dict]] = {}
        for e in self.edges:
            self.street_edges.setdefault(e["street"], []).append(e)
        # carriageways (all non-pedestrian roads)
        self.carriageways = [(self.lines[e["id"]], e["width"] / 2.0, e["id"]) for e in self.edges
                             if not e.get("pedestrianOnly") and not self.classes.get(e["class"], {}).get("pedestrianOnly")]
        # building footprints of every lot
        self.buildings = Grid()
        self.lot_frames = {}
        for lot in self.lots:
            fr = LotFrame(lot)
            self.lot_frames[lot["address"]] = fr
            poly = fr.footprint_world()
            self.buildings.add(poly_bbox(poly), (lot["address"], poly))
        self.driveways = Grid()
        self.driveway_list: List[dict] = []

    # -- queries ----------------------------------------------------------
    def module(self, mid: str) -> dict:
        return self.modules[mid]

    def in_carriageway(self, pt: Vec2, eps: float = EPS) -> Optional[int]:
        for line, hw, eid in self.carriageways:
            x0, y0, x1, y1 = line.bbox
            if pt[0] < x0 - hw or pt[0] > x1 + hw or pt[1] < y0 - hw or pt[1] > y1 + hw:
                continue
            d = line.project(pt[0], pt[1])[0]
            if d < hw - eps:
                return eid
        return None

    def in_building(self, pt: Vec2) -> Optional[str]:
        for addr, poly in self.buildings.query(pt[0], pt[1], pt[0], pt[1]):
            if point_in_convex(pt, poly):
                return addr
        return None

    def in_driveway(self, pt: Vec2) -> Optional[str]:
        for d in self.driveways.query(pt[0], pt[1], pt[0], pt[1]):
            if point_in_convex(pt, d["poly"]):
                return d["lot"]
        return None

    def edge_of_street(self, street: str, x: float, y: float):
        best = None
        for e in self.street_edges.get(street, []):
            d, s, off = self.lines[e["id"]].project(x, y)
            if best is None or d < best[1]:
                best = (e, d, s, off)
        return best

    def class_of(self, e: dict) -> dict:
        return self.classes.get(e["class"], {})

    def incident(self, nid: int):
        """[(edge, unit direction leaving the node, at_start)] sorted by edge id."""
        out = []
        for e in self.edges:
            for at_start in (True, False):
                if (e["from"] if at_start else e["to"]) != nid:
                    continue
                pts = e["shape"]
                a, b = (pts[0], pts[1]) if at_start else (pts[-1], pts[-2])
                dx, dy = b[0] - a[0], b[1] - a[1]
                ln = math.hypot(dx, dy) or 1.0
                out.append((e, (dx / ln, dy / ln), at_start))
        return out

    def node_clear(self, nid: int, edge: dict, corner: bool = True) -> float:
        """Distance from a node, along `edge`, that stays clear of the crossing streets."""
        others = [(e, d) for e, d, _ in self.incident(nid) if e["id"] != edge["id"]]
        if not others:
            return 150.0
        rad = self.rules["junction"]["corner_radius"] if corner else 0.0
        clear = 0.0
        for e, _ in others:
            clear = max(clear, e["width"] / 2.0 + e.get("sidewalk", 0.0))
        return clear + rad


class LotFrame:
    """Lot local frame: X along the frontage, Y into the lot, front door facing -Y."""

    def __init__(self, lot: dict):
        self.lot = lot
        loc = lot["transform"]["location"]
        self.x, self.y, self.z = float(loc[0]), float(loc[1]), float(loc[2]) if len(loc) > 2 else 0.0
        self.yaw = float(lot["transform"].get("yaw", 0.0))
        a = math.radians(self.yaw)
        self.c, self.s = math.cos(a), math.sin(a)
        self.fx, self.fy = (float(v) for v in lot["footprint"])
        pc = lot.get("parcel", {}).get("centre", [self.x, self.y])
        self.pcx, self.pcy = self.to_local(pc[0], pc[1])
        self.pw, self.pd = (float(v) for v in lot.get("parcel", {}).get("size", [self.fx + 100, self.fy + 100]))

    def to_world(self, u: float, v: float) -> Vec2:
        return (self.x + u * self.c - v * self.s, self.y + u * self.s + v * self.c)

    def to_local(self, x: float, y: float) -> Vec2:
        dx, dy = x - self.x, y - self.y
        return (dx * self.c + dy * self.s, -dx * self.s + dy * self.c)

    def footprint_world(self):
        return [self.to_world(u, v) for (u, v) in ((-self.fx / 2, -self.fy / 2), (self.fx / 2, -self.fy / 2),
                                                    (self.fx / 2, self.fy / 2), (-self.fx / 2, self.fy / 2))]

    @property
    def parcel_front(self):
        return self.pcy - self.pd / 2.0

    @property
    def parcel_back(self):
        return self.pcy + self.pd / 2.0

    @property
    def parcel_left(self):
        return self.pcx - self.pw / 2.0

    @property
    def parcel_right(self):
        return self.pcx + self.pw / 2.0


# ---------------------------------------------------------------------------
# the dresser
# ---------------------------------------------------------------------------
class Dresser:
    def __init__(self, town: Town, scope_edges: List[dict], scope_lots: List[dict], scope_nodes: List[int]):
        self.t = town
        self.R = town.rules
        self.seed = self.R.get("seed", "ith")
        self.xs = self.R["cross_section"]
        self.scope_edges = scope_edges
        self.scope_lots = scope_lots
        self.scope_nodes = scope_nodes
        self.placements: List[dict] = []
        self.solids = Grid(1000.0)
        self.reserved: Dict[int, List[Tuple[float, float, int]]] = {}   # edge id -> (s0, s1, side) no-parking
        self.cuts: Dict[int, List[Tuple[float, float, int]]] = {}       # edge id -> driveway curb cuts
        self.hydrants: Dict[int, List[Tuple[float, int]]] = {}
        self.rejected = 0
        up = self.R.get("upkeep", {})
        self.up_missing = up.get("missing", {})
        self.up_tilt = up.get("tilt", {})
        self.up_fail = up.get("fails_below", {})
        self.wear_jitter = float(up.get("wear_jitter", 0.08))

    # -- module geometry ------------------------------------------------------
    def base(self, mid: str, scale=(1.0, 1.0, 1.0)):
        m = self.t.module(mid)
        sx, sy, _ = m["size"]
        b = m.get("base") or [0, 0, sx, sy]
        return ((b[0] + b[2]) / 2.0, (b[1] + b[3]) / 2.0, (b[2] - b[0]) * scale[0], (b[3] - b[1]) * scale[1])

    def across(self, mid: str, face: str) -> float:
        _, _, w, h = self.base(mid)
        return w if face in ("street", "walk") else h

    # -- core placement ---------------------------------------------------------
    def make(self, mid, variant, cx, cy, cz, yaw, rule, zone, source, pitch=0.0, roll=0.0,
             scale=(1.0, 1.0, 1.0), anchor_local=None, extra_bias=0.0, show=None, key=""):
        """Placement whose ground-footprint centre (or `anchor_local`, module cm) sits at (cx, cy, cz)."""
        m = self.t.module(mid)
        if variant is None and m.get("variants"):
            variant = m["variants"][0]
        bcx, bcy, bw, bh = self.base(mid, scale)
        ax, ay, az = rot_axes(pitch, yaw, roll)
        if anchor_local is None:
            anchor_local = (bcx, bcy, 0.0)
        lx, ly, lz = (anchor_local[0] * scale[0], anchor_local[1] * scale[1], anchor_local[2] * scale[2])
        px = cx - (ax[0] * lx + ay[0] * ly + az[0] * lz)
        py = cy - (ax[1] * lx + ay[1] * ly + az[1] * lz)
        pz = cz - (ax[2] * lx + ay[2] * ly + az[2] * lz)
        # ground footprint centre (base centre) in world
        fcx = px + ax[0] * bcx * scale[0] + ay[0] * bcy * scale[1]
        fcy = py + ax[1] * bcx * scale[0] + ay[1] * bcy * scale[1]
        rng = make_rng(self.seed, "inst", key or f"{rule}|{round(cx)}|{round(cy)}")
        bias = float(m.get("age", 0.0)) + extra_bias + (rng.random() * 2.0 - 1.0) * self.wear_jitter
        tint = rng.random()
        p = {
            "module": mid, "variant": variant, "mesh": variant_mesh_name(mid, variant) if m.get("variants") and variant != m["variants"][0] else mid,
            "location": [round(px, 1), round(py, 1), round(pz, 1)],
            "rotation": [round(pitch, 2), round(yaw % 360.0, 2), round(roll, 2)],
            "scale": [round(v, 4) for v in scale],
            "wear_bias": round(max(-1.0, min(1.0, bias)), 3), "tint": round(tint, 3), "fails_below": 0.0,
            "layer": m.get("layer", "furniture"), "zone": zone, "rule": rule, "source": source,
            "centre": [round(fcx, 1), round(fcy, 1)],
        }
        if show:
            p["show"] = show
        p["_poly"] = rect_corners(fcx, fcy, bw / 2.0, bh / 2.0, yaw)
        p["_key"] = key or rule
        return p

    def footprint_ok(self, p, allow_road=False, allow_driveway=False, solid=True, gap=SOLID_GAP) -> bool:
        m = self.t.module(p["module"])
        if m.get("overhead"):
            return True
        poly = p["_poly"]
        pts = sample_points(poly)
        for q in pts:
            if not allow_road and self.t.in_carriageway(q) is not None:
                return False
            if self.t.in_building(q) is not None:
                return False
            if not allow_driveway and self.t.in_driveway(q) is not None:
                return False
        if solid:
            x0, y0, x1, y1 = poly_bbox(poly)
            q = max(30.0, gap + 15.0)
            for other in self.solids.query(x0 - q, y0 - q, x1 + q, y1 + q):
                if polys_overlap(poly, other, gap):
                    return False
        return True

    def commit(self, p, solid=True, upkeep_rules=True):
        if solid:
            self.solids.add(poly_bbox(p["_poly"]), p["_poly"])
        out = self.apply_upkeep(p) if upkeep_rules else [p]
        self.placements.extend(out)
        return out

    def place(self, p, allow_road=False, allow_driveway=False, solid=True, upkeep_rules=True, gap=SOLID_GAP):
        if not self.footprint_ok(p, allow_road, allow_driveway, solid, gap):
            self.rejected += 1
            return None
        return self.commit(p, solid, upkeep_rules)

    # -- upkeep variants -----------------------------------------------------------
    def apply_upkeep(self, p) -> List[dict]:
        mid = p["module"]
        rng = make_rng(self.seed, "upkeep", p["_key"])
        r_missing, r_tilt, r_fail, r_dir, r_deg = (rng.random() for _ in range(5))
        out = [p]
        if mid in self.up_fail.get("modules", []) and r_fail < float(self.up_fail.get("chance", 0)):
            p["fails_below"] = round(float(self.up_fail.get("max", 0.5)) * (0.3 + 0.7 * r_deg), 3)
        if mid in self.up_tilt.get("modules", []) and r_tilt < float(self.up_tilt.get("chance", 0)):
            below = float(self.up_tilt["below"])
            deg = float(self.up_tilt.get("min_deg", 2)) + (float(self.up_tilt.get("max_deg", 6)) - float(self.up_tilt.get("min_deg", 2))) * r_deg
            tilted = self._tilted(p, deg, r_dir)
            _narrow(p, "upkeep", below, None)
            _narrow(tilted, "upkeep", None, below)
            tilted["wear_bias"] = round(min(1.0, p["wear_bias"] + 0.15), 3)
            out.append(tilted)
        if mid in self.up_missing.get("modules", []) and r_missing < float(self.up_missing.get("chance", 0)):
            below = float(self.up_missing["below"])
            for q in out:
                _narrow(q, "upkeep", below, None)
        return out

    def _tilted(self, p, deg, r_dir):
        """Copy of p leaning `deg` about its ground footprint centre."""
        q = {k: (list(v) if isinstance(v, list) else (dict(v) if isinstance(v, dict) else v)) for k, v in p.items()}
        pitch = deg if r_dir < 0.5 else 0.0
        roll = deg if r_dir >= 0.5 else 0.0
        if r_dir < 0.25 or 0.5 <= r_dir < 0.75:
            pitch, roll = -pitch, -roll
        yaw = p["rotation"][1]
        mid = p["module"]
        bcx, bcy, _, _ = self.base(mid, p["scale"])
        ax, ay, az = rot_axes(pitch, yaw, roll)
        cx, cy = p["centre"]
        # base-centre height: the old pivot z
        cz = p["location"][2]
        lx, ly = bcx * p["scale"][0], bcy * p["scale"][1]
        q["location"] = [round(cx - (ax[0] * lx + ay[0] * ly), 1), round(cy - (ax[1] * lx + ay[1] * ly), 1),
                         round(cz - (ax[2] * lx + ay[2] * ly), 1)]
        q["rotation"] = [round(pitch, 2), round(yaw, 2), round(roll, 2)]
        q["rule"] = p["rule"] + ":tilted"
        return q

    # -- street cross-section ------------------------------------------------------
    def lateral(self, e, mid, zone, face) -> Optional[Tuple[float, str]]:
        """Distance of the prop's footprint centre from the curb face (+ = outward), and its zone."""
        sw = float(e.get("sidewalk", 0.0))
        depth = self.across(mid, face)
        curb = float(self.xs["curb_width"]) if self.t.class_of(e).get("curb") else 0.0
        if zone in ("furniture", "frontage") and sw <= 0.0:
            zone = "shoulder"
        if zone == "furniture":
            d0 = curb + float(self.xs.get("furniture_gap", 8))
            if d0 + depth > sw - float(self.xs.get("min_walk", 90)):
                # narrow sidewalks still get slim street furniture (hydrants, lamp bases),
                # leaving at least 40 cm; anything bulkier is skipped
                if depth > 60 or d0 + depth > sw - 40:
                    return None
            return d0 + depth / 2.0, zone
        if zone == "frontage":
            d = sw - float(self.xs.get("frontage_gap", 15)) - depth / 2.0
            if d - depth / 2.0 < curb + 40:
                return None
            return d, zone
        if zone == "gutter":
            return -(depth / 2.0 + 12.0), zone
        if zone == "shoulder":
            return max(sw, 0.0) + float(self.xs.get("no_sidewalk_shoulder", 140)) + depth / 2.0, zone
        raise ValueError(zone)

    def yaw_for(self, tangent_deg, side, face):
        if face == "street":
            return tangent_deg - 90.0 * side
        if face == "walk":
            return tangent_deg + 90.0 * side
        return tangent_deg

    def blocked(self, eid, s, side, half):
        for (a, b, sd) in self.cuts.get(eid, []):
            if sd == side and s + half > a and s - half < b:
                return True
        return False

    def put_side(self, e, mid, variant, s, side, zone, face, rule, key, extra_bias=0.0, show=None,
                 allow_road=False, solid=True, shift=0.0, layer=None):
        line = self.t.lines[e["id"]]
        lat = self.lateral(e, mid, zone, face)
        if lat is None:
            return None
        d, zone = lat
        if self.blocked(e["id"], s, side, self.base(mid)[3] / 2.0 + 60.0):
            return None
        hw = e["width"] / 2.0
        x, y, z, ang = line.offset_point(s, side * (hw + d + shift))
        p = self.make(mid, variant, x, y, z, self.yaw_for(ang, side, face), rule, zone,
                      {"road": e["street"], "edge": e["id"], "s": round(s, 1), "side": "left" if side > 0 else "right"},
                      extra_bias=extra_bias, show=show, key=key)
        if layer:
            p["layer"] = layer
        return self.place(p, allow_road=allow_road or zone in ROAD_ZONES, solid=solid)

    def span(self, e, corner=True):
        line = self.t.lines[e["id"]]
        lo = self.t.node_clear(e["from"], e, corner)
        hi = line.length - self.t.node_clear(e["to"], e, corner)
        return lo, hi

    @staticmethod
    def stations(lo, hi, spacing, phase):
        out = []
        if spacing <= 0 or hi <= lo:
            return out
        s = lo + phase * spacing
        while s <= hi + 1e-6:
            out.append(s)
            s += spacing
        if not out and hi - lo > 0:
            out.append((lo + hi) / 2.0)
        return out

    @staticmethod
    def sides_for(mode, k):
        if mode == "both" or mode == "staggered":
            return [1, -1]
        if mode == "alt":
            return [1 if k % 2 == 0 else -1]
        if mode == "alt_right":
            return [-1 if k % 2 == 0 else 1]
        if mode == "left":
            return [1]
        if mode == "right":
            return [-1]
        raise ValueError(mode)

    # -- passes ------------------------------------------------------------------------
    def plan_driveways(self):
        cfg = self.R["lots"].get("driveway", {})
        kinds = set(cfg.get("kinds", []))
        for lot in self.t.lots:   # town-wide: a neighbour's driveway still blocks the curb
            if lot["kind"] not in kinds or lot.get("reserve"):
                continue
            fr = self.t.lot_frames[lot["address"]]
            hit = self.t.edge_of_street(lot["street"], fr.x, fr.y)
            if hit is None:
                continue
            e, dist, s, off = hit
            hw = e["width"] / 2.0
            left_avail = -fr.fx / 2.0 - fr.parcel_left
            right_avail = fr.parcel_right - fr.fx / 2.0
            opts = [sd for sd, av in ((-1, left_avail), (1, right_avail)) if av >= cfg.get("min_side_yard", 230)]
            if not opts:
                continue
            rng = make_rng(self.seed, "driveway", lot["address"])
            sd = opts[0] if len(opts) == 1 else (opts[0] if rng.random() < 0.5 else opts[1])
            avail = left_avail if sd < 0 else right_avail
            w = min(float(cfg.get("width", 280)), avail - 30.0)
            xc = sd * (fr.fx / 2.0 + 15.0 + w / 2.0)
            y_curb = -(dist - hw)
            y_head = -fr.fy / 2.0 + float(cfg.get("past_front", 550))
            y_head = min(y_head, fr.parcel_back - 50.0)
            corners = [fr.to_world(xc - w / 2, y_curb), fr.to_world(xc + w / 2, y_curb),
                       fr.to_world(xc + w / 2, y_head), fr.to_world(xc - w / 2, y_head)]
            d = {"lot": lot["address"], "poly": corners, "xc": xc, "w": w, "side": sd,
                 "y_curb": y_curb, "y_head": y_head, "edge": e["id"]}
            self.t.driveways.add(poly_bbox(corners), d)
            self.t.driveway_list.append(d)
            line = self.t.lines[e["id"]]
            ss = [line.project(*c)[1] for c in corners[:2]]
            side = 1 if off > 0 else -1
            self.cuts.setdefault(e["id"], []).append((min(ss) - 40.0, max(ss) + 40.0, side))

    def dress_surface(self, e):
        cls = self.t.class_of(e)
        line = self.t.lines[e["id"]]
        hw = e["width"] / 2.0
        sw = float(e.get("sidewalk", 0.0))
        lo, hi = self.span(e, corner=False)
        curb_mid = self.xs.get("curb_module", "SM_Curb")
        slab_mid = self.xs.get("slab_module", "SM_SidewalkSlab")
        curb_w = float(self.xs["curb_width"]) if cls.get("curb") else 0.0
        for side in (1, -1):
            sname = "left" if side > 0 else "right"
            if cls.get("curb") and sw > 0:
                L = self.t.module(curb_mid)["size"][1]
                n = int((hi - lo) // L)
                for k in range(n):
                    s = lo + (k + 0.5) * L
                    if self.blocked(e["id"], s, side, L / 2.0):
                        continue
                    x, y, z, ang = line.offset_point(s, side * (hw + curb_w / 2.0))
                    p = self.make(curb_mid, None, x, y, z, ang - 90.0 * side, "curb", "curb",
                                  {"road": e["street"], "edge": e["id"], "side": sname}, key=f"{e['id']}|curb|{sname}|{k}")
                    self.place(p, solid=False, upkeep_rules=False)
            if cls.get("slabs") and sw - curb_w > 40:
                msx, msy, _ = self.t.module(slab_mid)["size"]
                width = sw - curb_w
                rows = max(1, int(round(width / msx)))
                scx = width / rows / msx
                pitch = float(self.xs.get("slab_pitch", msy))
                n = int((hi - lo) // pitch)
                scy = (hi - lo) / max(1, n) / msy
                for k in range(n):
                    s = lo + (k + 0.5) * (hi - lo) / n
                    for r in range(rows):
                        d = curb_w + (r + 0.5) * width / rows
                        x, y, z, ang = line.offset_point(s, side * (hw + d))
                        p = self.make(slab_mid, None, x, y, z, ang - 90.0 * side, "slab", "sidewalk",
                                      {"road": e["street"], "edge": e["id"], "side": sname},
                                      scale=(scx, scy, 1.0), key=f"{e['id']}|slab|{sname}|{k}|{r}")
                        self.place(p, solid=False, upkeep_rules=False)
        mh = cls.get("manholes")
        if mh:
            for k, s in enumerate(self.stations(lo, hi, mh["spacing"], 0.5)):
                x, y, z, ang = line.offset_point(s, float(mh.get("lane_offset", 0)))
                p = self.make("SM_Manhole", None, x, y, z, ang, "manhole", "roadway",
                              {"road": e["street"], "edge": e["id"]}, key=f"{e['id']}|manhole|{k}")
                self.place(p, allow_road=True, solid=False, upkeep_rules=False)
        sd = cls.get("storm_drains")
        if sd:
            ss = self.stations(lo + 150, hi - 150, sd["spacing"], 0.5)
            if sd.get("at_block_ends"):
                ss = sorted(set([round(lo + 150, 1), round(hi - 150, 1)] + [round(s, 1) for s in ss]))
            for k, s in enumerate(ss):
                for side in (1, -1):
                    if self.blocked(e["id"], s, side, 80):
                        continue
                    # module +X against the curb: face 'walk'
                    x, y, z, ang = line.offset_point(s, side * (hw - 25.0 - 0.5))
                    p = self.make("SM_StormDrain", None, x, y, z, ang + 90.0 * side, "storm_drain", "gutter",
                                  {"road": e["street"], "edge": e["id"]}, key=f"{e['id']}|drain|{k}|{side}")
                    self.place(p, allow_road=True, solid=False, upkeep_rules=False)

    def dress_node(self, nid):
        node = self.t.nodes[nid]
        inc = self.t.incident(nid)
        ctrl = node.get("control")
        jc = self.R["junction_controls"]
        rank = {c: i for i, c in enumerate(jc.get("class_rank", []))}
        src = {"node": nid}
        nx, ny, nz = (float(v) for v in node["location"])
        approaches = [(e, d, st) for e, d, st in inc if not self.t.class_of(e).get("pedestrianOnly")]
        if ctrl in jc and ctrl != "street_names" and len(approaches) >= 2:
            spec = jc[ctrl]
            chosen = approaches
            if spec.get("per") == "stopFor":
                stop_for = node.get("stopFor")
                if stop_for:
                    chosen = [a for a in approaches if a[0]["street"] in stop_for]
                else:
                    top = max(rank.get(a[0]["class"], 0) for a in approaches)
                    chosen = [a for a in approaches if rank.get(a[0]["class"], 0) < top] or approaches
            for e, d, _ in chosen:
                hw = e["width"] / 2.0
                sw = float(e.get("sidewalk", 0.0))
                clear = self.t.node_clear(nid, e, corner=False)
                r = (-d[1], d[0])  # right-hand side of traffic arriving along -d
                mid = spec["module"]
                if mid == "SM_StopSign":
                    dist = clear + 120.0
                    lat = hw + (min(60.0, sw * 0.5) if sw > 0 else 120.0)
                else:  # signal mast on the right-hand curb, arm back over the lanes
                    dist = clear + 90.0
                    lat = hw + (min(70.0, sw * 0.4) if sw > 0 else 150.0)
                x, y = nx + d[0] * dist + r[0] * lat, ny + d[1] * dist + r[1] * lat
                yaw = math.degrees(math.atan2(d[1], d[0]))
                p = self.make(mid, spec.get("variant"), x, y, nz, yaw, f"junction:{ctrl}", "sidewalk",
                              dict(src, approach=e["street"]), key=f"node{nid}|{ctrl}|{e['id']}")
                if self.place(p) is None:   # try a little further back
                    x, y = x + d[0] * 150.0, y + d[1] * 150.0
                    p = self.make(mid, spec.get("variant"), x, y, nz, yaw, f"junction:{ctrl}", "sidewalk",
                                  dict(src, approach=e["street"]), key=f"node{nid}|{ctrl}|{e['id']}")
                    self.place(p)
        # corner sign between the most perpendicular pair of differently named streets
        best = None
        for i, (ea, da, _) in enumerate(approaches):
            for (eb, db, _) in approaches[i + 1:]:
                if ea["street"] == eb["street"]:
                    continue
                cross = abs(da[0] * db[1] - da[1] * db[0])
                if cross > 0.5 and (best is None or cross > best[0] + 1e-9):
                    best = (cross, (ea, da), (eb, db))
        if best is not None and "street_names" in jc:
            (ea, da), (eb, db) = best[1], best[2]
            names = sorted([ea["street"], eb["street"]])
            pa = eb["width"] / 2.0 + max(float(eb.get("sidewalk", 0)) * 0.55, 0) + (0 if eb.get("sidewalk") else 160)
            pb = ea["width"] / 2.0 + max(float(ea.get("sidewalk", 0)) * 0.55, 0) + (0 if ea.get("sidewalk") else 160)
            x, y = nx + da[0] * pa + db[0] * pb, ny + da[1] * pa + db[1] * pb
            yaw = math.degrees(math.atan2(da[1], da[0]))
            p = self.make(jc["street_names"]["module"], None, x, y, nz, yaw, "junction:street_names", "sidewalk",
                          dict(src, streets=names[:2]), key=f"node{nid}|names")
            self.place(p)

    def dress_edge(self, e):
        cls = self.t.class_of(e)
        line = self.t.lines[e["id"]]
        lo, hi = self.span(e)
        if hi - lo < 300:
            return
        eid = e["id"]
        hw = e["width"] / 2.0
        sw = float(e.get("sidewalk", 0.0))
        # bus stops first (they reserve curb space)
        bus = cls.get("bus_stop")
        if bus:
            for k, s in enumerate(self.stations(lo, hi, bus["spacing"], bus.get("phase", 0.5))):
                side = 1 if k % 2 == 0 else -1
                if sw >= bus.get("min_sidewalk", 240):
                    self.put_side(e, bus["shelter"], None, s, side, "frontage", "street", "bus_shelter", f"{eid}|bus|{k}")
                elif bus.get("bench_if_no_shelter"):
                    self.put_side(e, bus["bench_if_no_shelter"], None, s, side, "furniture", "walk", "bus_bench", f"{eid}|busb|{k}")
                self.put_side(e, bus["sign"], None, s + 300.0, side, "furniture", "along", "bus_sign", f"{eid}|bussign|{k}")
                zl = float(bus.get("zone_length", 1500))
                self.reserved.setdefault(eid, []).append((s - zl / 2.0, s + zl / 2.0, side))
        # corner lights (one cobra per block end, right-hand side of the arriving traffic)
        cl = cls.get("corner_lights")
        if cl:
            for k, (s, side) in enumerate(((lo + 120.0, 1), (hi - 120.0, -1))):
                self.put_side(e, cl["module"], None, s, side, "furniture", "street", "corner_light", f"{eid}|clight|{k}")
        lights = cls.get("lights")
        if lights:
            ss = self.stations(lo, hi, lights["spacing"], lights.get("phase", 0.5))
            for k, s in enumerate(ss):
                for side in self.sides_for(lights["side"], k):
                    s2 = s + (lights["spacing"] / 2.0 if lights["side"] == "staggered" and side < 0 else 0.0)
                    if s2 > hi:
                        continue
                    self.put_side(e, lights["module"], None, s2, side, "furniture", lights.get("face", "street"),
                                  "light", f"{eid}|light|{k}|{side}")
        poles = cls.get("poles")
        if poles:
            self.dress_poles(e, poles, lo, hi)
        hyd = cls.get("hydrants")
        if hyd:
            n = max(int(hyd.get("min_per_block", 1)), int((hi - lo) // hyd["spacing"]))
            for k in range(n):
                s = lo + (hi - lo) * (k + 0.5) / n
                side = 1 if k % 2 == 0 else -1
                for shift in (0.0, 250.0, -250.0, 500.0):
                    got = self.put_side(e, "SM_Hydrant", None, s + shift, side, "furniture", "street", "hydrant",
                                        f"{eid}|hydrant|{k}")
                    if got:
                        self.hydrants.setdefault(eid, []).append((s + shift, side))
                        break
        for ri, rule in enumerate(cls.get("furniture", [])):
            self.dress_furniture(e, rule, ri, lo, hi)
        trees = cls.get("trees")
        if trees:
            self.dress_trees(e, trees, lo, hi)

    # -- street trees (WLD-09) ------------------------------------------------------------
    def _ring_clear(self, x, y, r, carriageway=True) -> bool:
        """Centre and 8 points at radius r are off driveways, buildings (and carriageways)."""
        pts = [(x, y)] + [(x + r * math.cos(k * math.pi / 4.0), y + r * math.sin(k * math.pi / 4.0)) for k in range(8)]
        for q in pts:
            if self.t.in_driveway(q) is not None or self.t.in_building(q) is not None:
                return False
            if carriageway and self.t.in_carriageway(q) is not None:
                return False
        return True

    def _clear_of_tall(self, x, y, r) -> bool:
        """Crowns stay out of lamp heads and power lines: no tree within r of a light, signal or pole."""
        r2 = r * r
        for q in self.placements:
            if q["module"] in TALL_MODULES:
                cx, cy = q["centre"]
                if (cx - x) ** 2 + (cy - y) ** 2 < r2:
                    return False
        return True

    def dress_trees(self, e, cfg, lo, hi):
        """Street trees after lights, hydrants, bus stops and furniture, so they fill the gaps between them.
        zone 'furniture': in a tree grate in the sidewalk's furniture zone (needs pit + min_walk);
        zone 'verge': just behind the back of the sidewalk (residential tree lawn / front-yard strip).
        Kept clear of junction sight lines (junction_clear past the corner), driveway curb cuts and
        driveways, bus-stop zones, hydrants (hydrant_clear) and every solid prop (gap)."""
        eid = e["id"]
        line = self.t.lines[eid]
        hw = e["width"] / 2.0
        sw = float(e.get("sidewalk", 0.0))
        curb = float(self.xs["curb_width"]) if self.t.class_of(e).get("curb") else 0.0
        zone = cfg.get("zone", "furniture")
        pit = float(cfg.get("pit", 120))
        if zone == "furniture":
            d = curb + float(self.xs.get("furniture_gap", 8)) + pit / 2.0
            if sw <= 0 or d + pit / 2.0 > sw - float(self.xs.get("min_walk", 90)):
                return
        elif zone == "verge":
            d = max(sw, 0.0) + float(cfg.get("behind_walk", 120))
        else:
            raise ValueError(zone)
        jc = float(cfg.get("junction_clear", 600))
        lo2, hi2 = lo + jc, hi - jc
        pool = self.R["pools"][cfg["pool"]]
        smin, smax = cfg.get("scale", [1.0, 1.0])
        hyd_clear = float(cfg.get("hydrant_clear", 300))
        tall_clear = float(cfg.get("tall_clear", TALL_CLEAR))
        gap = float(cfg.get("gap", 80))
        shifts = cfg.get("shifts", [0, 200, -200, 400, -400])
        spacing = float(cfg["spacing"])
        for k, s in enumerate(self.stations(lo2, hi2, spacing, cfg.get("phase", 0.5))):
            for side in self.sides_for(cfg.get("side", "both"), k):
                s0 = s + (spacing / 2.0 if cfg.get("side") == "staggered" and side < 0 else 0.0)
                rng = make_rng(self.seed, "tree", eid, side, k)
                r_pick, r_scale, r_yaw = rng.random(), rng.random(), rng.random()
                mid = weighted(pool, r_pick)
                sc = round(smin + (smax - smin) * r_scale, 3)
                for shift in shifts:
                    s2 = s0 + float(shift)
                    if not lo2 <= s2 <= hi2:
                        continue
                    if self.blocked(eid, s2, side, pit / 2.0 + 60.0):
                        continue
                    if any(sd == side and a <= s2 <= b for a, b, sd in self.reserved.get(eid, [])):
                        continue
                    if any(sd == side and abs(s2 - hs) < hyd_clear for hs, sd in self.hydrants.get(eid, [])):
                        continue
                    x, y, z, ang = line.offset_point(s2, side * (hw + d))
                    if not self._ring_clear(x, y, pit / 2.0, carriageway=True):
                        continue
                    if not self._clear_of_tall(x, y, tall_clear):
                        continue
                    p = self.make(mid, cfg.get("variant"), x, y, z, ang + 360.0 * r_yaw, "street_tree", zone,
                                  {"road": e["street"], "edge": eid, "s": round(s2, 1),
                                   "side": "left" if side > 0 else "right"},
                                  scale=(sc, sc, sc), key=f"{eid}|tree|{k}|{side}")
                    if self.place(p, gap=gap):
                        break

    def dress_poles(self, e, cfg, lo, hi):
        eid = e["id"]
        line = self.t.lines[eid]
        hw = e["width"] / 2.0
        side = 1 if cfg.get("side", "right") == "left" else -1
        sw = float(e.get("sidewalk", 0.0))
        pole = self.t.module(cfg["module"])
        psx, psy, _ = pole["size"]
        d = float(cfg.get("from_curb", 45)) + (psx / 2.0 if sw > 0 else 0.0)
        if sw <= 0:
            d = float(cfg.get("from_curb", 140))
        prev = None
        count = 0
        for k, s in enumerate(self.stations(lo, hi, cfg["spacing"], cfg.get("phase", 0.5))):
            if self.blocked(eid, s, side, 120):
                s += 200.0
            x, y, z, ang = line.offset_point(s, side * (hw + d))
            p = self.make(cfg["module"], None, x, y, z, ang, "utility_pole", "sidewalk" if sw > 0 else "shoulder",
                          {"road": e["street"], "edge": eid, "s": round(s, 1)}, key=f"{eid}|pole|{k}")
            got = self.place(p)
            if not got:
                prev = None
                continue
            count += 1
            here = (x, y, z, ang, s)
            if cfg.get("transformer") and count % int(cfg.get("transformer_every", 4)) == 0:
                a = math.radians(ang)
                tx, ty = x + math.cos(a) * (psx / 2.0), y + math.sin(a) * (psx / 2.0)
                t = self.make(cfg["transformer"], None, tx, ty, z + 690.0, ang, "transformer", "overhead",
                              {"road": e["street"], "edge": eid}, anchor_local=(0.0, 27.5, 0.0), key=f"{eid}|xfmr|{k}")
                self.place(t, solid=False)
            if prev is not None and cfg.get("span"):
                px_, py_, pz_, _, ps = prev
                L = math.hypot(x - px_, y - py_)
                if L < cfg["spacing"] * 1.7:
                    sm = self.t.module(cfg["span"])
                    ssx, ssy, ssz = sm["size"]
                    a = math.degrees(math.atan2(y - py_, x - px_))
                    sp = self.make(cfg["span"], None, px_, py_, pz_ + 1030.0, a - 90.0, "power_span", "overhead",
                                   {"road": e["street"], "edge": eid}, scale=(1.0, L / ssy, 1.0),
                                   anchor_local=(ssx / 2.0, 0.0, ssz - 1.0), key=f"{eid}|span|{k}")
                    self.place(sp, solid=False, upkeep_rules=False)
            prev = here

    def dress_furniture(self, e, rule, ri, lo, hi):
        eid = e["id"]
        mid = rule["module"]
        var = rule.get("variant")
        face = rule.get("face", "walk")
        zone = rule.get("zone", "furniture")
        name = f"furniture:{mid}"
        bias = float(rule.get("age", 0.0))
        at = rule.get("at")
        if at in ("block_ends", "middle"):
            count = int(rule.get("count", 1))
            gap = float(rule.get("gap", 60))
            w = self.base(mid)[3] if face in ("street", "walk") else self.base(mid)[2]
            sides = self.sides_for(rule.get("side", "both"), 0) if rule.get("side") != "alt" else [1, -1]
            anchors = []
            if at == "block_ends":
                fe = float(rule.get("from_end", 250))
                for side in sides:
                    anchors.append((lo + fe, side, 1))
                    anchors.append((hi - fe, side, -1))
            else:
                for side in sides:
                    anchors.append(((lo + hi) / 2.0, side, 1))
            for ai, (s0, side, direction) in enumerate(anchors):
                for c in range(count):
                    s = s0 + direction * c * (w + gap)
                    if lo <= s <= hi:
                        self.put_side(e, mid, var, s, side, zone, face, name, f"{eid}|f{ri}|{ai}|{c}", extra_bias=bias)
            return
        ss = self.stations(lo, hi, rule["spacing"], rule.get("phase", 0.5))
        for k, s in enumerate(ss):
            for side in self.sides_for(rule.get("side", "alt"), k):
                if self.put_side(e, mid, var, s, side, zone, face, name, f"{eid}|f{ri}|{k}|{side}", extra_bias=bias):
                    continue
                self.put_side(e, mid, var, s + 180.0, side, zone, face, name, f"{eid}|f{ri}|{k}|{side}", extra_bias=bias)

    def dress_parking(self, e):
        cls = self.t.class_of(e)
        pk = cls.get("parking")
        rule = cls.get("parking_rule", "none")
        if not pk or rule == "none":
            return
        eid = e["id"]
        line = self.t.lines[eid]
        hw = e["width"] / 2.0
        extra = float(self.R["junction"].get("no_parking_extra", 500))
        lo = self.t.node_clear(e["from"], e, corner=False) + extra
        hi = line.length - self.t.node_clear(e["to"], e, corner=False) - extra
        sides = [1, -1] if rule == "both" else [1 if pk.get("one_side", "right") == "left" else -1]
        stall = float(pk["stall"])
        d_full, d_zero = float(pk["density_full"]), float(pk["density_zero"])
        pool = self.R["pools"]["cars"]
        for side in sides:
            n = int((hi - lo) // stall)
            for k in range(n):
                s = lo + (k + 0.5) * stall
                rng = make_rng(self.seed, "park", eid, side, k)
                r, r_pick, r_j1, r_j2, r_j3, r_rev = (rng.random() for _ in range(6))
                if r >= d_full:
                    continue
                if self.blocked(eid, s, side, stall / 2.0):
                    continue
                if any(sd == side and a - stall / 2.0 < s < b + stall / 2.0 for a, b, sd in self.reserved.get(eid, [])):
                    continue
                if any(sd == side and abs(s - hs) < 450.0 for hs, sd in self.hydrants.get(eid, [])):
                    continue
                mid = weighted(pool, r_pick)
                msx, msy, _ = self.t.module(mid)["size"]
                show = None
                bias = 0.0
                if r >= d_zero:
                    show = {"upkeep": [round((r - d_zero) / (d_full - d_zero), 3), None]}
                else:
                    bias = 0.2      # there at any upkeep: the car nobody moves
                lat = hw - float(pk.get("lane_width", 240)) / 2.0 + (r_j2 - 0.5) * 20.0
                x, y, z, ang = line.offset_point(s + (r_j1 - 0.5) * 80.0, side * lat)
                yaw = ang + (0.0 if side < 0 else 180.0) + (r_j3 - 0.5) * 4.0
                p = self.make(mid, None, x, y, z, yaw, "parking", "parking",
                              {"road": e["street"], "edge": eid, "s": round(s, 1)}, extra_bias=bias, show=show,
                              key=f"{eid}|park|{side}|{k}")
                self.place(p, allow_road=True)

    def dress_clutter(self, e):
        cls = self.t.class_of(e)
        eid = e["id"]
        lo, hi = self.span(e)
        for ci, c in enumerate(cls.get("clutter", [])):
            below = float(c["upkeep_below"])
            for k, s in enumerate(self.stations(lo, hi, c["spacing"], 0.37)):
                rng = make_rng(self.seed, "clutter", eid, ci, k)
                r_side, r_thr, r_jit = rng.random(), rng.random(), rng.random()
                side = 1 if r_side < 0.5 else -1
                thr = round(below * (0.25 + 0.75 * r_thr), 3)
                s2 = s + (r_jit - 0.5) * c["spacing"] * 0.6
                for j in range(int(c.get("cluster", 1))):
                    self.put_side(e, c["module"], c.get("variant"), s2 + j * 70.0, side, c.get("zone", "furniture"),
                                  c.get("face", "along"), f"clutter:{c['module']}", f"{eid}|c{ci}|{k}|{j}",
                                  extra_bias=0.2, show={"upkeep": [None, thr]}, layer="clutter")

    # -- lots ------------------------------------------------------------------------------
    def lot_rules(self, lot):
        L = self.R["lots"]
        kind = "Reserve" if lot.get("reserve") else lot["kind"]
        rules = list(L["kinds"].get(kind, []))
        if kind == "Workplace":
            rules += L.get("workplaces", {}).get(lot["address"], [])
        return rules

    def dress_lot(self, lot):
        fr = self.t.lot_frames[lot["address"]]
        dw = next((d for d in self.t.driveway_list if d["lot"] == lot["address"]), None)
        hit = self.t.edge_of_street(lot["street"], fr.x, fr.y)
        e = hit[0] if hit else None
        for ri, rule in enumerate(self.lot_rules(lot)):
            rng = make_rng(self.seed, "lot", lot["address"], ri)
            for i in range(int(rule.get("count", 1))):
                if rng.random() >= float(rule.get("chance", 1.0)):
                    continue
                mid = rule["module"]
                if mid.startswith("pool:"):
                    mid = weighted(self.R["pools"][mid[5:]], rng.random())
                mod = self.t.module(mid)
                tree = mod.get("layer") == "trees"
                variant = rule.get("variant") or mod.get("lot_variant")
                show = {"lot_wear": list(rule["lot_wear"])} if rule.get("lot_wear") else None
                if show and show["lot_wear"][1] is not None and show["lot_wear"][1] >= 100:
                    show["lot_wear"][1] = None
                if rule["anchor"] == "side_line":
                    self.lot_fence(lot, fr, dw, rule, ri, rng, show)
                    continue
                for attempt in range(14):
                    spot = self.lot_spot(fr, dw, e, rule["anchor"], mid, rng)
                    if spot is None:
                        break
                    u, v, yaw_local, zone = spot
                    x, y = fr.to_world(u, v)
                    if tree and not self._ring_clear(x, y, float(rule.get("trunk_clear", 120)), carriageway=True):
                        continue
                    p = self.make(mid, variant, x, y, fr.z, fr.yaw + yaw_local, f"lot:{rule['anchor']}",
                                  zone, {"lot": lot["address"], "kind": lot["kind"]},
                                  extra_bias=float(rule.get("wear_bias", 0.0)), show=dict(show) if show else None,
                                  key=f"{lot['address']}|{ri}|{i}")
                    p["layer"] = "trees" if tree else "lot"
                    if self.place(p, allow_driveway=(zone == "driveway"), gap=(80.0 if tree else SOLID_GAP)):
                        break

    def lot_spot(self, fr, dw, e, anchor, mid, rng):
        msx, msy, _ = self.t.module(mid)["size"]
        _, _, bw, bh = self.base(mid)
        r1, r2, r3 = rng.random(), rng.random(), rng.random()
        front_y = -fr.fy / 2.0
        # half extent kept from the house and the parcel edge; trees: 40 % of the crown (it may overhang a bit)
        ext = max(max(bw, bh) / 2.0, 0.4 * float(self.t.module(mid).get("crown", 0.0)))
        if anchor == "driveway":
            if dw is None:
                return None
            y0, y1 = front_y - 150.0, dw["y_head"] - msx / 2.0 - 20.0
            if y1 < y0:
                y1 = y0
            v = y0 + (y1 - y0) * r1
            yaw = 90.0 if r2 < 0.75 else -90.0
            return dw["xc"] + (r3 - 0.5) * 20.0, v, yaw + (r3 - 0.5) * 6.0, "driveway"
        if anchor == "driveway_mouth":
            if dw is None:
                anchor = "front_yard"
            else:
                outer = dw["side"]
                u = dw["xc"] + outer * (dw["w"] / 2.0 + 25.0 + bh / 2.0) * (1 if r3 < 0.7 else -1)
                v = fr.parcel_front + 40.0 + bw / 2.0 + 80.0 * r1
                return u, v, -90.0, "lot"
        if anchor == "driveway_head":
            if dw is None:
                return None
            return dw["xc"] + (r1 - 0.5) * 40.0, dw["y_head"] + bw / 2.0 + 10.0, -90.0, "lot"
        if anchor == "house_side":
            sd = -dw["side"] if dw else (1 if r3 < 0.5 else -1)
            u = sd * (fr.fx / 2.0 + 20.0 + bh / 2.0)
            if not (fr.parcel_left + bh / 2.0 < u < fr.parcel_right - bh / 2.0):
                return None
            v = -fr.fy / 2.0 + 60.0 + (fr.fy - 120.0) * r1
            return u, v, 90.0 * sd + 180.0 * (r2 < 0.5), "lot"
        if anchor == "front_yard":
            v0, v1 = fr.parcel_front + 60.0 + ext, front_y - 50.0 - ext
            if v1 < v0:
                return None
            u0, u1 = fr.parcel_left + 50.0 + ext, fr.parcel_right - 50.0 - ext
            return u0 + (u1 - u0) * r1, v0 + (v1 - v0) * r2, 360.0 * r3, "lot"
        if anchor == "back_yard":
            v0, v1 = fr.fy / 2.0 + 60.0 + ext, fr.parcel_back - 60.0 - ext
            if v1 < v0:
                return None
            u0, u1 = fr.parcel_left + 50.0 + ext, fr.parcel_right - 50.0 - ext
            return u0 + (u1 - u0) * r1, v0 + (v1 - v0) * r2, 90.0 * int(4 * r3), "lot"
        if anchor == "yard":
            m = ext + 50.0
            u0, u1 = fr.parcel_left + m, fr.parcel_right - m
            v0, v1 = fr.parcel_front + m, fr.parcel_back - m
            if u1 < u0 or v1 < v0:
                return None
            return u0 + (u1 - u0) * r1, v0 + (v1 - v0) * r2, 360.0 * r3, "lot"
        if anchor == "frontage":
            if e is None:
                return None
            dist = abs(self.t.lines[e["id"]].project(fr.x, fr.y)[0])
            hw, sw = e["width"] / 2.0, float(e.get("sidewalk", 0.0))
            y_sb = -(dist - hw - sw)         # back of sidewalk, lot local
            if abs(y_sb - fr.parcel_front) > 80.0 or sw < 150.0 or abs(y_sb - front_y) > 150.0:
                # not a zero-setback frontage: use the front yard instead
                return self.lot_spot(fr, dw, e, "front_yard", mid, rng)
            v = y_sb - float(self.xs.get("frontage_gap", 15)) - bw / 2.0
            half = fr.fx / 2.0 - 40.0 - bh / 2.0
            if half < 120:
                return None
            u = (120.0 + (half - 120.0) * r1) * (1 if r2 < 0.5 else -1)   # keep the door (centre) clear
            return u, v, -90.0, "frontage"
        raise ValueError(anchor)

    def lot_fence(self, lot, fr, dw, rule, ri, rng, show):
        mid = rule["module"]
        msx, msy, _ = self.t.module(mid)["size"]
        sd = -dw["side"] if dw else (1 if rng.random() < 0.5 else -1)
        u = (fr.parcel_right - msx / 2.0 - 5.0) if sd > 0 else (fr.parcel_left + msx / 2.0 + 5.0)
        v0, v1 = -fr.fy / 2.0, fr.parcel_back - 10.0
        n = int((v1 - v0) // msy)
        for k in range(n):
            v = v0 + (k + 0.5) * msy
            x, y = fr.to_world(u, v)
            p = self.make(mid, None, x, y, fr.z, fr.yaw, "lot:side_line", "lot",
                          {"lot": lot["address"], "kind": lot["kind"]}, show=dict(show) if show else None,
                          key=f"{lot['address']}|fence|{ri}|{k}")
            p["layer"] = "lot"
            self.place(p, solid=False)

    # -- run -----------------------------------------------------------------------------------
    def run(self):
        self.plan_driveways()
        for e in self.scope_edges:
            if not self.t.class_of(e).get("skip") and not self.R["classes"].get(e["class"], {}).get("skip"):
                self.dress_surface(e)
        for nid in self.scope_nodes:
            self.dress_node(nid)
        for e in self.scope_edges:
            if not self.R["classes"].get(e["class"], {}).get("skip"):
                self.dress_edge(e)
        for lot in self.scope_lots:
            self.dress_lot(lot)
        for e in self.scope_edges:
            if not self.R["classes"].get(e["class"], {}).get("skip"):
                self.dress_parking(e)
        for e in self.scope_edges:
            if not self.R["classes"].get(e["class"], {}).get("skip"):
                self.dress_clutter(e)
        return self.placements


def _narrow(p, key, lo, hi):
    show = p.setdefault("show", {})
    cur = show.get(key, [None, None])
    a, b = cur
    if lo is not None:
        a = lo if a is None else max(a, lo)
    if hi is not None:
        b = hi if b is None else min(b, hi)
    show[key] = [a, b]


def weighted(pool, r):
    total = float(sum(w for _, w in pool))
    acc = 0.0
    for mid, w in pool:
        acc += w / total
        if r < acc:
            return mid
    return pool[-1][0]


# ---------------------------------------------------------------------------
# rule merging: class defaults come from street_dressing.json, the road
# geometry (width, sidewalk, curb, parking) from roads.json.
# ---------------------------------------------------------------------------
def build_town(roads, lots, rules, kit) -> Town:
    t = Town(roads, lots, rules, kit)
    merged = {}
    for cname, cinfo in sorted(roads["classes"].items()):
        c = dict(cinfo)
        c["parking_rule"] = cinfo.get("parking", "none")
        c.pop("parking", None)
        c.update(rules["classes"].get(cname, {}))
        c["curb"] = bool(cinfo.get("curb")) and rules["classes"].get(cname, {}).get("curb", True)
        merged[cname] = c
    t.classes = merged
    return t


def visible(p, upkeep: float, lot_wear: float) -> bool:
    show = p.get("show") or {}
    for key, val in (("upkeep", upkeep), ("lot_wear", lot_wear)):
        band = show.get(key)
        if not band:
            continue
        lo, hi = band
        if lo is not None and val < lo:
            return False
        if hi is not None and val >= hi:
            return False
    return True


def find_street(roads: dict, name: str) -> str:
    want = name.strip().lower()
    for e in roads["edges"]:
        if e.get("name", "").lower() == want or e["street"].lower() == want or slug(e.get("name", "")) == slug(want):
            return e["street"]
    raise SystemExit(f"dressgen: no street named {name!r} in roads.json")


def select_scope(roads: dict, lots: dict, street: Optional[str]):
    edges = sorted(roads["edges"], key=lambda e: e["id"])
    if street is None:
        sel_edges = edges
        sel_lots = list(lots["lots"])
    else:
        sel_edges = [e for e in edges if e["street"] == street]
        sel_lots = [l for l in lots["lots"] if l.get("street") == street
                    or (street == "wren_street" and l.get("wren_street"))]
    nodes = sorted({e["from"] for e in sel_edges} | {e["to"] for e in sel_edges})
    return sel_edges, sel_lots, nodes


def generate(street_name: Optional[str] = "Wren Street", all_town: bool = False, rules_path=None, roads_path=None,
             lots_path=None, kit=None, preview_upkeep=None, preview_wear=None) -> dict:
    rules = load_json(rules_path or os.path.join(DATA_WORLD, "street_dressing.json"))
    roads = load_json(roads_path or os.path.join(DATA_TOWN, "roads.json"))
    lots = load_json(lots_path or os.path.join(DATA_TOWN, "lots.json"))
    kit = kit or load_kit()
    town = build_town(roads, lots, rules, kit)
    street = None if all_town else find_street(roads, street_name or "Wren Street")
    sel_edges, sel_lots, nodes = select_scope(roads, lots, street)
    d = Dresser(town, sel_edges, sel_lots, nodes)
    placements = d.run()
    up = float(rules.get("preview", {}).get("upkeep", 0.7) if preview_upkeep is None else preview_upkeep)
    lw = float(rules.get("preview", {}).get("lot_wear", 15) if preview_wear is None else preview_wear)
    clean = []
    for p in placements:
        q = {k: v for k, v in p.items() if not k.startswith("_")}
        clean.append(q)
    counts, counts_vis = {}, {}
    for q in clean:
        counts[q["module"]] = counts.get(q["module"], 0) + 1
        if visible(q, up, lw):
            counts_vis[q["module"]] = counts_vis.get(q["module"], 0) + 1
    name = "town" if all_town else slug(sel_edges[0].get("name", street)) if sel_edges else slug(street)
    doc = {
        "schema": "its-history/world/dressing@1",
        "credit": "A game by Apoth/TP",
        "generator": GENERATOR,
        "_doc": "GENERATED by SourceArt/World/Tools/dressgen.py from Data/World/street_dressing.json, Data/Town/roads.json and lots.json. Do not edit. location = mesh pivot (kit pivot bottom-left-back), cm, UE axes; rotation = [pitch, yaw, roll] deg; custom data per instance: [wear_bias, tint, fails_below]. show = visibility bands, [lo, hi), null = open.",
        "scope": {"name": name, "street": street, "edges": [e["id"] for e in sel_edges],
                  "nodes": nodes, "lots": [l["address"] for l in sel_lots]},
        "custom_data": ["wear_bias", "tint", "fails_below"],
        "preview": {"upkeep": up, "lot_wear": lw},
        "total": len(clean),
        "visible_at_preview": sum(counts_vis.values()),
        "counts": dict(sorted(counts.items())),
        "counts_at_preview": dict(sorted(counts_vis.items())),
        "driveways": [{"lot": dw["lot"], "poly": [[round(x, 1), round(y, 1)] for x, y in dw["poly"]]}
                      for dw in town.driveway_list
                      if all_town or any(dw["lot"] == l["address"] for l in sel_lots)],
        "placements": clean,
    }
    doc["_town"] = town      # for the preview and tests; stripped before writing
    return doc


def write_doc(doc: dict, out_dir: str) -> str:
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, doc["scope"]["name"] + ".json")
    body = {k: v for k, v in doc.items() if k not in ("_town", "placements")}
    head = json.dumps(body, indent=1, sort_keys=False)
    lines = [json.dumps(p, separators=(",", ":"), sort_keys=True) for p in doc["placements"]]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(head[:-2] + ',\n "placements": [\n  ' + ",\n  ".join(lines) + "\n ]\n}\n")
    return path


RUNTIME_SCHEMA = "ITH dressing 1"


def _num(v, nd):
    """Fixed decimals, no '-0', no exponent: the runtime parser reads plain decimals only."""
    t = f"{float(v):.{nd}f}"
    if "." in t:
        t = t.rstrip("0").rstrip(".")
    return "0" if t in ("-0", "") else t


def _band(b):
    lo, hi = (b or (None, None))
    return ("-" if lo is None else _num(lo, 3)), ("-" if hi is None else _num(hi, 3))


def runtime_text(doc: dict) -> str:
    """The placement list as the compact tab-separated text Libs/World (ItsHistoryWorld::Dressing) reads.

    Lines (tab-separated, '#' = comment):
      mesh <i> <MeshName> <layer>
      lot  <i> <address>
      p <mesh i> x y z pitch yaw roll sx sy sz wear_bias tint fails_below up_lo up_hi lw_lo lw_hi <lot i>
    '-' = open band end / no lot. cm, degrees, UE axes, kit pivot (bottom-left-back), same order as the JSON."""
    ps = doc["placements"]
    meshes, layer_of = [], {}
    for p in ps:
        if p["mesh"] not in layer_of:
            layer_of[p["mesh"]] = p["layer"]
            meshes.append(p["mesh"])
    meshes.sort()
    mi = {m: i for i, m in enumerate(meshes)}
    lots = sorted({p["source"]["lot"] for p in ps if "lot" in p.get("source", {})})
    li = {a: i for i, a in enumerate(lots)}
    out = [f"# {RUNTIME_SCHEMA}\tA game by Apoth/TP\tGENERATED by SourceArt/World/Tools/dressgen.py --runtime; do not edit",
           f"# scope\t{doc['scope']['name']}\tplacements\t{len(ps)}\tpreview_upkeep\t{_num(doc['preview']['upkeep'], 3)}"
           f"\tpreview_lot_wear\t{_num(doc['preview']['lot_wear'], 3)}"]
    out += [f"mesh\t{mi[m]}\t{m}\t{layer_of[m]}" for m in meshes]
    out += [f"lot\t{li[a]}\t{a}" for a in lots]
    for p in ps:
        show = p.get("show") or {}
        ul, uh = _band(show.get("upkeep"))
        wl, wh = _band(show.get("lot_wear"))
        lot = p.get("source", {}).get("lot")
        f = [str(mi[p["mesh"]])] + [_num(v, 1) for v in p["location"]] + [_num(v, 2) for v in p["rotation"]] \
            + [_num(v, 3) for v in p["scale"]] + [_num(p["wear_bias"], 3), _num(p["tint"], 3), _num(p["fails_below"], 3)] \
            + [ul, uh, wl, wh, "-" if lot is None else str(li[lot])]
        out.append("p\t" + "\t".join(f))
    return "\n".join(out) + "\n"


def write_runtime(doc: dict, path: str) -> str:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(runtime_text(doc))
    return path


# ---------------------------------------------------------------------------
# preview
# ---------------------------------------------------------------------------
LAYER_COLOURS = {
    "surface": (205, 199, 186), "lighting": (246, 200, 70), "utility": (122, 86, 58), "traffic": (216, 71, 60),
    "transit": (63, 167, 160), "furniture": (47, 59, 88), "parking": (162, 192, 216), "clutter": (226, 78, 138),
    "lot": (94, 154, 72), "trees": (38, 110, 52),
}


def _hex(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def render_preview(doc: dict, path: str, px_per_cm: Optional[float] = None) -> str:
    from PIL import Image, ImageDraw, ImageFont
    town: Town = doc["_town"]
    tokens = load_json(os.path.join(DATA_WORLD, "art_tokens.json"))["palette"]
    up, lw = doc["preview"]["upkeep"], doc["preview"]["lot_wear"]
    edges = [e for e in town.edges if e["id"] in set(doc["scope"]["edges"])]
    lots = [l for l in town.lots if l["address"] in set(doc["scope"]["lots"])]
    xs, ys = [], []
    for e in edges:
        for q in e["shape"]:
            xs.append(q[0])
            ys.append(q[1])
    for p in doc["placements"]:
        xs.append(p["centre"][0])
        ys.append(p["centre"][1])
    for l in lots:
        for (x, y) in town.lot_frames[l["address"]].footprint_world():
            xs.append(x)
            ys.append(y)
    pad = 600.0
    x0, x1, y0, y1 = min(xs) - pad, max(xs) + pad, min(ys) - pad, max(ys) + pad
    if px_per_cm is None:
        px_per_cm = min(0.2, 9000.0 / max(x1 - x0, y1 - y0))
    W, H = int((x1 - x0) * px_per_cm) + 1, int((y1 - y0) * px_per_cm) + 1
    img = Image.new("RGB", (W, H), _hex(tokens["ground"]["grass"]))
    dr = ImageDraw.Draw(img)

    def P(x, y):
        return ((x - x0) * px_per_cm, (y1 - y) * px_per_cm)   # +Y north = up

    def strip(line, a, b, colour):
        for i in range(len(line.p) - 1):
            p0, p1 = line.p[i], line.p[i + 1]
            ang = math.atan2(p1[1] - p0[1], p1[0] - p0[0])
            nx, ny = -math.sin(ang), math.cos(ang)
            quad = [(p0[0] + nx * a, p0[1] + ny * a), (p1[0] + nx * a, p1[1] + ny * a),
                    (p1[0] + nx * b, p1[1] + ny * b), (p0[0] + nx * b, p0[1] + ny * b)]
            dr.polygon([P(*q) for q in quad], fill=colour)

    near = [e for e in town.edges if not e.get("pedestrianOnly")]
    for e in near:   # every street that touches the picture, so junctions read
        line = town.lines[e["id"]]
        hw, sw = e["width"] / 2.0, float(e.get("sidewalk", 0.0))
        if sw > 0:
            strip(line, hw, hw + sw, _hex(tokens["street"]["sidewalk"]))
            strip(line, -hw - sw, -hw, _hex(tokens["street"]["sidewalk"]))
    for e in near:
        strip(town.lines[e["id"]], -e["width"] / 2.0, e["width"] / 2.0, _hex(tokens["street"]["asphalt"]))
    for dw in town.driveway_list:
        dr.polygon([P(*q) for q in dw["poly"]], fill=_hex(tokens["masonry"]["concrete"]))
    for l in town.lots:
        fr = town.lot_frames[l["address"]]
        par = [fr.to_world(u, v) for (u, v) in ((fr.parcel_left, fr.parcel_front), (fr.parcel_right, fr.parcel_front),
                                                 (fr.parcel_right, fr.parcel_back), (fr.parcel_left, fr.parcel_back))]
        dr.polygon([P(*q) for q in par], outline=(110, 140, 80))
        dr.polygon([P(*q) for q in fr.footprint_world()], fill=_hex(tokens["siding"]["clay"]), outline=(90, 70, 50))
    counts = {}
    order = ["surface", "lot", "parking", "utility", "furniture", "transit", "lighting", "traffic", "clutter", "trees"]
    vis = [p for p in doc["placements"] if visible(p, up, lw)]
    vis.sort(key=lambda p: order.index(p["layer"]) if p["layer"] in order else 99)
    for p in vis:
        counts[p["layer"]] = counts.get(p["layer"], 0) + 1
        m = town.module(p["module"])
        col = LAYER_COLOURS.get(p["layer"], (0, 0, 0))
        if m.get("overhead"):
            if p["module"].startswith("SM_PowerLine"):
                L = m["size"][1] * p["scale"][1]
                a = math.radians(p["rotation"][1] + 90.0)
                cx, cy = p["location"][0], p["location"][1]
                dr.line([P(cx, cy), P(cx + math.cos(a) * L, cy + math.sin(a) * L)], fill=(40, 40, 40), width=1)
            continue
        sx, sy, _ = m["size"]
        b = m.get("base") or [0, 0, sx, sy]
        hx, hy = (b[2] - b[0]) * p["scale"][0] / 2.0, (b[3] - b[1]) * p["scale"][1] / 2.0
        if m.get("crown"):   # trees: the crown as a circle
            rc = float(m["crown"]) * p["scale"][0] / 2.0
            cx, cy = P(p["centre"][0], p["centre"][1])
            dr.ellipse([cx - rc * px_per_cm, cy - rc * px_per_cm, cx + rc * px_per_cm, cy + rc * px_per_cm], outline=col)
        elif p["layer"] != "surface":   # draw the whole silhouette for props, lightly, then the base
            fx = (sx * p["scale"][0]) / 2.0
            fy = (sy * p["scale"][1]) / 2.0
            a = math.radians(p["rotation"][1])
            ccx = p["location"][0] + math.cos(a) * fx - math.sin(a) * fy
            ccy = p["location"][1] + math.sin(a) * fx + math.cos(a) * fy
            dr.polygon([P(*q) for q in rect_corners(ccx, ccy, fx, fy, p["rotation"][1])], outline=col)
        poly = rect_corners(p["centre"][0], p["centre"][1], hx, hy, p["rotation"][1])
        if p["layer"] == "surface":
            dr.polygon([P(*q) for q in poly], outline=(150, 145, 135))
        else:
            dr.polygon([P(*q) for q in poly], fill=col, outline=(20, 20, 20))
    # stack long thin scopes into rows
    aspect = W / float(H)
    k = max(1, int(round(math.sqrt(aspect / 1.4)))) if aspect > 2.5 else 1
    if k > 1:
        cw = int(math.ceil(W / k))
        out = Image.new("RGB", (cw, H * k + 8 * (k - 1)), (250, 247, 240))
        for i in range(k):
            out.paste(img.crop((i * cw, 0, min(W, (i + 1) * cw), H)), (0, i * (H + 8)))
        img = out
    try:
        font = ImageFont.load_default(size=18)
    except TypeError:  # older Pillow
        font = ImageFont.load_default()
    head_h = 30 + 22 * (len(LAYER_COLOURS) // 5 + 1)
    canvas = Image.new("RGB", (max(img.width, 900), img.height + head_h), (250, 247, 240))
    canvas.paste(img, (0, head_h))
    d2 = ImageDraw.Draw(canvas)
    title = (f"It's History -- street dressing: {doc['scope']['name']}  |  upkeep {up:.2f}, lot wear {lw:.0f}  |  "
             f"{doc['visible_at_preview']} visible of {doc['total']} placements  |  A game by Apoth/TP")
    d2.text((8, 6), title, fill=(40, 40, 40), font=font)
    xpos, ypos = 8, 32
    for i, (layer, col) in enumerate(LAYER_COLOURS.items()):
        d2.rectangle([xpos, ypos + 3, xpos + 14, ypos + 17], fill=col, outline=(20, 20, 20))
        d2.text((xpos + 20, ypos), f"{layer} {counts.get(layer, 0)}", fill=(40, 40, 40), font=font)
        xpos += 190
        if (i + 1) % 5 == 0:
            xpos, ypos = 8, ypos + 22
    canvas.save(path, optimize=True)
    return path


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--street", default="Wren Street", help="street name or id (default: Wren Street)")
    ap.add_argument("--all", action="store_true", help="dress the whole town")
    ap.add_argument("--out", default=OUT_DIR)
    ap.add_argument("--rules", default=None)
    ap.add_argument("--upkeep", type=float, default=None, help="preview state: town upkeep 0..1")
    ap.add_argument("--lot-wear", type=float, default=None, help="preview state: building Wear 0..100")
    ap.add_argument("--no-png", action="store_true")
    ap.add_argument("-q", "--quiet", action="store_true")
    ap.add_argument("--runtime", action="store_true",
                    help="also write the whole town's runtime file Data/World/dressing_town.txt (implies --all)")
    ap.add_argument("--check-runtime", action="store_true",
                    help="exit 1 if Data/World/dressing_town.txt is not what the generator makes now")
    args = ap.parse_args(argv)
    if args.check_runtime:
        doc = generate(args.street, True, args.rules)
        want = runtime_text(doc)
        have = open(RUNTIME_FILE, encoding="utf-8").read() if os.path.exists(RUNTIME_FILE) else ""
        print("dressgen: runtime file " + ("current" if have == want else "STALE: run dressgen.py --runtime"))
        return 0 if have == want else 1
    if args.runtime:
        args.all = True
        if args.upkeep is not None or args.lot_wear is not None:
            ap.error("--runtime always uses the rules' preview state; drop --upkeep / --lot-wear")
    doc = generate(args.street, args.all, args.rules, preview_upkeep=args.upkeep, preview_wear=args.lot_wear)
    path = write_doc(doc, args.out)
    if args.runtime:
        print(f"dressgen: runtime -> {write_runtime(doc, RUNTIME_FILE)}")
    png = None
    if not args.no_png:
        png = render_preview(doc, os.path.splitext(path)[0] + ".png")
    print(f"dressgen: {doc['total']} placements ({doc['visible_at_preview']} visible at upkeep "
          f"{doc['preview']['upkeep']}, lot wear {doc['preview']['lot_wear']}) -> {path}" + (f", {png}" if png else ""))
    if not args.quiet:
        for k, v in doc["counts"].items():
            print(f"  {k:28s} {v:5d}  ({doc['counts_at_preview'].get(k, 0)} at preview)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
