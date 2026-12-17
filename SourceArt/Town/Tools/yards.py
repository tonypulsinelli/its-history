#!/usr/bin/env python3
"""Yards for Marrow Falls' house lots (Town studio): the PCG "Parcel" graph's grey box.

For every House lot outside Wren Street (Docs/TownPlan.md, "Lots and parcels"):

  * Sim lots: a front walk from the door to the street's sidewalk (or verge) edge, a mailbox
    at its street end, a driveway beside the house on a side picked by a hash of the address
    (left out on about a quarter of the lots), and a few back-yard props: swing set,
    clothesline, garden bed, and a car on the driveway.
  * All house lots, sim and reserve: fence segments (2.5 m) along the parcel's side and back
    edges, each on its own ground. Picket on the East Slope and the Bluff (which also close
    the front, with gaps at the walk and the driveway), chain-link on the Flats and in the
    outskirts, none downtown. A side shared with a neighbouring fenced parcel is fenced once,
    by one of the two. Reserve lots keep clear of the garages and sheds districts.py builds.

Writes Data/Town/yard_dressing.json (one instance per line: [type, x_cm, y_cm, z_cm, yaw_deg,
lot address, district]; yaw points the type's local +X) and one merged mesh per district,
SM_ITH_Town_Yard_<District>.glb. Nothing goes in Wren's box, on a road or sidewalk (except
where a walk or driveway meets it), in a building footprint (+0.5 m), in the river, the
cemetery, the school field's graded pad or the Falls' place volume. Z is the terrain's, except
walks and driveways (their run's profile, ramping up to a higher sidewalk) and yard cars (on
their driveway).

Units and axes as townmesh.py (glTF metres, UE (X, Y, Z) -> glTF (X, Z, Y)); pivot at the
world origin. Pure Python, deterministic (hashlib, never `random`).

Run:  python3 SourceArt/Town/Tools/yards.py [--out DIR]   (writes the JSON and the .glb files)
      python3 SourceArt/Town/Tools/yards.py --check       (fails if yard_dressing.json is stale)
"""
import argparse
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import towngen as tg  # noqa: E402
import townmesh as tm  # noqa: E402
import districts as dist  # noqa: E402
from landmarks import box, dist_point_segment  # noqa: E402

CM = 100.0
DATA_OUT = os.path.join(tg.ROOT, "Data", "Town", "yard_dressing.json")
LANDMARKS = os.path.join(tg.ROOT, "Data", "Town", "landmarks.json")
STREET_DRESSING = os.path.join(tg.ROOT, "Data", "Town", "street_dressing.json")
STREET_CLEAR = 0.2       # m kept between yard pieces and street furniture
RAMP_GRADE = 0.2         # rise per metre where a walk or driveway climbs to a higher sidewalk
SLAB = 0.04              # m: walk and driveway thickness above the profile
RUN_STEP = 0.6           # m between a walk's or driveway's mesh cross-sections
MESH_PREFIX = "SM_ITH_Town_Yard_"
WREN_BOX = dist.WREN_BOX

FENCE_LEN = 2.5          # m per fence segment
FENCE_INSET = 0.15       # m inside the parcel edge
WALK_W, WALK_STEP = 1.2, 2.4
DRIVE_STEP = 2.4
DRIVE_W = 2.4
FOOT_CLEAR = 0.55        # m from a building footprint (rule: 0.5)
ROAD_CLEAR = 0.1         # m beyond the sidewalk edge
GAP_CLEAR = 0.3          # m between a fence and a walk, driveway or mailbox
BURY = 0.25              # m below the lowest ground under a piece

FENCE_STYLE = {"east_slope": "fence_picket", "bluff": "fence_picket",
               "the_flats": "fence_chain", "outskirts": "fence_chain", "downtown": None}
FRONT_FENCE = {"fence_picket"}

