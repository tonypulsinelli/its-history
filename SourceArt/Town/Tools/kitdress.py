#!/usr/bin/env python3
"""District buildings from World's modular kit (Town studio, TWN-17). A game by Apoth/TP.

districts.py (TWN-07) gave each district a grey blockout. This replaces the parts of it that
World's building kit (Data/World/kit.json, recipes) can build, so they wear, light and swap
like every other building:

  * Main Street's shopfronts (non-sim Shop lots): the 'storefront' recipe. Four cells wide,
    four or five deep, a 400 cm shop storey (shopfronts and a door), one or two flats above,
    flat roof with a parapet, a sign band and awnings. Walls brick, dark brick, stone or
    painted siding; trim and sign colours from the 80s accents.
  * Reserve parcels: a two-bay garage (2 x 2 cells) or a shed (1 cell, 3/4 height), both
    with a front gable; gardens get World's clipped hedge (SM_Hedge_1x1) along the front
    and sides.
  * St. Agnes: the 'church' recipe. A three-cell nave with lancet sides and a steep gable,
    a four-storey entrance tower (door at its foot) before the nave's front, World's steeple
    on top, steps to Church Lane.

The Undertow, the water tower, the Rivoli, the Falls Mall and the Iron Bridge truss have no
kit recipe yet and stay in the district blockout mesh.

Frames (where each building stands) come from districts.Districts(kit=True), so nothing
moves. Data/Town/kit_buildings.json is the committed contract (one row per building: kind,
lot, district, level, world location and yaw, wear bias); --check keeps it equal to the code.
The module instances are computed by this module (KitDress.instances) at editor time and
placed by SourceArt/Town/Editor/ith_town_kit.py: one HISM actor per
(district, mesh, material set), custom data like World's street dressing
(0 wear bias, 1 tint, 2 fails_below).

Kit conventions (kit.json): cm, module pivot bottom-left-back, facade out of module +X, wall
modules run along module +Y; actor pivot = ground centre, door faces local -Y, so a front
wall row is placed at yaw -90.

Run:  python3 SourceArt/Town/Tools/kitdress.py            (writes Data/Town/kit_buildings.json)
      python3 SourceArt/Town/Tools/kitdress.py --check    (fails if the file is stale)
Pure Python, deterministic.
"""
import argparse
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import towngen as tg  # noqa: E402
import districts as dist  # noqa: E402
from districts import pick  # noqa: E402

CM = 100.0
OUT = os.path.join(tg.ROOT, "Data", "Town", "kit_buildings.json")
KIT_JSON = os.path.join(tg.ROOT, "Data", "World", "kit.json")
KIT_PATH = "/Game/ItsHistory/World/Kit"
MI_PATH = "/Game/ItsHistory/World/Materials"

CELL = 300.0
PLINTH = 40.0
STOREY = 300.0
SHOP_STOREY = 400.0
T = 20.0          # wall module thickness (SM_Wall_*)
LANCET_T = 30.0

# palettes: MI names from World's ith_make_materials.plan_instances
SHOP_WALLS = ("MI_ITH_Wall_Masonry_Brick", "MI_ITH_Wall_Masonry_BrickDark", "MI_ITH_Wall_Masonry_Brick",
              "MI_ITH_Wall_Masonry_Stone", "MI_ITH_Wall_Siding_Cream", "MI_ITH_Wall_Siding_Butter")
TRIMS = ("MI_ITH_Trim_Trim_White", "MI_ITH_Trim_Trim_Forest", "MI_ITH_Trim_Trim_Navy", "MI_ITH_Trim_Trim_Oxblood")
SIGNS = ("MI_ITH_Sign_Accent80s_AwningRed", "MI_ITH_Sign_Accent80s_NeonMagenta", "MI_ITH_Sign_Accent80s_NeonCyan",
         "MI_ITH_Sign_Accent80s_NeonLemon", "MI_ITH_Sign_Accent80s_DinerTeal")
YARD_WALLS = ("MI_ITH_Wall_Siding_Cream", "MI_ITH_Wall_Siding_Sage", "MI_ITH_Wall_Siding_Powder",
              "MI_ITH_Wall_Siding_Clay", "MI_ITH_Wall_Wood_Weathered", "MI_ITH_Wall_Wood_Weathered")
YARD_ROOFS = ("MI_ITH_Roof_Roof_Shingle", "MI_ITH_Roof_Roof_Tarpaper")
CONCRETE = "MI_ITH_Wall_Masonry_Concrete"


