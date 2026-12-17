#!/usr/bin/env python3
"""District blockouts for Marrow Falls (Town studio, TWN-07).

One mesh per district (levels.json), placed by Game/Scripts/ith_town_districts.py into that
district's level (LI_Town_<Name>), so the town reads as a town from the overview camera before
the art kit lands. It holds only what the sim does not build:

  * Main Street's shopfronts (non-sim Shop lots): two storeys, flat roof and parapet, a glass
    storefront band and a sign band on the street face.
  * Reserve parcels (non-sim House lots): a garden hedge, a garage, a shed or nothing, picked
    by a hash of the address so it never changes between runs.
  * Non-sim landmarks: St. Agnes (nave and steeple), the Undertow on its pilings, the water
    tower, the Rivoli's screen and booth, the Falls Mall, and the Iron Bridge's truss.

Since TWN-17 the shopfronts, reserve-parcel dressing and St. Agnes are built from World's kit
by kitdress.py (Districts(kit=True), the default: here they only leave a frame); the grey boxes
for them remain behind kit=False.

Sim buildings (houses, workplaces, school, town hall, cemetery lodge) are placed at runtime by
Slice from World's kit (FindLot); Wren Street is Slice's. Nothing here goes inside Wren's box.

Units and axes as townmesh.py (glTF metres, UE (X, Y, Z) -> glTF (X, Z, Y)); pivot at the world
origin. Pure Python, deterministic.

Run: python3 SourceArt/Town/Tools/districts.py --out SourceArt/Town/Generated
"""
import argparse
import hashlib
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import towngen as tg  # noqa: E402
import townmesh as tm  # noqa: E402
from landmarks import box  # noqa: E402

CM = 100.0
WREN_BOX = (92.0, 26.0)  # |x|, |y| metres: Slice's

SLOTS = {
    "WallA": {"base": [0.55, 0.47, 0.38], "rough": 0.85},   # brick-ish
    "WallB": {"base": [0.62, 0.60, 0.55], "rough": 0.85},   # painted clapboard
    "WallC": {"base": [0.42, 0.45, 0.47], "rough": 0.85},   # grey siding
    "Roof":  {"base": [0.16, 0.14, 0.13], "rough": 0.9},
    "Glass": {"base": [0.05, 0.07, 0.08], "rough": 0.1},
    "Trim":  {"base": [0.70, 0.67, 0.60], "rough": 0.7},
    "Hedge": {"base": [0.08, 0.16, 0.06], "rough": 1.0},
    "Screen": {"base": [0.85, 0.85, 0.83], "rough": 0.6},
}
for _k, _v in SLOTS.items():
    tm.SLOTS.setdefault(_k, _v)

WALLS = ("WallA", "WallB", "WallC")
RESERVE_KINDS = ("garden", "garden", "garden", "garden", "garage", "garage", "garage", "shed", "shed", "vacant")


def pick(key, n):
    """Stable choice from an address: same answer on every machine and run."""
    return int(hashlib.sha256(key.encode("utf-8")).hexdigest()[:8], 16) % n


def local(c, yaw, lx, ly):
    a = math.radians(yaw)
    return (c[0] + lx * math.cos(a) - ly * math.sin(a), c[1] + lx * math.sin(a) + ly * math.cos(a))