TYPES = {
    "fence_picket": {"footprint_cm": [250, 8], "height_cm": 100,
                     "note": "Picket panel; local X along the fence, post at its -X end. Segments are 2.5 m; "
                             "a run's last one is pulled back to end on the corner, so it may overlap the one "
                             "before. No decay replacement (wear dresses the yard around it)."},
    "fence_chain": {"footprint_cm": [250, 5], "height_cm": 120,
                        "note": "Chain-link panel; local X along the fence, post at its -X end. 2.5 m segments as "
                                "fence_picket. No decay replacement."},
    "walk_slab": {"footprint_cm": [120, 240], "height_cm": 4,
                  "note": "Front walk, door to sidewalk edge; local X across the walk. z is the ribbon's centre line at the slab's middle, straight between its two ends (less 4 cm); fields 8 and 9 are rise_x_deg and rise_y_deg (the angles that raise local +X and local +Y; map them to a Rotator with care); field 10 is base_cm, the lowest ground under it, for a kerb or plinth where it ramps above the yard. A walk's last slab is pulled back to end at the door, so it may overlap the one before. Decay dresses it as 'paths' (weeds_cracks, "
                          "crack_decals); nothing replaces it."},
    "drive_slab": {"footprint_cm": [240, 240], "height_cm": 4,
                   "note": "Driveway, sidewalk edge to the back of the house; local X across it; z, rise and base fields as walk_slab; last slab pulled back as walk_slab. Decay dresses it as 'paths' "
                           "(weeds_cracks, crack_decals); nothing replaces it."},
    "mailbox": {"footprint_cm": [45, 25], "height_cm": 120,
                "note": "z is the walk's top beside it; field 8 is base_cm, the lowest ground under it: the post runs down to it. At the street end of the walk; local +X (its door) faces the street. No decay replacement."},
    "swing_set": {"footprint_cm": [350, 200], "height_cm": 220,
                  "note": "Back yard. Hide it with lived_in_props as that fades out (Wear 55..70)."},
    "clothesline": {"footprint_cm": [500, 30], "height_cm": 200,
                    "note": "Back yard, two T-posts. No decay replacement."},
    "garden_bed": {"footprint_cm": [300, 120], "height_cm": 35,
                   "note": "Back yard, by the back fence. flowers_kept dresses it while kept; shrubs_overgrown "
                           "replaces it from Wear 40."},
    "car": {"footprint_cm": [460, 180], "height_cm": 145,
            "note": "A hint only, not in the baked mesh: Vehicles (Libs/Vehicles) parks the real fleet at runtime. On the driveway, nose (local +X) to the street; z is the driveway's top under it; fields 8 and 9 are rise_x_deg (raises the nose) and rise_y_deg (raises local +Y), as walk_slab. junk_car (car_on_blocks_80s) replaces it "
                    "from Wear 45."},
}

SLOTS = {
    "Picket":    {"base": [0.78, 0.77, 0.72], "rough": 0.7},
    "ChainLink": {"base": [0.50, 0.51, 0.52], "rough": 0.5, "alpha": 0.45},
    "Concrete":  {"base": [0.52, 0.51, 0.48], "rough": 0.9},
    "Asphalt":   {"base": [0.08, 0.08, 0.085], "rough": 0.85},
    "Metal":     {"base": [0.20, 0.21, 0.22], "rough": 0.5},
    "Wood":      {"base": [0.30, 0.22, 0.15], "rough": 0.8},
    "Soil":      {"base": [0.16, 0.11, 0.07], "rough": 1.0},
    "CarBody":   {"base": [0.35, 0.10, 0.08], "rough": 0.4},
    "Glass":     {"base": [0.05, 0.07, 0.08], "rough": 0.1},
}
for _k, _v in SLOTS.items():
    tm.SLOTS.setdefault(_k, _v)

# TWN-16: the yard is Town's: walks and driveways, fences, house mailboxes and back-yard props
# (World's runtime lot layer has no picket fences, house mailboxes, swing sets, clotheslines or
# garden beds; it adds bins, bikes and hoops, and World leaves lot fences to Town). Only the cars
# are not baked: Vehicles parks the fleet; their rows stay as spot hints.
BAKED_SLOTS = ("Concrete", "Asphalt", "Picket", "ChainLink", "Metal", "Wood", "Soil")

pick = dist.pick
GRID = 20.0


def mesh_name(district):
    return MESH_PREFIX + dist.Districts.mesh_name(district)[len("SM_ITH_Town_District_"):]


def frame(yaw):
    a = math.radians(yaw)
    return (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))


def points_of(b):
    """Corners, edge midpoints and centre of a tg.Box."""
    cs = b.corners()
    mids = [((cs[i][0] + cs[(i + 1) % 4][0]) / 2, (cs[i][1] + cs[(i + 1) % 4][1]) / 2) for i in range(4)]
    return cs + mids + [b.c]


def drive_side(address):
    """+1 or -1: which side of the house (lot-local X) a driveway goes."""
    return 1 if pick(address + "|drive_side", 2) else -1


def drive_axis(lot):
    """Lot-local X of the driveway's centre line, or None if the lot gets none (a quarter
    don't, by hash) or it won't fit the parcel. streetdress keeps the mouth clear with it."""
    if pick(lot["address"] + "|drive", 4) == 0:
        return None
    yaw = lot["transform"]["yaw"]
    u, v = frame(yaw)
    loc = lot["transform"]["location"]
    pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
    dxc, dyc = (pc[0] - loc[0]) / CM, (pc[1] - loc[1]) / CM
    px, hx = dxc * u[0] + dyc * u[1], ps[0] / 200.0
    dx = drive_side(lot["address"]) * (lot["footprint"][0] / 200.0 + FOOT_CLEAR + 0.02 + DRIVE_W / 2)
    return dx if abs(dx - px) + DRIVE_W / 2 <= hx - 0.05 else None