def kit_modules(full=False):
    """{module id: size cm} from kit.json and its module_files ({id: module} with full=True)."""
    with open(KIT_JSON, encoding="utf-8") as f:
        kit = json.load(f)
    mods = list(kit["modules"])
    for fname in kit.get("module_files", []):
        with open(os.path.join(os.path.dirname(KIT_JSON), fname), encoding="utf-8") as f:
            mods += json.load(f).get("modules", [])
    return {m["id"]: (m if full else m["size"]) for m in mods}


class Building:
    """Parts in actor space (cm): (mesh, (x, y, z), yaw, (sx, sy, sz), slot overrides or None)."""

    def __init__(self, palette):
        self.palette = dict(palette)
        self.parts = []

    def add(self, mesh, loc, yaw, scale=(1.0, 1.0, 1.0), mats=None):
        self.parts.append((mesh, tuple(float(v) for v in loc), float(yaw), tuple(float(v) for v in scale), mats))

    # ---- walls: rows of module ids, x0..x1 across, y0 (front) .. y1 (back) --------------
    def front(self, row, x0, y0, z, sz=1.0, t=T):
        for c, mesh in enumerate(row):
            self.add(mesh, (x0 + CELL * c, y0 + t, z), -90, (1, 1, sz))

    def back(self, row, x1, y1, z, sz=1.0, t=T):
        for c, mesh in enumerate(row):
            self.add(mesh, (x1 - CELL * c, y1 - t, z), 90, (1, 1, sz))

    def left(self, row, x0, y1, z, sz=1.0, t=T):
        for c, mesh in enumerate(row):
            self.add(mesh, (x0 + t, y1 - CELL * c, z), 180, (1, 1, sz))

    def right(self, row, x1, y0, z, sz=1.0, t=T):
        for c, mesh in enumerate(row):
            self.add(mesh, (x1 - t, y0 + CELL * c, z), 0, (1, 1, sz))

    def ring(self, w, d, x0, y0, z, front, back, left, right, sz=1.0, t=T):
        x1, y1 = x0 + CELL * w, y0 + CELL * d
        self.front(front, x0, y0, z, sz, t)
        self.back(back, x1, y1, z, sz, t)
        self.left(left, x0, y1, z, sz, t)
        self.right(right, x1, y0, z, sz, t)

    def plinth(self, w, d, x0, y0, drop):
        """Foundation under the whole body: its top at PLINTH, reaching `drop` cm below 0."""
        sz = (PLINTH + drop) / PLINTH
        self.add("SM_Plinth_1x1", (x0, y0, PLINTH - PLINTH * sz), 0, (w, d, sz), {"Wall": CONCRETE})

    def gable_front(self, w, d, x0, y0, z, rise=1.0):
        """Gable roof with its ridge along Y (front to back): gable ends face the street."""
        x1, y1 = x0 + CELL * w, y0 + CELL * d
        for j in range(d):
            self.add("SM_Roof_Gable_1x1", (x0, y0 + CELL * j, z), 0, (w, 1, rise))
        self.add("SM_Roof_GableEnd_1x1", (x0, y0 + T, z), -90, (1, w, rise))
        self.add("SM_Roof_GableEnd_1x1", (x1, y1 - T, z), 90, (1, w, rise))


def wear(key, lo, hi):
    return round(lo + (hi - lo) * pick(key + "wear", 1000) / 999.0, 3)