def gable(mesh, slot, c, size, z_eave, rise, yaw=0.0, ridge_along_x=True, overhang=0.3):
    """A gable roof over a box: two slopes plus the two gable ends (in the wall slot)."""
    sx, sy = size[0] / 2 + overhang, size[1] / 2 + overhang
    if ridge_along_x:
        a = [local(c, yaw, -sx, -sy), local(c, yaw, sx, -sy), local(c, yaw, -sx, 0), local(c, yaw, sx, 0),
             local(c, yaw, -sx, sy), local(c, yaw, sx, sy)]
        eave_l, eave_r, ridge_l, ridge_r, far_l, far_r = a
    else:
        a = [local(c, yaw, sx, -sy), local(c, yaw, sx, sy), local(c, yaw, 0, sy), local(c, yaw, 0, -sy),
             local(c, yaw, -sx, -sy), local(c, yaw, -sx, sy)]
        eave_l, eave_r, ridge_r, ridge_l, far_l, far_r = a
    ze, zr = z_eave, z_eave + rise
    p = lambda q, z: (q[0], q[1], z)
    up = (0.0, 0.0, 1.0)
    mesh.strip(slot, [[p(eave_l, ze), p(ridge_l, zr)], [p(eave_r, ze), p(ridge_r, zr)]], [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], up)
    mesh.strip(slot, [[p(far_l, ze), p(ridge_l, zr)], [p(far_r, ze), p(ridge_r, zr)]], [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], up)
    mesh.strip(slot, [[p(eave_l, ze), p(eave_r, ze)], [p(far_l, ze), p(far_r, ze)]], [[(0, 0), (1, 0)], [(0, 1), (1, 1)]], (0.0, 0.0, -1.0))
    # gable ends: one triangle each, facing out along the ridge
    for e, f, r in ((eave_l, far_l, ridge_l), (eave_r, far_r, ridge_r)):
        other = ridge_r if r is ridge_l else ridge_l
        out = (r[0] - other[0], r[1] - other[1], 0.0)
        mesh.strip(slot, [[p(e, ze), p(r, zr)], [p(f, ze), p(r, zr)]], [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], out)