def slanted_box(m, slot, W, lx, ly, sx, sy, corners, z0, z1):
    """A box on a tilted base: centre (lx, ly) in a lot frame W, size sx (local X) by sy
    (local Y); corners are the base heights at (-,-), (+,-), (+,+), (-,+); it spans z0..z1
    above them. Cars on driveways and sloped roads."""
    pts = [W(lx + a * sx / 2, ly + b * sy / 2) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    lo = [(p[0], p[1], c + z0) for p, c in zip(pts, corners)]
    hi = [(p[0], p[1], c + z1) for p, c in zip(pts, corners)]
    cx = sum(p[0] for p in pts) / 4
    cy = sum(p[1] for p in pts) / 4
    for i in range(4):
        j = (i + 1) % 4
        mid = ((pts[i][0] + pts[j][0]) / 2 - cx, (pts[i][1] + pts[j][1]) / 2 - cy, 0.0)
        m.strip(slot, [[lo[i], hi[i]], [lo[j], hi[j]]], [[(0, z0), (0, z1)], [(1, z0), (1, z1)]], mid)
    m.strip(slot, [[hi[0], hi[3]], [hi[1], hi[2]]], [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], (0.0, 0.0, 1.0))


class Grid:
    """Things binned by 20 m cell, so a query only looks nearby."""

    def __init__(self):
        self.cells = {}

    def add(self, item, x0, y0, x1, y1):
        for i in range(int(math.floor(x0 / GRID)), int(math.floor(x1 / GRID)) + 1):
            for j in range(int(math.floor(y0 / GRID)), int(math.floor(y1 / GRID)) + 1):
                self.cells.setdefault((i, j), []).append(item)

    def near(self, b):
        r = b.radius()
        out, seen = [], set()
        for i in range(int(math.floor((b.c[0] - r) / GRID)), int(math.floor((b.c[0] + r) / GRID)) + 1):
            for j in range(int(math.floor((b.c[1] - r) / GRID)), int(math.floor((b.c[1] + r) / GRID)) + 1):
                for it in self.cells.get((i, j), ()):
                    if id(it) not in seen:
                        seen.add(id(it))
                        out.append(it)
        return out


class Yards:
    def __init__(self, gen):
        self.gen = gen
        self.t = gen.terrain
        self.levels = {d["id"]: d for d in gen.outputs()[2]["districts"]}
        self.meshes = {d: tm.Mesh(mesh_name(d)) for d in self.levels}
        self.instances = []      # [type, x, y, z, yaw, address, district] (cm, degrees)
        self.pieces = []         # (type, tg.Box, z0, z1, address) for tests
        self.walks = {}          # address -> (door point, street-end point, street id)
        self.clear = {}          # address -> [tg.Box] the fences keep off (walk, drive, mailbox)
        self.drives = {}
        self.sf = tm.Surface(gen)
        self.fence_cands = []    # (lot, style, centre, yaw, tg.Box) before neighbours share a run
        self.solids()

    # ------------------------------------------------------------------ keep-outs
    def solids(self):
        g = self.gen
        self.foot = Grid()
        for lot in g.lots:
            c, (u, _), fx, fy = self.lot_frame(lot)
            b = tg.Box(c, u, fx / 2, fy / 2, tag=("footprint", lot["address"]))
            r = b.radius() + 1
            self.foot.add(b, c[0] - r, c[1] - r, c[0] + r, c[1] + r)
        # reserve garages and sheds: districts.py's own placement (half sizes already + 0.6 m)
        d = dist.Districts(g)
        for lot in g.lots:
            if lot.get("reserve") and not lot["sim"] and not lot.get("wren_street") and lot["kind"] == "House":
                d.reserve(lot)
        for did, kind, addr, p, half, yaw, _ in d.placed:
            if kind in ("garage", "shed"):
                b = tg.Box(p, frame(yaw)[0], half[0], half[1], tag=(kind, addr))
                r = b.radius() + 1
                self.foot.add(b, p[0] - r, p[1] - r, p[0] + r, p[1] + r)
        self.outbuildings = [(kind, addr, p, half, yaw) for _, kind, addr, p, half, yaw, _ in d.placed
                             if kind in ("garage", "shed")]
        # street furniture (streetdress.py runs first; its JSON is the contract)
        with open(STREET_DRESSING, encoding="utf-8") as f:
            sd = json.load(f)
        for row in sd["instances"]:
            typ, x, y, _, yaw = row[:5]
            fx, fy = sd["types"][typ].get("ground_cm", sd["types"][typ]["footprint_cm"])
            b = tg.Box((x / CM, y / CM), frame(yaw)[0], fx / 200.0 + STREET_CLEAR, fy / 200.0 + STREET_CLEAR,
                       tag=("street", typ))
            r = b.radius() + 1
            self.foot.add(b, b.c[0] - r, b.c[1] - r, b.c[0] + r, b.c[1] + r)
        # roads
        self.roads = Grid()
        self.all_segments = []
        for e in g.roads["edges"]:
            half = e["width"] / 200.0 + e["sidewalk"] / 100.0
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            for a, b in zip(pts, pts[1:]):
                seg = (a, b, half, e["street"])
                self.all_segments.append(seg)
                m = half + 2
                self.roads.add(seg, min(a[0], b[0]) - m, min(a[1], b[1]) - m, max(a[0], b[0]) + m, max(a[1], b[1]) + m)
        # fixed areas: Wren's box, the cemetery parcel, the school's graded pad, the Falls
        self.areas = [tg.Box((0.0, 0.0), (1, 0), WREN_BOX[0], WREN_BOX[1], tag=("wren",))]
        for lot in g.lots:
            if lot["kind"] == "Cemetery":
                pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
                self.areas.append(tg.Box((pc[0] / CM, pc[1] / CM), frame(lot["transform"]["yaw"])[0],
                                         ps[0] / 200.0, ps[1] / 200.0, tag=("cemetery",)))
        for (x0, y0, x1, y1), _, _ in self.t.grading:
            self.areas.append(tg.Box(((x0 + x1) / 2, (y0 + y1) / 2), (1, 0), (x1 - x0) / 2, (y1 - y0) / 2, tag=("grading",)))
        with open(LANDMARKS, encoding="utf-8") as f:
            lm = json.load(f)
        for v in lm["landmarks"].values():
            pv = v.get("placeVolume") if isinstance(v, dict) else None
            if pv:
                self.areas.append(tg.Box((pv["centre"][0] / CM, pv["centre"][1] / CM), frame(pv.get("yaw", 0.0))[0],
                                         pv["size"][0] / 200.0, pv["size"][1] / 200.0, tag=("place",)))

    def road_dist(self, p, b):
        """(distance beyond the sidewalk edge, street) of the nearest road to p."""
        best = (1e9, None)
        for a, q, half, street in self.roads.near(b):
            d = dist_point_segment(p, a, q) - half
            if d < best[0]:
                best = (d, street)
        return best

    def blocked(self, b, own_street=None, door_of=None):
        """Why a piece (tg.Box) may not go there, or None. own_street: a walk or driveway may touch
        that street's sidewalk edge. door_of: a front walk may touch (not enter) its own house."""
        for a in self.areas:
            if b.overlaps(a):
                return a.tag[0]
        for f in self.foot.near(b):
            if f.tag == ("footprint", door_of):
                if b.overlaps(f, -0.01):
                    return "footprint"
            elif b.overlaps(f, FOOT_CLEAR if f.tag[0] == "footprint" else 0.0):
                return f.tag[0]
        for p in points_of(b):
            if own_street is None and self.sf.top(p)[0] is not None:
                return "paving"  # a junction pad, a sidewalk corner: nothing but walks on it
            d, street = self.road_dist(p, b)
            if d < (-0.02 if street == own_street and own_street else ROAD_CLEAR):
                return "road"
            rd, hw = self.t.river_dist(p)
            if rd < hw + 3.0:
                return "river"
            for w in self.t.water:
                cx, cy = w["centre"]
                rx, ry = w["radius"]
                if math.hypot((p[0] - cx) / rx, (p[1] - cy) / ry) < 1.15:
                    return "water"
        return None

    # ------------------------------------------------------------------ helpers
    @staticmethod
    def lot_frame(lot):
        loc, yaw = lot["transform"]["location"], lot["transform"]["yaw"]
        return (loc[0] / CM, loc[1] / CM), frame(yaw), lot["footprint"][0] / CM, lot["footprint"][1] / CM

    def h(self, p):
        return self.t.height(p)

    def footing(self, b):
        zs = [self.h(p) for p in points_of(b)]
        return min(zs), max(zs)

    def emit(self, kind, p, yaw, lot, b, z_at=None, top=None, rise=None, base=None):
        """z_at: the instance's z if not the ground under it; top: the piece's top for the
        test record; rise: (rise_x_deg, rise_y_deg), the angles that raise the piece's local
        +X and +Y, written as fields 8 and 9; base: lowest ground under it (cm, field 10)."""
        x, y = int(round(p[0] * CM)), int(round(p[1] * CM))
        z = self.h((x / CM, y / CM)) if z_at is None else z_at  # the ground under the written point
        lo, hi = self.footing(b)
        row = [kind, x, y, int(round(z * CM)), round(((yaw + 180.0) % 360.0) - 180.0, 1), lot["address"],
               lot["district"]]
        if rise is not None:
            row += [round(rise[0], 1), round(rise[1], 1)]
        if base is not None:
            row.append(int(round(base * CM)))
        self.instances.append(row)
        self.pieces.append((kind, b, lo - BURY, hi if top is None else top, lot["address"]))
        return lo - BURY, hi

    def paved_run(self, m, slot, kind, lot, W, B, yaw, x, width, step, ys, end, slabs):
        """A front walk or driveway from the sidewalk edge (local y ys) to `end`, as one
        continuous ribbon. Each long edge (and the centre line) has its own profile:
        max(the ground there, a ramp up at RAMP_GRADE from the sidewalk's top at that same
        offset, less the slab), so the mouth meets a sloped sidewalk flush at both corners and
        there are no steps along it. Slab instances get the ribbon's mean z over the slab, its
        rise_x/rise_y (the angles raising local +X/+Y) and base. Returns z(lx, ly) of the ribbon's top."""
        cols = (-width / 2, 0.0, width / 2)
        floors = [self.ramp([W(x + dx, ys - d) for d in (0.3, 0.8, 1.5)]) for dx in cols]

        def zc(k, ly):
            g = self.h(W(x + cols[k], ly))
            f = floors[k](ly - ys)
            return (g if f is None else max(g, f - SLAB)) + SLAB

        def top(lx, ly):
            t = min(max((lx - x) / width + 0.5, 0.0), 1.0) * 2.0
            k = min(int(t), 1)
            a, b = zc(k, ly), zc(k + 1, ly)
            return a + (b - a) * (t - k)

        for cy in slabs:
            b = B(x, cy, width, step)
            ya, yb = cy - step / 2, cy + step / 2
            za, zb = zc(1, ya), zc(1, yb)  # the centre line: neighbours meet exactly at their seam
            zl = (zc(0, ya) + zc(0, yb)) / 2
            zr = (zc(2, ya) + zc(2, yb)) / 2
            hi = max(zc(k, y) for k in range(3) for y in (ya, cy, yb))
            self.emit(kind, b.c, yaw, lot, b, z_at=(za + zb) / 2 - SLAB, top=hi,
                      rise=(math.degrees(math.atan2(zr - zl, width)), math.degrees(math.atan2(zb - za, step))),
                      base=self.footing(b)[0])
        # the mesh: rows every RUN_STEP m, sides down below the lowest ground, end caps
        n = max(1, int(math.ceil((end - ys) / RUN_STEP)))
        ys_ = [ys + (end - ys) * i / n for i in range(n + 1)]
        grid = [[(W(x + dx, ly), zc(k, ly)) for k, dx in enumerate(cols)] for ly in ys_]
        low = min(min(self.h(W(x + dx, ly)) for dx in (cols[0], cols[2])) for ly in ys_) - BURY
        rows = [[(p[0], p[1], z) for p, z in row] for row in grid]
        uvs = [[(ly, dx) for dx in cols] for ly in ys_]
        m.strip(slot, rows, uvs, (0.0, 0.0, 1.0))
        u = (W(1.0, 0.0)[0] - W(0.0, 0.0)[0], W(1.0, 0.0)[1] - W(0.0, 0.0)[1])
        v = (-u[1], u[0])
        for side, k in ((-1, 0), (1, 2)):
            srows = [[(row[k][0][0], row[k][0][1], row[k][1]), (row[k][0][0], row[k][0][1], low)] for row in grid]
            suvs = [[(ly, row[k][1]), (ly, low)] for ly, row in zip(ys_, grid)]
            m.strip(slot, srows, suvs, (u[0] * side, u[1] * side, 0.0))
        for r, sgn in ((0, -1), (len(grid) - 1, 1)):
            crows = [[(p[0], p[1], z), (p[0], p[1], low)] for p, z in grid[r]]
            cuvs = [[(dx, z), (dx, low)] for dx, (_, z) in zip(cols, grid[r])]
            m.strip(slot, crows, cuvs, (v[0] * sgn, v[1] * sgn, 0.0))
        return top

    def ramp(self, ends):
        """f(distance from the street end) -> the least height a walk or driveway may have
        there: the paving's top just past its street end (the first of `ends` over paving),
        falling at RAMP_GRADE, so it meets the sidewalk without a step up. None off paving."""
        for end in ends:
            z, _ = self.sf.top(end)
            if z is not None:
                return lambda d: z - RAMP_GRADE * max(d, 0.0)
        return lambda d: None

    # ------------------------------------------------------------------ one lot
    def lot(self, lot):
        c, (u, v), fx, fy = self.lot_frame(lot)
        yaw = lot["transform"]["yaw"]
        m = self.meshes[lot["district"]]
        pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
        pcx, pcy = pc[0] / CM - c[0], pc[1] / CM - c[1]
        px, py = pcx * u[0] + pcy * u[1], pcx * v[0] + pcy * v[1]  # parcel centre, building frame
        hx, hy = ps[0] / 200.0, ps[1] / 200.0
        x0, x1, yf, yb = px - hx, px + hx, py - hy, py + hy

        def W(lx, ly):
            return (c[0] + u[0] * lx + v[0] * ly, c[1] + u[1] * lx + v[1] * ly)

        def B(lx, ly, sx, sy, rot=False):
            return tg.Box(W(lx, ly), v if rot else u, sx / 2, sy / 2)

        addr = lot["address"]
        clear = self.clear.setdefault(addr, [])
        if lot["sim"]:
            # the street edge straight out from the door: bisect along local -Y
            street = lot["street"]
            near_edges = [(a, q, half) for a, q, half, s in self.all_segments if s == street]

            def beyond(ly):
                p = W(0.0, ly)
                return min(dist_point_segment(p, a, q) - half for a, q, half in near_edges)
            lo_y, hi_y = yf - 3.0, -fy / 2
            if beyond(lo_y) > 0:
                lo_y = yf - 10.0
            for _ in range(40):
                mid = (lo_y + hi_y) / 2
                if beyond(mid) > 0:
                    hi_y = mid
                else:
                    lo_y = mid
            ys = hi_y  # local y of the sidewalk edge in front of the door
            door = -fy / 2
            # front walk
            walk = []
            L = door - ys
            n = max(1, int(math.ceil(L / WALK_STEP - 1e-9)))
            for i in range(n):
                cy = ys + WALK_STEP / 2 + i * WALK_STEP if i < n - 1 else door - WALK_STEP / 2
                walk.append(cy)
            ok = all(self.blocked(B(0.0, cy, WALK_W, WALK_STEP), street, addr) is None for cy in walk)
            if ok:
                walk_top = self.paved_run(m, "Concrete", "walk_slab", lot, W, B, yaw, 0.0, WALK_W, WALK_STEP, ys, door,
                                          walk)
                self.walks[addr] = (W(0.0, door), W(0.0, ys), street)
                clear.append(B(0.0, (ys + door) / 2, WALK_W, door - ys))
            # driveway beside the house
            side = drive_side(addr)
            car = None
            dx = drive_axis(lot)
            if dx is not None:
                for _once in (0,):
                    end = fy / 2
                    L = end - ys
                    n = max(1, int(math.ceil(L / DRIVE_STEP - 1e-9)))
                    slabs = [ys + DRIVE_STEP / 2 + i * DRIVE_STEP if i < n - 1 else end - DRIVE_STEP / 2 for i in range(n)]
                    if all(self.blocked(B(dx, cy, DRIVE_W, DRIVE_STEP), street) is None for cy in slabs):
                        drive_z = self.paved_run(m, "Asphalt", "drive_slab", lot, W, B, yaw, dx, DRIVE_W, DRIVE_STEP,
                                                 ys, end, slabs)
                        clear.append(B(dx, (ys + end) / 2, DRIVE_W, end - ys))
                        self.drives[addr] = (W(dx, ys), W(dx, end))
                        car = dx
            # mailbox at the street end of the walk, on the side away from the driveway
            if addr in self.walks:
                for mx in (-side * (WALK_W / 2 + 0.45), side * (WALK_W / 2 + 0.45)):
                    b = B(mx, yf + 0.55, 0.45, 0.25, rot=True)
                    if self.blocked(b) is None:
                        # at the height of the walk beside it (a raised walk lifts it; the post runs down)
                        zm = max(self.h(b.c), walk_top(0.0, yf + 0.55) - SLAB)
                        z0, _ = self.emit("mailbox", b.c, yaw - 90.0, lot, b, z_at=zm, base=self.footing(b)[0])
                        box(m, "Wood", b.c, (0.1, 0.1), z0, zm + 0.95, yaw=yaw)
                        box(m, "Metal", b.c, (0.25, 0.45), zm + 0.95, zm + 1.2, yaw=yaw)
                        clear.append(b)
                        break
            # back-yard props
            placed = []
            if car is not None and pick(addr + "|car", 5) < 3:
                b = B(car, 0.0, 4.6, 1.8, rot=True)
                if self.blocked(b) is None:
                    # on its driveway's top, tilted with it: nose (car +X) is local -Y, the street
                    zf, zb = drive_z(car, -2.3), drive_z(car, 2.3)
                    zl, zr = drive_z(car + 0.9, 0.0), drive_z(car - 0.9, 0.0)  # car's +Y (left) is the lot's +X
                    self.emit("car", b.c, yaw - 90.0, lot, b, z_at=(zf + zb) / 2,
                              rise=(math.degrees(math.atan2(zf - zb, 4.6)), math.degrees(math.atan2(zl - zr, 1.8))))
                    # No grey box: Vehicles parks the town's real fleet here at runtime (they
                    # drive off and age across lives). The row stays as a spot hint.
                    placed.append(b)
            by0, by1 = fy / 2 + 1.5, yb - 1.0
            bx = hx - 1.5
            props = (("garden_bed", 5, 3, (3.0, 1.2), [(px - bx / 2, by1 - 1.0), (px + bx / 2, by1 - 1.0), (px, by1 - 1.0)]),
                     ("clothesline", 2, 1, (5.0, 0.3), [(px, (by0 + by1) / 2), (px - bx / 3, (by0 + by1) / 2), (px + bx / 3, (by0 + by1) / 2)]),
                     ("swing_set", 20, 7, (3.5, 2.0), [(px + bx / 2, by0 + 2.0), (px - bx / 2, by0 + 2.0), (px, by0 + 2.5)]))
            for kind, mod, keep, size, spots in props:
                if pick(addr + "|" + kind, mod) >= keep:
                    continue
                k0 = pick(addr + "|" + kind + "|spot", len(spots))
                for k in range(len(spots)):
                    sx_, sy_ = spots[(k0 + k) % len(spots)]
                    if sy_ - size[1] / 2 < fy / 2 + 1.0 or sy_ + size[1] / 2 > yb - 0.5:
                        continue
                    if abs(sx_ - px) + size[0] / 2 > hx - 0.6:
                        continue
                    b = B(sx_, sy_, size[0], size[1])
                    if self.blocked(b) or any(b.overlaps(o, 0.5) for o in placed):
                        continue
                    z0, z1 = self.emit(kind, b.c, yaw, lot, b)
                    self.prop_mesh(m, kind, W, sx_, sy_, size, z0, z1, yaw)
                    placed.append(b)
                    break
            clear.extend(placed)

        # fences
        style = FENCE_STYLE.get(lot["district"])
        if not style:
            return
        i = FENCE_INSET
        # picket closes the front yard too; chain-link fences the back yard, from the house's front line
        ys0 = yf + i if style in FRONT_FENCE else -fy / 2
        runs = [((x0 + i, ys0), (x0 + i, yb - i)), ((x1 - i, ys0), (x1 - i, yb - i)),
                ((x0 + i, yb - i), (x1 - i, yb - i))]
        if style in FRONT_FENCE:
            runs.append(((x0 + i, yf + i), (x1 - i, yf + i)))
        thick = TYPES[style]["footprint_cm"][1] / CM
        for a, b_ in runs:
            L = math.hypot(b_[0] - a[0], b_[1] - a[1])
            if L < FENCE_LEN:
                continue
            d = ((b_[0] - a[0]) / L, (b_[1] - a[1]) / L)
            n = int(math.ceil(L / FENCE_LEN - 1e-9))
            ryaw = yaw + math.degrees(math.atan2(d[1], d[0]))
            for k in range(n):
                s0 = min(k * FENCE_LEN, L - FENCE_LEN)
                lx, ly = a[0] + d[0] * (s0 + FENCE_LEN / 2), a[1] + d[1] * (s0 + FENCE_LEN / 2)
                p = W(lx, ly)
                fb = tg.Box(p, frame(ryaw)[0], FENCE_LEN / 2, thick / 2)
                if any(fb.overlaps(o, GAP_CLEAR) for o in clear) or self.blocked(fb):
                    continue
                self.fence_cands.append((lot, style, p, ryaw, fb))

    def fences(self):
        """Emit the fence candidates. A run shared with a neighbour (its fence within 1.6 m,
        parallel and level with this one) is fenced once, by the lot whose address sorts first."""
        kept = Grid()
        order = sorted(range(len(self.fence_cands)), key=lambda k: (self.fence_cands[k][0]["address"], k))
        keep = set()
        for k in order:
            lot, style, p, ryaw, fb = self.fence_cands[k]
            dup = False
            for o_lot, o in kept.near(fb):
                if o_lot is lot or abs(o.u[0] * fb.u[0] + o.u[1] * fb.u[1]) < 0.95:
                    continue
                d = (o.c[0] - p[0], o.c[1] - p[1])
                if abs(d[0] * fb.u[0] + d[1] * fb.u[1]) < 1.6 and abs(d[0] * fb.v[0] + d[1] * fb.v[1]) < 1.6:
                    dup = True
                    break
            if not dup:
                keep.add(k)
                kept.add((lot, fb), p[0] - 2, p[1] - 2, p[0] + 2, p[1] + 2)
        for k, (lot, style, p, ryaw, fb) in enumerate(self.fence_cands):
            if k not in keep:
                continue
            m = self.meshes[lot["district"]]
            H = TYPES[style]["height_cm"] / CM
            z0, z1 = self.emit(style, p, ryaw, lot, fb)
            box(m, "Picket" if style == "fence_picket" else "ChainLink", p, (FENCE_LEN, fb.hv * 2), z0, self.h(p) + H, yaw=ryaw)
            ps_ = (p[0] - fb.u[0] * (FENCE_LEN / 2 - 0.06), p[1] - fb.u[1] * (FENCE_LEN / 2 - 0.06))
            box(m, "Picket" if style == "fence_picket" else "Metal", ps_, (0.1, 0.1), self.h(ps_) - BURY,
                self.h(ps_) + H + 0.12, yaw=ryaw)

    def prop_mesh(self, m, kind, W, x, y, size, z0, z1, yaw):
        g = z1  # top of the ground under it
        if kind == "garden_bed":
            box(m, "Wood", W(x, y), size, z0, g + 0.35, yaw=yaw)
            box(m, "Soil", W(x, y), (size[0] - 0.2, size[1] - 0.2), g + 0.35, g + 0.37, yaw=yaw)
        elif kind == "clothesline":
            for sx in (-1, 1):
                p = W(x + sx * (size[0] / 2 - 0.05), y)
                box(m, "Metal", p, (0.08, 0.08), self.h(p) - BURY, g + 2.0, yaw=yaw)
                box(m, "Metal", p, (0.06, 0.9), g + 1.9, g + 1.96, yaw=yaw)
            box(m, "Metal", W(x, y), (size[0], 0.02), g + 1.9, g + 1.92, yaw=yaw)
        elif kind == "swing_set":
            for sx in (-1, 1):
                for sy in (-1, 1):
                    p = W(x + sx * (size[0] / 2 - 0.1), y + sy * (size[1] / 2 - 0.1))
                    box(m, "Metal", p, (0.08, 0.08), self.h(p) - BURY, g + 2.2, yaw=yaw)
            box(m, "Metal", W(x, y), (size[0], 0.1), g + 2.1, g + 2.2, yaw=yaw)
            for sx in (-0.6, 0.6):
                box(m, "Wood", W(x + sx, y), (0.45, 0.2), g + 0.45, g + 0.5, yaw=yaw)

    def run(self):
        houses = [l for l in self.gen.lots if l["kind"] == "House" and not l.get("wren_street")]
        for lot in houses:
            self.lot(lot)
        self.fences()
        for m in self.meshes.values():  # everything but the cars (TWN-16)
            m.slots = {k: v for k, v in m.slots.items() if k in BAKED_SLOTS}
        return self

    # ------------------------------------------------------------------ output
    def counts(self):
        out = {}
        for i in self.instances:
            out[i[0]] = out.get(i[0], 0) + 1
        return out

    def doc(self):
        return {
            "schema": 1,
            "credit": "A game by Apoth/TP",
            "_doc": "Generated by SourceArt/Town/Tools/yards.py from town_plan.json (via towngen.py), districts.py and "
                    "landmarks.json; do not edit. Yard dressing for every House lot outside Wren Street: walks, "
                    "driveways, mailboxes, back-yard props on sim lots; fences on sim and reserve lots. One instance "
                    "per row: [type, x_cm, y_cm, z_cm, yaw_deg, lot address, district(, rise_x_deg, rise_y_deg)(, base_cm)]. cm, UE axes (+X "
                    "east, +Y north, Z 0 = Wren Street); z is the terrain at x, y, except walk_slab and drive_slab "
                    "(the run's centre line, straight between the slab's two ends: max of the ground and a ramp up to a higher "
                    "sidewalk, each edge on its own; see the type notes), mailbox (beside its walk's top) and car (on its driveway's "
                    "top, tilted with it); yaw turns the type's "
                    "local +X. The grey "
                    "box is SM_ITH_Town_Yard_<District>.glb at the world origin; the PCG Parcel graph swaps in kit "
                    "meshes by type and applies Data/World/decay_rules.json around them.",
            "planHash": tg.plan_hash(),
            "types": TYPES,
            "instances": self.instances,
        }


def dumps(doc):
    """Indented JSON, but one instance per line."""
    rows = doc["instances"]
    doc["instances"] = "@ROWS@"
    text = json.dumps(doc, indent=1, ensure_ascii=False) + "\n"
    doc["instances"] = rows
    body = ",\n".join(json.dumps(r, ensure_ascii=False, separators=(",", ":")) for r in rows)
    return text.replace('"@ROWS@"', "[\n" + body + "\n ]")


def build(gen=None):
    return Yards(gen or tg.generate()).run()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(tg.ROOT, "SourceArt", "Town", "Generated"))
    ap.add_argument("--check", action="store_true", help="fail if Data/Town/yard_dressing.json would change")
    ap.add_argument("--meshes-only", action="store_true", help="write the .glb files, leave Data/Town alone")
    args = ap.parse_args(argv)
    y = build()
    text = dumps(y.doc())
    if args.check:
        old = open(DATA_OUT, encoding="utf-8").read().replace("\r\n", "\n") if os.path.exists(DATA_OUT) else None
        if old != text:
            print("Data/Town/yard_dressing.json is stale: run SourceArt/Town/Tools/yards.py")
            return 1
        print("yard_dressing.json current: %d instances" % len(y.instances))
        return 0
    if not args.meshes_only:
        with open(DATA_OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    os.makedirs(args.out, exist_ok=True)
    for did, mesh in y.meshes.items():
        if not mesh.triangle_count():
            continue  # nothing there: no empty asset to import
        path = os.path.join(args.out, mesh.name + ".glb")
        tm.write_glb(mesh, path, {"planHash": tg.plan_hash(), "district": did, "level": y.levels[did]["level"]})
        print("%s: %d triangles" % (path, mesh.triangle_count()))
    print("%s: %d instances %s" % (DATA_OUT, len(y.instances), json.dumps(dict(sorted(y.counts().items())))))
    return 0


if __name__ == "__main__":
    sys.exit(main())