def shop(fr):
    """'storefront' recipe on a Main Street shop lot."""
    key = fr["key"]
    w = 4
    d = 5 if fr["lot"][1] >= 17.0 else 4
    x0, y0 = -CELL * w / 2, -fr["lot"][1] * CM / 2 + 120.0   # 120 cm of the lot left for the steps
    pal = {"Wall": SHOP_WALLS[pick(key + "w", len(SHOP_WALLS))], "Trim": TRIMS[pick(key + "t", len(TRIMS))],
           "Roof": "MI_ITH_Roof_Roof_Tarpaper", "Glass": "MI_ITH_Glass_Glass_Day",
           "Metal": "MI_ITH_Metal_Accent80s_Chrome", "Sign": SIGNS[pick(key + "s", len(SIGNS))]}
    b = Building(pal)
    ground_scale = SHOP_STOREY / STOREY
    door = 1 + pick(key + "d", 2)          # door in cell 1 or 2, shopfronts either side
    ground = ["SM_Wall_Door_1x1" if c == door else "SM_Wall_Shopfront_1x1" for c in range(w)]
    for c, mesh in enumerate(ground):   # the shopfront module is 400 tall; the door is stretched to match
        b.add(mesh, (x0 + CELL * c, y0 + T, PLINTH), -90, (1, 1, 1.0 if mesh == "SM_Wall_Shopfront_1x1" else ground_scale))
    # party walls and the yard door at the back on the shop storey (solid modules stretched to 400)
    b.back(["SM_Wall_Solid_1x1", "SM_Wall_Door_1x1"] + ["SM_Wall_Solid_1x1"] * (w - 2), x0 + CELL * w, y0 + CELL * d,
           PLINTH, ground_scale)
    b.left(["SM_Wall_Solid_1x1"] * d, x0, y0 + CELL * d, PLINTH, ground_scale)
    b.right(["SM_Wall_Solid_1x1"] * d, x0 + CELL * w, y0, PLINTH, ground_scale)
    flats = fr["storeys"] - 1
    side = ["SM_Wall_Window_1x1" if c % 2 else "SM_Wall_Solid_1x1" for c in range(d)]
    for s in range(flats):
        z = PLINTH + SHOP_STOREY + STOREY * s
        b.ring(w, d, x0, y0, z, ["SM_Wall_Window_1x1"] * w, ["SM_Wall_Window_1x1"] * w, side, side)
    top = PLINTH + SHOP_STOREY + STOREY * flats
    for i in range(w):
        for j in range(d):
            b.add("SM_Roof_Flat_1x1", (x0 + CELL * i, y0 + CELL * j, top), 0)
    b.ring(w, d, x0, y0, top, ["SM_Parapet_1x1"] * w, ["SM_Parapet_1x1"] * w, ["SM_Parapet_1x1"] * d,
           ["SM_Parapet_1x1"] * d)
    # sign band across the top of the shop storey, awnings over the shopfronts below it
    band_z = PLINTH + SHOP_STOREY - 90.0
    for c in range(w):
        b.add("SM_SignBand_1x1", (x0 + CELL * c, y0, band_z), -90)
        if c != door:
            b.add("SM_Awning_1x1", (x0 + CELL * c, y0, band_z - 80.0), -90)
    b.add("SM_Steps_1x1", (x0 + CELL * door, y0, 0.0), -90, (1, 1, PLINTH / 60.0))
    return b, (x0, y0, w, d), wear(key, 0.0, 0.2)


def outbuilding(fr):
    """Reserve garage (two bays) or shed, gable to the street. Frame centre = building centre."""
    key, kind = fr["key"], fr["kind"]
    w = d = 2 if kind == "garage" else 1
    sz = 1.0 if kind == "garage" else 0.75
    x0, y0 = -CELL * w / 2, -CELL * d / 2
    wall = YARD_WALLS[pick(key + "w", len(YARD_WALLS))] if kind == "garage" else "MI_ITH_Wall_Wood_Weathered"
    b = Building({"Wall": wall, "Trim": "MI_ITH_Trim_Trim_White", "Roof": YARD_ROOFS[pick(key + "r", 2)],
                  "Glass": "MI_ITH_Glass_Glass_Dirty", "Metal": "MI_ITH_Metal_Accent80s_Chrome"})
    if kind == "garage":
        b.ring(w, d, x0, y0, PLINTH, ["SM_Wall_Door_1x1"] * 2, ["SM_Wall_Solid_1x1"] * 2,
               ["SM_Wall_Solid_1x1", "SM_Wall_Window_1x1"], ["SM_Wall_Window_1x1", "SM_Wall_Solid_1x1"])
    else:
        b.ring(w, d, x0, y0, PLINTH, ["SM_Wall_Door_1x1"], ["SM_Wall_Solid_1x1"], ["SM_Wall_Solid_1x1"],
               ["SM_Wall_Window_1x1"], sz)
    b.gable_front(w, d, x0, y0, PLINTH + STOREY * sz, 1.0 if kind == "garage" else 0.7)
    return b, (x0, y0, w, d), wear(key, 0.15, 0.45)