def prism(mesh, slot, c, r, n, z0, z1):
    """n-sided upright prism (tanks, spires' bases)."""
    ring = [(c[0] + r * math.cos(2 * math.pi * i / n), c[1] + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
    for i in range(n):
        a, b = ring[i], ring[(i + 1) % n]
        mid = ((a[0] + b[0]) / 2 - c[0], (a[1] + b[1]) / 2 - c[1], 0.0)
        mesh.strip(slot, [[(a[0], a[1], z0), (a[0], a[1], z1)], [(b[0], b[1], z0), (b[0], b[1], z1)]],
                   [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], mid)
    return ring


def cone(mesh, slot, c, ring, z0, z1):
    for i in range(len(ring)):
        a, b = ring[i], ring[(i + 1) % len(ring)]
        mesh.strip(slot, [[(a[0], a[1], z0), (c[0], c[1], z1)], [(b[0], b[1], z0), (c[0], c[1], z1)]],
                   [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], (0.0, 0.0, 1.0))


class Districts:
    def __init__(self, gen, kit=True):
        """kit=True (TWN-17): shopfronts, reserve gardens/garages/sheds and St. Agnes are built
        from World's kit by kitdress.py; here they only leave a frame in self.kit_frames (and
        their row in self.placed). kit=False keeps the old grey boxes (the TWN-07 blockout)."""
        self.gen = gen
        self.kit = kit
        self.kit_frames = []  # dicts: kind, key, district, centre (m), yaw; lot (m), storeys, street_z or nave
        self.t = gen.terrain
        self.levels = {d["id"]: d for d in gen.outputs()[2]["districts"]}
        self.meshes = {d: tm.Mesh(self.mesh_name(d)) for d in self.levels}
        self.placed = []  # (district, kind, address or id, centre, half sizes, yaw) for tests

    @staticmethod
    def mesh_name(district):
        return "SM_ITH_Town_District_" + "".join(w.capitalize() for w in district.split("_"))

    def h(self, p):
        return self.t.height(p)

    def footing(self, c, yaw, hx, hy):
        zs = [self.h(local(c, yaw, sx * hx, sy * hy)) for sx in (-1, 0, 1) for sy in (-1, 0, 1)]
        return min(zs), max(zs)

    # ------------------------------------------------------------------ lots
    def shop(self, lot):
        m = self.meshes[lot["district"]]
        loc, yaw = lot["transform"]["location"], lot["transform"]["yaw"]
        c = (loc[0] / CM, loc[1] / CM)
        fx, fy = lot["footprint"][0] / 100.0, lot["footprint"][1] / 100.0
        hx, hy = fx / 2 - 0.25, fy / 2 - 0.25
        lo, hi = self.footing(c, yaw, hx, hy)
        z0 = loc[2] / CM
        storeys = 2 + (pick(lot["address"], 4) == 0)
        if self.kit:
            self.kit_frames.append({"kind": "shop", "key": lot["address"], "district": lot["district"], "centre": c,
                                    "yaw": yaw, "lot": (fx, fy), "storeys": storeys, "street_z": z0})
            self.placed.append((lot["district"], "shop", lot["address"], c, (hx + 0.1, hy + 0.4), yaw, lo - 0.3))
            return
        top = max(z0, hi) + 3.6 * storeys + 0.4
        wall = WALLS[pick(lot["address"] + "w", 3)]
        box(m, wall, c, (2 * hx, 2 * hy), lo - 0.3, top, yaw=yaw)
        box(m, "Trim", c, (2 * hx + 0.2, 2 * hy + 0.2), top, top + 0.6, yaw=yaw)  # parapet cap
        front = local(c, yaw, 0, -hy - 0.15)
        box(m, "Glass", front, (2 * hx - 1.0, 0.3), z0 + 0.4, z0 + 3.2, yaw=yaw)
        box(m, "Trim", local(c, yaw, 0, -hy - 0.2), (2 * hx, 0.4), z0 + 3.3, z0 + 4.1, yaw=yaw)
        self.placed.append((lot["district"], "shop", lot["address"], c, (hx + 0.1, hy + 0.4), yaw, lo - 0.3))

    def reserve(self, lot):
        kind = RESERVE_KINDS[pick(lot["address"], len(RESERVE_KINDS))]
        if kind == "vacant":
            return
        m = self.meshes[lot["district"]]
        loc, yaw = lot["transform"]["location"], lot["transform"]["yaw"]
        c = (loc[0] / CM, loc[1] / CM)
        fx, fy = lot["footprint"][0] / 100.0, lot["footprint"][1] / 100.0
        if kind == "garden" and self.kit:
            self.kit_frames.append({"kind": "garden", "key": lot["address"], "district": lot["district"], "centre": c,
                                    "yaw": yaw, "lot": (fx, fy)})
            self.placed.append((lot["district"], "garden", lot["address"], c, (fx / 2, fy / 2), yaw, None))
            return
        if kind == "garden":
            # a hedge along the front and both sides of the building footprint
            for lx, ly, sx, sy in ((0, -fy / 2 + 0.4, fx - 0.4, 0.8), (-fx / 2 + 0.4, 0, 0.8, fy - 0.4),
                                   (fx / 2 - 0.4, 0, 0.8, fy - 0.4)):
                p = local(c, yaw, lx, ly)
                lo, hi = self.footing(p, yaw, sx / 2, sy / 2)
                box(m, "Hedge", p, (sx, sy), lo - 0.2, hi + 1.1, yaw=yaw)
            self.placed.append((lot["district"], "garden", lot["address"], c, (fx / 2, fy / 2), yaw, None))
            return
        if kind == "garage":
            sx, sy, h = 6.0, 6.5, 2.7
        else:
            sx, sy, h = 3.0, 2.5, 2.2
        side = -1 if pick(lot["address"] + "s", 2) else 1
        p = local(c, yaw, side * (fx / 2 - sx / 2 - 0.3), fy / 2 - sy / 2 - 0.3)
        lo, hi = self.footing(p, yaw, sx / 2, sy / 2)
        if self.kit:
            self.kit_frames.append({"kind": kind, "key": lot["address"], "district": lot["district"], "centre": p,
                                    "yaw": yaw, "lot": (fx, fy)})
            self.placed.append((lot["district"], kind, lot["address"], p, (sx / 2 + 0.6, sy / 2 + 0.6), yaw, lo - 0.2))
            return
        wall = WALLS[pick(lot["address"] + "w", 3)]
        box(m, wall, p, (sx, sy), lo - 0.2, hi + h, yaw=yaw)
        gable(m, "Roof", p, (sx, sy), hi + h, 1.4 if kind == "garage" else 0.8, yaw=yaw, ridge_along_x=False)
        self.placed.append((lot["district"], kind, lot["address"], p, (sx / 2 + 0.6, sy / 2 + 0.6), yaw, lo - 0.2))

    # ------------------------------------------------------------------ landmarks
    def site(self, sid):
        return [s for s in self.gen.sites if s["id"] == sid][0]

    def site_frame(self, sid):
        b = self.site(sid)["box"]
        return b.c, math.degrees(math.atan2(b.u[1], b.u[0])), b.hu, b.hv

    def nearest_street_point(self, p, street):
        best = None
        for e in self.gen.roads["edges"]:
            if e["street"] != street:
                continue
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            for a, b in zip(pts, pts[1:]):
                ab = (b[0] - a[0], b[1] - a[1])
                l2 = ab[0] ** 2 + ab[1] ** 2
                t = min(max(((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1]) / l2, 0.0), 1.0)
                q = (a[0] + ab[0] * t, a[1] + ab[1] * t)
                d = math.hypot(p[0] - q[0], p[1] - q[1])
                if best is None or d < best[0]:
                    best = (d, q)
        return best[1]

    def st_agnes(self):
        c, yaw, hu, hv = self.site_frame("st_agnes")
        m = self.meshes[self.site("st_agnes")["district"]]
        nx, ny = min(2 * hu - 6, 12.0), min(2 * hv - 6, 30.0)
        lo, hi = self.footing(c, yaw, nx / 2, ny / 2)
        # the door and the tower face Church Lane
        street = self.nearest_street_point(c, "church_lane")
        side = 1.0 if ((street[0] - c[0]) * -math.sin(math.radians(yaw)) + (street[1] - c[1]) * math.cos(math.radians(yaw))) > 0 else -1.0
        tower = local(c, yaw, 0, side * (ny / 2 + 2.2))
        if self.kit:
            # kit frame: the door (local -Y) faces Church Lane, so turn round when the lane is at +y
            self.kit_frames.append({"kind": "church", "key": "st_agnes", "district": self.site("st_agnes")["district"],
                                    "centre": c, "yaw": yaw + (180.0 if side > 0 else 0.0), "nave": (nx, ny)})
            self.st_agnes_front = (tower, street)
            tlo = self.footing(tower, yaw, 2.5, 2.5)[0]
            self.placed.append(("bluff", "st_agnes", "st_agnes", c, (nx / 2, ny / 2), yaw, lo - 0.4))
            self.placed.append(("bluff", "st_agnes_tower", "st_agnes", tower, (2.5, 2.5), yaw, tlo - 0.4))
            return
        box(m, "WallB", c, (nx, ny), lo - 0.4, hi + 9.0, yaw=yaw)
        gable(m, "Roof", c, (nx, ny), hi + 9.0, 6.0, yaw=yaw, ridge_along_x=False)
        tlo, thi = self.footing(tower, yaw, 2.5, 2.5)
        box(m, "WallB", tower, (5.0, 5.0), tlo - 0.4, thi + 19.0, yaw=yaw)
        ring = prism(m, "Roof", tower, 3.0, 8, thi + 19.0, thi + 19.2)
        cone(m, "Roof", tower, ring, thi + 19.2, thi + 31.0)
        self.st_agnes_front = (tower, street)
        self.placed.append(("bluff", "st_agnes", "st_agnes", c, (nx / 2, ny / 2), yaw, lo - 0.4))
        self.placed.append(("bluff", "st_agnes_tower", "st_agnes", tower, (2.5, 2.5), yaw, tlo - 0.4))

    def undertow(self):
        c, yaw, hu, hv = self.site_frame("tavern")
        m = self.meshes[self.site("tavern")["district"]]
        sx, sy = min(2 * hu - 4, 18.0), min(2 * hv - 4, 14.0)
        deck = max(self.footing(c, yaw, sx / 2, sy / 2)[1], self.t.river_surface(c) + 2.0) + 0.5
        for i in range(4):
            for j in range(3):
                p = local(c, yaw, -sx / 2 + 1 + i * (sx - 2) / 3, -sy / 2 + 1 + j * (sy - 2) / 2)
                box(m, "Trim", p, (0.4, 0.4), self.h(p) - 1.0, deck, yaw=yaw)
        box(m, "Trim", c, (sx + 2, sy + 2), deck - 0.3, deck, yaw=yaw)
        box(m, "WallC", c, (sx, sy), deck, deck + 4.2, yaw=yaw)
        gable(m, "Roof", c, (sx, sy), deck + 4.2, 3.0, yaw=yaw)
        self.placed.append(("the_flats", "tavern", "tavern", c, (sx / 2 + 1.2, sy / 2 + 1.2), yaw, None))

    def water_tower(self):
        c, yaw, hu, hv = self.site_frame("water_tower")
        m = self.meshes[self.site("water_tower")["district"]]
        g = self.h(c)
        for sx in (-1, 1):
            for sy in (-1, 1):
                p = (c[0] + sx * 4.0, c[1] + sy * 4.0)
                box(m, "Trim", p, (0.5, 0.5), self.h(p) - 0.5, g + 26.0)
        ring = prism(m, "WallC", c, 6.0, 12, g + 25.0, g + 33.0)
        cone(m, "Roof", c, ring, g + 33.0, g + 36.0)
        self.placed.append(("east_slope", "water_tower", "water_tower", c, (hu, hv), 0.0, None))

    def rivoli(self):
        c, yaw, hu, hv = self.site_frame("rivoli_drive_in")
        m = self.meshes[self.site("rivoli_drive_in")["district"]]
        screen = (c[0], c[1] - hv + 8.0)  # at the south end, its face to the north (the cars)
        g = self.h(screen)
        for sx in (-12, -4, 4, 12):
            p = (screen[0] + sx, screen[1] - 1.0)  # behind the screen
            box(m, "Trim", p, (0.5, 0.5), self.h(p) - 0.5, g + 18.0)
        box(m, "Screen", screen, (32.0, 0.6), g + 4.0, g + 18.0)
        booth = (c[0], c[1] + 10.0)
        lo, hi = self.footing(booth, 0.0, 6, 5)
        box(m, "WallB", booth, (12.0, 10.0), lo - 0.3, hi + 4.0)
        box(m, "Trim", booth, (12.6, 10.6), hi + 4.0, hi + 4.4)
        self.placed.append(("outskirts", "rivoli", "rivoli_drive_in", c, (hu, hv), 0.0, None))

    def mall(self):
        c, yaw, hu, hv = self.site_frame("falls_mall")
        m = self.meshes[self.site("falls_mall")["district"]]
        sx, sy = 2 * hu - 10, 2 * hv - 20
        lo, hi = self.footing(c, yaw, sx / 2, sy / 2)
        box(m, "WallC", c, (sx, sy), lo - 0.5, hi + 8.0, yaw=yaw)
        box(m, "Trim", c, (sx + 0.4, sy + 0.4), hi + 8.0, hi + 9.0, yaw=yaw)
        # storefront band on the long side facing New Road (local -y)
        box(m, "Glass", local(c, yaw, 0, -sy / 2 - 0.15), (sx - 4, 0.3), hi + 0.4, hi + 3.4, yaw=yaw)
        self.placed.append(("outskirts", "mall", "falls_mall", c, (sx / 2 + 0.5, sy / 2 + 0.5), yaw, lo - 0.5))

    def iron_bridge(self):
        """Through-truss over the Iron Bridge deck: posts on the slab's edges following the
        deck (arch included), a top chord from post top to post top, braces overhead."""
        b = tm.Builder(self.gen)
        b.junction_radii()
        e = [e for e in self.gen.roads["edges"] if e["class"] == "bridge"][0]
        raw = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
        pts = tm.trim(tm.resample(raw, tm.STEP), b.end_trim(e["from"]), b.end_trim(e["to"]))
        zs = b.edge_z(e, pts, 1.0)
        fr = tm.frames(pts)
        m = self.meshes["the_flats"]
        sw = e["sidewalk"] / 100.0
        top = tm.CURB if sw > 0 else 0.0
        half = e["width"] / 200.0 + sw - 0.15
        H = 5.0
        self.truss_posts = []
        for side in (-1, 1):
            tops = []
            for p, (t, left), z in zip(pts, fr, zs):
                q = (p[0] + left[0] * half * side, p[1] + left[1] * half * side)
                yaw = math.degrees(math.atan2(t[1], t[0]))
                box(m, "Trim", q, (0.3, 0.3), z + top, z + top + H, yaw=yaw)
                tops.append((q, z + top + H, yaw))
                self.truss_posts.append((q, z + top))
            for (qa, za, _), (qb, zb, _) in zip(tops, tops[1:]):
                mid = ((qa[0] + qb[0]) / 2, (qa[1] + qb[1]) / 2)
                L = math.hypot(qb[0] - qa[0], qb[1] - qa[1])
                yaw = math.degrees(math.atan2(qb[1] - qa[1], qb[0] - qa[0]))
                box(m, "Trim", mid, (L + 0.3, 0.35), min(za, zb), max(za, zb) + 0.4, yaw=yaw)
        for k, (p, (t, left), z) in enumerate(zip(pts, fr, zs)):
            if k % 2:
                yaw = math.degrees(math.atan2(t[1], t[0]))
                box(m, "Trim", p, (0.3, 2 * half), z + top + H, z + top + H + 0.3, yaw=yaw)
        a, bb = pts[0], pts[-1]
        L = math.hypot(bb[0] - a[0], bb[1] - a[1])
        yaw = math.degrees(math.atan2(bb[1] - a[1], bb[0] - a[0]))
        self.placed.append(("the_flats", "iron_bridge", "pike_bridge", ((a[0] + bb[0]) / 2, (a[1] + bb[1]) / 2),
                            (L / 2, half + 0.3), yaw, None))

    def run(self):
        for lot in self.gen.lots:
            if lot["sim"] or lot.get("wren_street"):
                continue
            if lot["kind"] == "Shop":
                self.shop(lot)
            elif lot.get("reserve"):
                self.reserve(lot)
        self.st_agnes()
        self.undertow()
        self.water_tower()
        self.rivoli()
        self.mall()
        self.iron_bridge()
        return self


def build(gen=None):
    return Districts(gen or tg.generate()).run()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(tg.ROOT, "SourceArt", "Town", "Generated"))
    args = ap.parse_args(argv)
    os.makedirs(args.out, exist_ok=True)
    d = build()
    for did, mesh in d.meshes.items():
        path = os.path.join(args.out, mesh.name + ".glb")
        if not mesh.triangle_count():
            # all of this district's buildings come from the kit now (TWN-17): no blockout mesh
            if os.path.exists(path):
                os.remove(path)
            print("%s: nothing left in the blockout, not written" % path)
            continue
        tm.write_glb(mesh, path, {"planHash": tg.plan_hash(), "district": did, "level": d.levels[did]["level"]})
        print("%s: %d triangles" % (path, mesh.triangle_count()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