def church(fr):
    """'church' recipe for St. Agnes: nave, tower before the door, steeple."""
    nx, ny = fr["nave"]
    w = 3
    d = max(4, min(int(ny * CM // CELL), 8))
    x0, y0 = -CELL * w / 2, -CELL * d / 2
    b = Building({"Wall": "MI_ITH_Wall_Masonry_Stone", "Trim": "MI_ITH_Trim_Trim_White",
                  "Roof": "MI_ITH_Roof_Roof_Slate", "Glass": "MI_ITH_Glass_Glass_Day", "Metal": "MI_ITH_Metal_Cemetery_Iron"})
    nave_h = 600.0
    b.front(["SM_Wall_Solid_1x1"] * w, x0, y0, PLINTH, nave_h / STOREY)
    b.back(["SM_Wall_Solid_1x1"] * w, x0 + CELL * w, y0 + CELL * d, PLINTH, nave_h / STOREY)
    b.left(["SM_Wall_Lancet_1x1"] * d, x0, y0 + CELL * d, PLINTH, 1.0, LANCET_T)
    b.right(["SM_Wall_Lancet_1x1"] * d, x0 + CELL * w, y0, PLINTH, 1.0, LANCET_T)
    b.gable_front(w, d, x0, y0, PLINTH + nave_h, 2.0)
    # tower: one cell before the middle of the front, four storeys, door at the foot
    tx, ty = -CELL / 2, y0 - CELL
    for s in range(4):
        z = PLINTH + STOREY * s
        b.ring(1, 1, tx, ty, z, ["SM_Wall_Door_1x1" if s == 0 else "SM_Wall_Window_1x1"], ["SM_Wall_Solid_1x1"],
               ["SM_Wall_Solid_1x1" if s < 3 else "SM_Wall_Window_1x1"],
               ["SM_Wall_Solid_1x1" if s < 3 else "SM_Wall_Window_1x1"])
    b.add("SM_Steeple", (tx, ty, PLINTH + STOREY * 4), 0)
    b.add("SM_Steps_1x1", (tx, ty, 0.0), -90, (1, 1, PLINTH / 60.0))
    return b, (x0, ty, w, d + 1), wear("st_agnes", 0.05, 0.15)


def hedges(fr):
    """Garden: clipped hedge along the front and both sides of the building footprint."""
    fx, fy = fr["lot"][0] * CM, fr["lot"][1] * CM
    b = Building({"Foliage": "MI_ITH_Foliage_Hedge"})
    hx, hy = fx / 2 - 40.0, fy / 2 - 40.0
    # the front run spans the whole footprint; the sides start at its inner face, so the corners close
    runs = (((-fx / 2, -hy), (fx / 2, -hy)), ((-hx, hy), (-hx, -hy + 40.0)), ((hx, -hy + 40.0), (hx, hy)))
    for a, e in runs:
        L = math.hypot(e[0] - a[0], e[1] - a[1])
        n = max(1, int(round(L / CELL)))
        u = ((e[0] - a[0]) / L, (e[1] - a[1]) / L)
        phi = math.degrees(math.atan2(u[1], u[0]))
        nrm = (u[1], -u[0])  # module +X at yaw phi - 90
        step = L / n
        for k in range(n):
            p = (a[0] + u[0] * step * k - nrm[0] * 40.0, a[1] + u[1] * step * k - nrm[1] * 40.0)
            b.add("SM_Hedge_1x1", (p[0], p[1], 0.0), phi - 90.0, (1, step / CELL, 1))
    return b, None, wear(fr["key"], 0.0, 0.3)


BUILDERS = {"shop": shop, "garage": outbuilding, "shed": outbuilding, "church": church, "garden": hedges}


def rot(yaw, x, y):
    a = math.radians(yaw)
    return (x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a))


class KitDress:
    def __init__(self, gen=None, d=None):
        self.gen = gen or tg.generate()
        self.d = d or dist.Districts(self.gen, kit=True).run()
        self.t = self.gen.terrain
        self.levels = self.d.levels
        self.buildings = []   # (row dict, Building)
        for fr in self.d.kit_frames:
            b, body, wb = BUILDERS[fr["kind"]](fr)
            c, yaw = fr["centre"], fr["yaw"]
            if body is None:
                base = self.t.height(c)
                for i, (mesh, (x, y, z), pyaw, sc, mats) in enumerate(b.parts):
                    # each hedge piece sits on the ground under its own middle, 10 cm sunk
                    m = rot(pyaw, 40.0, CELL * sc[1] / 2)
                    q = rot(yaw, x + m[0], y + m[1])
                    g = self.t.height((c[0] + q[0] / CM, c[1] + q[1] / CM))
                    b.parts[i] = (mesh, (x, y, (g - base) * CM - 10.0), pyaw, sc, mats)
            else:
                x0, y0, w, dd = body
                corners = [rot(yaw, x0 + sx * CELL * w, y0 + sy * CELL * dd) for sx in (0, 1) for sy in (0, 1)]
                corners += [rot(yaw, x0 + CELL * w / 2, y0 + CELL * dd / 2)]
                zs = [self.t.height((c[0] + q[0] / CM, c[1] + q[1] / CM)) for q in corners]
                base = max(max(zs), fr.get("street_z", -1e9))
                b.plinth(w, dd, x0, y0, (base - min(zs)) * CM + 30.0)
            row = {"kind": fr["kind"], "lot": fr["key"], "district": fr["district"],
                   "level": self.levels[fr["district"]]["level"],
                   "location": [round(c[0] * CM, 1), round(c[1] * CM, 1), round(base * CM, 1)],
                   "yaw": round(yaw % 360.0, 3), "wear_bias": wb, "parts": len(b.parts)}
            self.buildings.append((row, b))

    def doc(self):
        return {
            "_doc": "TWN-17: Town's district buildings built from World's kit (kitdress.py). One row per building: "
                    "kind (shop | garage | shed | garden | church), lot (address or site id), district, level, actor "
                    "location (cm, ground of the body; plinth reaches below) and yaw (door faces local -Y), "
                    "wear_bias (per-instance custom data 0), parts (module instances). ith_town_kit.py places them as "
                    "HISM actors tagged ITH_TownKit in the district level.",
            "planHash": tg.plan_hash(),
            "buildings": [r for r, _ in self.buildings],
        }

    def instances(self):
        """World-space HISM groups per district: {district: {(mesh, materials tuple): [instance]}}.
        instance = {location, rotation (pitch, yaw, roll), scale, custom (wear bias, tint, fails_below)}."""
        out = {}
        mods = kit_modules(full=True)
        for row, b in self.buildings:
            ax, ay, az = row["location"]
            yaw = row["yaw"]
            for mesh, (x, y, z), pyaw, sc, mats in b.parts:
                q = rot(yaw, x, y)
                slots = dict(b.palette)
                slots.update(mats or {})
                want = mods[mesh].get("slots") or list(slots)
                key = (mesh, tuple(sorted((k, v) for k, v in slots.items() if k in want)))
                out.setdefault(row["district"], {}).setdefault(key, []).append({
                    "location": [round(ax + q[0], 2), round(ay + q[1], 2), round(az + z, 2)],
                    "rotation": [0.0, round((yaw + pyaw) % 360.0, 3), 0.0],
                    "scale": [round(v, 4) for v in sc],
                    "custom": [row["wear_bias"], 0.0, 0.0]})
        return out

    def corners(self, row, part, size):
        """The part's 8 world corners (cm), for tests."""
        mesh, (x, y, z), pyaw, sc, _ = part
        ax, ay, az = row["location"]
        pts = []
        for i in (0, 1):
            for j in (0, 1):
                lx, ly = rot(pyaw, i * size[0] * sc[0], j * size[1] * sc[1])
                q = rot(row["yaw"], x + lx, y + ly)
                for k in (0, 1):
                    pts.append((ax + q[0], ay + q[1], az + z + k * size[2] * sc[2]))
        return pts


def dumps(doc):
    return json.dumps(doc, indent=1, sort_keys=False) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="fail if Data/Town/kit_buildings.json is stale")
    ap.add_argument("--out", default=OUT)
    args = ap.parse_args(argv)
    k = KitDress()
    text = dumps(k.doc())
    if args.check:
        old = ""
        if os.path.exists(args.out):
            with open(args.out, encoding="utf-8") as f:
                old = f.read()
        if old != text:
            print("%s is stale: run python3 SourceArt/Town/Tools/kitdress.py" % args.out)
            return 1
        print("kit_buildings.json is current")
        return 0
    with open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    from collections import Counter
    n = Counter(r["kind"] for r, _ in k.buildings)
    print("%s: %d buildings (%s), %d module instances" % (
        args.out, len(k.buildings), ", ".join("%s %d" % kv for kv in sorted(n.items())),
        sum(r["parts"] for r, _ in k.buildings)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
