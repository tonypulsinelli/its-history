#!/usr/bin/env python3
"""Landmark blockouts for Marrow Falls (Town studio, TWN-08).

Grey-box set pieces, laid on the plan's terrain, for the places the game's stories happen:

  SM_ITH_Town_Landmark_Falls     the limestone lip, the cave and the ledge behind the curtain,
                                 the stair cut down the gorge to it, the dare rock, and the
                                 overlook railing (the Came Up Laughing spot: place the_falls)
  SM_ITH_Town_Landmark_School    the Pikes' field behind the Schoolhouse: turf on its graded
                                 pad, home bleachers in the east bank, press box, goalposts,
                                 lights, fence
  SM_ITH_Town_Landmark_Cemetery  the grounds behind the gate lodge: boundary wall, founders'
                                 row facing the Falls, gravel aisles

and Data/Town/landmarks.json: named anchors (cm, UE axes) for gameplay, narrative and VFX
(dare rock, behind the curtain, the carved railing, spray, the field, the bleachers), the
Falls' place volume for the sim's place id, and the cemetery's plots in burial order
(founders' row first, then downhill).

The buildings themselves are World art's kit recipes on the sim lots (school, town_hall,
cemetery lodge). The Town Hall is on Slice's Wren Street, so Town adds no geometry there,
only its anchors.

Units and axes as townmesh.py: glTF metres, UE (X, Y, Z) -> glTF (X, Z, Y); pivot at the
world origin, so place each actor at (0, 0, 0). Pure Python, no randomness.

Run:  python3 SourceArt/Town/Tools/landmarks.py            (writes Data/Town/landmarks.json and
                                                           SourceArt/Town/Generated/*.glb)
      python3 SourceArt/Town/Tools/landmarks.py --check    (fails if landmarks.json is stale)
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

CM = 100.0
MESH_ROOT = "/Game/ItsHistory/Town/Meshes"
DATA_OUT = os.path.join(tg.ROOT, "Data", "Town", "landmarks.json")

SLOTS = {
    "Rock":      {"base": [0.38, 0.36, 0.31], "rough": 0.9},
    "Stone":     {"base": [0.46, 0.45, 0.42], "rough": 0.85},
    "Metal":     {"base": [0.20, 0.21, 0.22], "rough": 0.5},
    "Wood":      {"base": [0.30, 0.22, 0.15], "rough": 0.8},
    "Turf":      {"base": [0.10, 0.22, 0.07], "rough": 1.0},
    "Path":      {"base": [0.30, 0.25, 0.18], "rough": 1.0},
}

for _k, _v in SLOTS.items():
    tm.SLOTS.setdefault(_k, _v)

STEP_RISE = 0.18
STEP_RUN = 0.30


# --------------------------------------------------------------------------- geometry

def box(mesh, slot, c, size, z0, z1, yaw=0.0):
    """Oriented box: centre c (x, y), size (along local x, along local y), from z0 to z1,
    yaw in degrees (local x rotated towards +Y)."""
    a = math.radians(yaw)
    ux, uy = (math.cos(a), math.sin(a)), (-math.sin(a), math.cos(a))
    hx, hy = size[0] / 2.0, size[1] / 2.0

    def at(sx, sy, z):
        return (c[0] + ux[0] * sx * hx + uy[0] * sy * hy, c[1] + ux[1] * sx * hx + uy[1] * sy * hy, z)

    faces = [
        ((-1, -1), (1, -1), (0, -1)),  # -y side
        ((1, -1), (1, 1), (1, 0)),     # +x side
        ((1, 1), (-1, 1), (0, 1)),     # +y side
        ((-1, 1), (-1, -1), (-1, 0)),  # -x side
    ]
    for (sa, sb, n) in faces:
        p0, p1 = at(sa[0], sa[1], z0), at(sb[0], sb[1], z0)
        q0, q1 = at(sa[0], sa[1], z1), at(sb[0], sb[1], z1)
        hint = (ux[0] * n[0] + uy[0] * n[1], ux[1] * n[0] + uy[1] * n[1], 0.0)
        w = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
        mesh.strip(slot, [[p0, q0], [p1, q1]], [[(0, z0), (0, z1)], [(w, z0), (w, z1)]], hint)
    top = [at(-1, -1, z1), at(1, -1, z1), at(1, 1, z1), at(-1, 1, z1)]
    mesh.strip(slot, [[top[0], top[3]], [top[1], top[2]]],
               [[(top[0][0], top[0][1]), (top[3][0], top[3][1])], [(top[1][0], top[1][1]), (top[2][0], top[2][1])]],
               (0.0, 0.0, 1.0))
    bot = [at(-1, -1, z0), at(1, -1, z0), at(1, 1, z0), at(-1, 1, z0)]
    mesh.strip(slot, [[bot[0], bot[3]], [bot[1], bot[2]]],
               [[(0, 0), (0, 1)], [(1, 0), (1, 1)]], (0.0, 0.0, -1.0))


def mesh_path(name):
    """Where the import lands: Interchange's scene layout, kept so re-runs import over it."""
    return "%s/%s/StaticMeshes/%s" % (MESH_ROOT, name, name)


def dist_point_segment(p, a, b):
    ab = (b[0] - a[0], b[1] - a[1])
    l2 = ab[0] * ab[0] + ab[1] * ab[1]
    t = 0.0 if l2 < 1e-12 else min(max(((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1]) / l2, 0.0), 1.0)
    return math.hypot(p[0] - a[0] - ab[0] * t, p[1] - a[1] - ab[1] * t)


def cm3(p, z):
    return [round(p[0] * CM, 1), round(p[1] * CM, 1), round(z * CM, 1)]


def anchor(p, z, yaw=0.0, note=""):
    a = {"location": cm3(p, z), "yaw": round(yaw, 1)}
    if note:
        a["note"] = note
    return a


def bearing(frm, to):
    """UE yaw (degrees) that points local +X from `frm` at `to`."""
    return math.degrees(math.atan2(to[1] - frm[1], to[0] - frm[0]))


# --------------------------------------------------------------------------- builder

class Landmarks:
    def __init__(self, gen):
        self.gen = gen
        self.t = gen.terrain
        self.plan = gen.plan
        self.lm = {l["id"]: l for l in self.plan["landmarks"]}
        self.lots = {l["address"]: l for l in gen.lots}
        self.meshes = {}
        self.data = {}
        self.plots = []

    def h(self, p):
        return self.t.height(p)

    def mesh(self, name):
        return self.meshes.setdefault(name, tm.Mesh(name))

    # ------------------------------------------------------------------ the Falls
    def falls(self):
        m = self.mesh("SM_ITH_Town_Landmark_Falls")
        f = self.plan["river"]["falls"]
        crest = f["crest"][0][1]
        cx = (f["crest"][0][0] + f["crest"][1][0]) / 2.0
        lip_y, foot_y = (crest + o for o in f.get("curtainY", [-1.0, -2.2]))
        cave = f.get("caveDepthM", 5.0)
        up = self.t.river_surface((cx, crest + 10))      # upper river
        pool = self.t.river_surface((cx, crest - 10))    # plunge pool
        bed = self.t.river_bed((cx, crest))              # pool bed, under the lip too
        _, hw = self.t.river_dist((cx, crest))
        span = hw + 14.0 + 2.0                           # the river and its carved banks
        x0, x1 = cx - span, cx + span

        # The limestone lip: water slides 0.3 m over it and leaves at its front edge.
        lip_top, lip_bot = up - 0.3, up - 1.4
        # On the town (east) side the lip, the cave and the ledge end where the water does
        # (the river mesh runs 2 m under each bank); the stair, in its trench, starts there.
        x_e, sy0, sy1, ledge_top, grade = self.t.stair
        ledge_y0 = sy0
        wall_y0, wall_y1 = crest + cave - 1.5, crest + cave + 1.0
        # The limestone lip: water slides 0.3 m over it and leaves at its front edge.
        box(m, "Rock", ((x0 + x_e) / 2, (lip_y + crest + cave) / 2), (x_e - x0, crest + cave - lip_y), lip_bot, lip_top)
        # The cave's back wall, over the step in the river bed.
        box(m, "Rock", ((x0 + x_e) / 2, (wall_y0 + wall_y1) / 2), (x_e - x0, wall_y1 - wall_y0), bed - 0.5, lip_bot)
        # The ledge behind the curtain, out of the pool, from the far bank to the town bank.
        ledge_x0 = cx - hw + 2.0
        ledge_mid_y = (ledge_y0 + wall_y0) / 2
        box(m, "Rock", ((ledge_x0 + x_e) / 2, ledge_mid_y), (x_e - ledge_x0, wall_y0 - ledge_y0), bed - 0.5, ledge_top)

        # The stair cut into the town bank: from the ledge's east end it climbs east, beside
        # the lip, until it meets the ground.
        x, z, steps = x_e, ledge_top, 0
        top_of_stairs = None
        self.stairs = []
        run = STEP_RISE / grade
        while steps < 120:
            z += STEP_RISE
            steps += 1
            box(m, "Stone", (x + run / 2, (sy0 + sy1) / 2), (run, sy1 - sy0), bed - 0.5, z)
            self.stairs.append((x, x + run, sy0, sy1, z))
            x += run
            ground = max(self.h((x + 0.5, sy0 - 1.5)), self.h((x + 0.5, sy1 + 1.5)))  # beside the trench
            if z >= ground - 0.05:
                top_of_stairs = (x, (sy0 + sy1) / 2)
                break
        assert top_of_stairs, "the Falls stair never reached the ground"
        self.stair_steps = steps
        self.falls_geo = {"lip_top": lip_top, "lip_bot": lip_bot, "lip_y": lip_y, "foot_y": foot_y,
                          "ledge_top": ledge_top, "ledge_y0": ledge_y0, "x_e": x_e, "up": up, "pool": pool,
                          "cave_back": wall_y0}

        # The dare rock: on the town bank just upstream of the lip, where you go in.
        dare = (x_e + 1.5, crest + cave + 3.0)
        dz = self.h(dare)
        box(m, "Rock", dare, (2.6, 2.0), dz - 0.6, dz + 1.3, yaw=bearing(dare, (cx, crest)))
        self.dare = dare

        # The overlook railing along the park's river edge, carved initials and all.
        park = [p for p in self.plan["parks"] if p["id"] == "falls_overlook"][0]
        px0 = min(q[0] for q in park["polygon"])
        px1 = max(q[0] for q in park["polygon"])
        py0 = min(q[1] for q in park["polygon"]) + 1.0
        py1 = max(q[1] for q in park["polygon"]) - 1.0
        n = int((py1 - py0) / 2.0)
        posts = []
        for i in range(n + 1):  # along the gorge's rim: the first point east that isn't carved
            py = py0 + (py1 - py0) * i / n
            x = px0
            while x < px1 and self.h((x, py)) < self.t.ground((x, py)) - 0.3:
                x += 0.5
            posts.append((x, py))
        self.railing_posts = posts
        runs, cur = [], []
        for q in posts:
            if sy0 - 1.0 <= q[1] <= sy1 + 1.0 or abs(q[1] - dare[1]) <= 3.0:  # the stair; the way to the dare rock
                if cur:
                    runs.append(cur)
                cur = []
                continue
            if cur and abs(self.h(q) - self.h(cur[-1])) > 0.3:  # too steep for a level rail: break it
                runs.append(cur)
                cur = []
            cur.append(q)
        if cur:
            runs.append(cur)
        self.railing_runs = [r for r in runs if len(r) > 1]
        for run_posts in self.railing_runs:
            self.railing(m, run_posts)
        px = posts[0][0]
        built = [q for r in self.railing_runs for q in r]
        carving = max(built, key=lambda q: -abs(q[1] - (crest + cave + 4.0)))  # on a built rail
        viewer = (carving[0] + 1.5, carving[1] + 1.0)
        to_falls = bearing(carving, (cx, crest))
        self.falls_anchors(m, f, cx, crest, cave, hw, up, pool, bed, lip_y, foot_y, ledge_x0, x_e, ledge_y0,
                           ledge_top, top_of_stairs, carving, viewer, to_falls)

    def railing(self, m, posts):
        for a, b in zip(posts, posts[1:]):
            za, zb = self.h(a), self.h(b)
            box(m, "Metal", a, (0.1, 0.1), za - 0.3, za + 1.05)
            mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            ztop = max(za, zb) + 1.0
            yaw = bearing(a, b)
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            box(m, "Metal", mid, (seg, 0.08), ztop, ztop + 0.06, yaw=yaw)
            box(m, "Metal", mid, (seg, 0.05), ztop - 0.55, ztop - 0.51, yaw=yaw)
        last = posts[-1]
        box(m, "Metal", last, (0.1, 0.1), self.h(last) - 0.3, self.h(last) + 1.05)

    def falls_anchors(self, m, f, cx, crest, cave, hw, up, pool, bed, lip_y, foot_y, ledge_x0, x_e, ledge_y0,
                      ledge_top, top_of_stairs, carving, viewer, to_falls):
        dare = self.dare
        dz = self.h(dare)
        self.data["the_falls"] = {
            "mesh": mesh_path("SM_ITH_Town_Landmark_Falls"),
            "simPlace": "the_falls",
            "anchors": {
                "dare_rock": anchor(dare, dz + 1.3, bearing(dare, (cx, crest)),
                                    "Stand here to go over on a dare; the witness stands on the bank behind."),
                "dare_witness": anchor((dare[0] + 3.0, dare[1] + 2.0), self.h((dare[0] + 3.0, dare[1] + 2.0)),
                                       bearing((dare[0] + 3.0, dare[1] + 2.0), dare)),
                "behind_the_curtain": anchor(((ledge_x0 + x_e) / 2, ledge_y0 + 1.0), ledge_top, -90.0,
                                             "Facing out through the water. Knowledge gate: what it's like back here."),
                "stair_top": anchor(top_of_stairs, self.h(top_of_stairs), 180.0,
                                    "Facing down the stair to the ledge behind the curtain."),
                "railing_carving": anchor(carving, self.h(carving) + 1.0, to_falls,
                                          "TWENTY-SIX FEET. TWENTY-SIX YEARS. ASK MARROW. (graffiti hint, marrows_bet)"),
                "coin_viewer": anchor(viewer, self.h(viewer), to_falls),
                "curtain_top": anchor((cx, lip_y), up, -90.0, "Centre of the lip edge; the curtain is the river's width."),
                "spray": anchor((cx, foot_y - 1.0), pool, -90.0, "Plunge-pool spray (Niagara)."),
                "plunge_pool": anchor(tuple(f["plungePool"]), pool),
            },
            "placeVolume": None,
            "curtain": {"width": round(2 * hw * CM, 1), "lipY": round(lip_y * CM, 1), "footY": round(foot_y * CM, 1),
                        "top": round(up * CM, 1), "bottom": round(pool * CM, 1)},
        }

        # The sim's place the_falls: the river from above the lip to below the pool, and every
        # anchor above (the dare rock, its witness, the overlook) with a 4 m margin.
        pts = [a["location"] for a in self.data["the_falls"]["anchors"].values()]
        pts += [cm3((cx - hw, crest - 20.0), bed), cm3((cx + hw, crest + cave + 8.0), up + 2.0)]
        lo = [min(p[i] for p in pts) - 400.0 for i in range(3)]
        hi = [max(p[i] for p in pts) + 400.0 for i in range(3)]
        self.data["the_falls"]["placeVolume"] = {
            "_doc": "Box (cm, axis-aligned) where the sim's place the_falls applies: takeRisk place, death place, the dare and its witness.",
            "centre": [round((lo[i] + hi[i]) / 2, 1) for i in range(3)],
            "size": [round(hi[i] - lo[i], 1) for i in range(3)], "yaw": 0.0}

    # ------------------------------------------------------------------ the Pikes' field
    def school(self):
        m = self.mesh("SM_ITH_Town_Landmark_School")
        g = [g for g in self.plan["terrain"]["grading"] if g["id"] == "pikes_field"][0]
        x0, y0, x1, y1 = g["rect"]
        level = self.t.ground(tuple(g["zAt"]))
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        # turf on the graded pad
        box(m, "Turf", (cx, cy), (x1 - x0 - 2, y1 - y0 - 2), level - 0.2, level + 0.03)
        # home bleachers built into the east bank, facing west over the field and the town
        bx0, rows, depth, rise = x1 + 1.0, 10, 0.8, 0.45
        by0, by1 = cy - 25, cy + 25
        back = bx0 + rows * depth
        zt = level
        for k in range(rows):
            xa = bx0 + k * depth
            bank = max(self.h((x, y)) for x in (xa, xa + depth) for y in (by0, cy, by1))
            zt = max(level + rise * (k + 1), bank + 0.05, zt + 0.2)
            box(m, "Wood", ((xa + back) / 2, cy), (back - xa, by1 - by0), level - 0.3, zt)
        top = zt
        pb = max([top] + [self.h((x, y)) for x in (back - 3.0, back) for y in (cy - 6, cy + 6)]) + 0.05
        box(m, "Wood", (back - 1.5, cy), (3.0, 12.0), top - 0.3, pb + 3.0)  # press box
        # goalposts at both ends
        for gy in (y0 + 1.0, y1 - 1.0):
            box(m, "Metal", (cx, gy), (0.2, 0.2), level, level + 3.0)
            box(m, "Metal", (cx, gy), (5.8, 0.12), level + 3.0, level + 3.12)
            for sx in (-2.8, 2.8):
                box(m, "Metal", (cx + sx, gy), (0.12, 0.12), level + 3.0, level + 9.0)
        # lights
        for lx, ly in ((x0 - 2, y0 - 2), (x0 - 2, y1 + 2), (x1 + 0.5, y0 - 2), (x1 + 0.5, y1 + 2)):
            z = self.h((lx, ly))
            box(m, "Metal", (lx, ly), (0.4, 0.4), z - 0.5, z + 20.0)
            box(m, "Metal", (lx, ly), (2.4, 0.6), z + 19.0, z + 20.4, yaw=bearing((lx, ly), (cx, cy)) + 90)
        # chain-link fence posts and top rail round the field (gaps at the bleachers)
        ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0)]
        for a, b in zip(ring, ring[1:]):
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            n = int(seg / 3.0)
            for i in range(n):
                p = (a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n)
                if abs(p[0] - x1) < 0.01 and by0 - 1 < p[1] < by1 + 1:
                    continue
                box(m, "Metal", p, (0.08, 0.08), level - 0.3, level + 1.8)
        anchors = {
            "field_centre": anchor((cx, cy), level, 90.0),
            "home_bleachers": anchor(((bx0 + back) / 2, cy), (level + top) / 2, 180.0,
                                     "Facing west: the field, then the town and the Falls beyond."),
            "press_box": anchor((back - 1.5, cy), pb, 180.0),
            "scoreboard": anchor((cx, y1 + 4.0), self.h((cx, y1 + 4.0)), -90.0, "PIKES on the board."),
        }
        self.data["schoolhouse"] = {"mesh": mesh_path("SM_ITH_Town_Landmark_School"), "simLot": "Schoolhouse",
                                    "fieldLevel": round(level * CM, 1), "anchors": anchors}

    # ------------------------------------------------------------------ the cemetery
    def near_road(self, p, margin):
        for e in self.gen.roads["edges"]:
            half = e["width"] / 200.0 + e["sidewalk"] / 100.0 + margin
            pts = [(q[0] / CM, q[1] / CM) for q in e["shape"]]
            for a, b in zip(pts, pts[1:]):
                if dist_point_segment(p, a, b) < half:
                    return True
        return False

    def in_lot(self, p, lot, margin):
        loc, yaw = lot["transform"]["location"], math.radians(lot["transform"]["yaw"])
        dx, dy = p[0] - loc[0] / CM, p[1] - loc[1] / CM
        lx = dx * math.cos(yaw) + dy * math.sin(yaw)
        ly = -dx * math.sin(yaw) + dy * math.cos(yaw)
        fx, fy = lot["footprint"][0] / 200.0 + margin, lot["footprint"][1] / 200.0 + margin
        return abs(lx) < fx and abs(ly) < fy

    def cemetery(self):
        m = self.mesh("SM_ITH_Town_Landmark_Cemetery")
        lot = self.lots["Cemetery"]
        pc, ps = lot["parcel"]["centre"], lot["parcel"]["size"]
        cx, cy = pc[0] / CM, pc[1] / CM
        hx, hy = ps[0] / 200.0, ps[1] / 200.0
        x0, x1, y0, y1 = cx - hx, cx + hx, cy - hy, cy + hy
        falls = tuple(self.plan["river"]["falls"]["plungePool"])

        def clear(p, margin):
            return not self.near_road(p, margin) and not self.in_lot(p, lot, margin)

        # boundary wall, 1 m of fieldstone, broken where a road or the lodge comes through
        ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0)]
        for a, b in zip(ring, ring[1:]):
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            n = int(math.ceil(seg / 2.5))
            yaw = bearing(a, b)
            for i in range(n):
                p0 = (a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n)
                p1 = (a[0] + (b[0] - a[0]) * (i + 1) / n, a[1] + (b[1] - a[1]) * (i + 1) / n)
                mid = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2)
                if not (clear(p0, 1.0) and clear(p1, 1.0)):
                    continue
                zs = [self.h(p0), self.h(p1), self.h(mid)]
                box(m, "Stone", mid, (seg / n + 0.05, 0.5), min(zs) - 0.4, max(zs) + 1.0, yaw=yaw)

        # founders' row along the top (north) of the grounds, every stone facing the Falls
        n_founders = 12
        fy = y1 - 8.0
        fx0, fx1 = x0 + 12.0, x1 - 12.0
        founders = []
        for i in range(n_founders):
            p = (fx0 + (fx1 - fx0) * i / (n_founders - 1), fy)
            yaw = bearing(p, falls)
            z = self.h(p)
            box(m, "Stone", p, (1.2, 1.6), z - 0.3, z + 0.5, yaw=yaw)
            box(m, "Stone", p, (0.6, 0.6), z + 0.5, z + 3.0, yaw=yaw)
            founders.append(p)
        # gravel aisles: one along the founders' row, one down the middle to the lodge
        loc = lot["transform"]["location"]
        lodge = (loc[0] / CM, loc[1] / CM)
        aisle_y = fy - 3.0
        aisle_x = (x0 + x1) / 2
        for a, b in (((x0 + 2, aisle_y), (x1 - 2, aisle_y)), ((aisle_x, aisle_y), (aisle_x, y0 + 2))):
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            n = int(math.ceil(seg / 4.0))
            for i in range(n):
                p0 = (a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n)
                p1 = (a[0] + (b[0] - a[0]) * (i + 1) / n, a[1] + (b[1] - a[1]) * (i + 1) / n)
                mid = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2)
                if not clear(mid, 0.5):
                    continue
                zs = [self.h(p0), self.h(p1), self.h(mid)]
                box(m, "Path", mid, (seg / n + 0.05, 2.4), min(zs) - 0.2, max(zs) + 0.04, yaw=bearing(a, b))

        # plots: founders first, then rows downhill (south), each row west to east; a grave
        # runs 3.0 m along its stone's facing (about east, to the Falls), 1.6 m between rows
        plots = [{"location": cm3(p, self.h(p)), "yaw": round(bearing(p, falls), 1), "founders": True}
                 for p in founders]
        row_y = aisle_y - 3.5
        while row_y > y0 + 3.0:
            x = x0 + 3.0
            while x < x1 - 3.0:
                p = (x, row_y)
                if abs(x - aisle_x) > 2.4 and clear(p, 2.0):
                    plots.append({"location": cm3(p, self.h(p)), "yaw": round(bearing(p, falls), 1)})
                x += 3.0
            row_y -= 1.6
        self.plots = plots
        self.data["cemetery"] = {
            "mesh": mesh_path("SM_ITH_Town_Landmark_Cemetery"), "simLot": "Cemetery",
            "anchors": {
                "founders_row": anchor(((fx0 + fx1) / 2, fy), self.h(((fx0 + fx1) / 2, fy)), bearing(((fx0 + fx1) / 2, fy), falls),
                                       "Twelve stones; dress a founding family's name only when the seed founded it."),
                "gate": anchor(lodge, self.h(lodge), lot["transform"]["yaw"]),
            },
            "plotCount": len(plots),
        }

    # ------------------------------------------------------------------ town hall
    def town_hall(self):
        lot = self.lots["Town Hall"]
        loc = lot["transform"]["location"]
        sl = [s for s in self.plan["sightlines"] if "town hall clock" in s.get("_note", "")][0]
        self.data["town_hall"] = {
            "mesh": None, "simLot": "Town Hall",
            "_doc": "On Slice's Wren Street: the building is World's town_hall recipe, placed by Slice. Town adds no geometry; the sightline says what the clock must clear.",
            "anchors": {
                "clock_sightline_from": anchor(tuple(sl["from"]), self.h(tuple(sl["from"])) + 1.7,
                                               bearing(tuple(sl["from"]), (loc[0] / CM, loc[1] / CM)),
                                               "Coming in from the south, the clock is the first civic thing you see."),
            },
        }

    def run(self):
        self.falls()
        self.school()
        self.cemetery()
        self.town_hall()
        return self

    def doc(self):
        return {
            "schema": 1,
            "credit": "A game by Apoth/TP",
            "_doc": "Generated by SourceArt/Town/Tools/landmarks.py from town_plan.json; do not edit. Locations are cm, UE axes (+X east, +Y north, Z 0 = Wren Street), yaw in degrees pointing local +X. Meshes import to the paths given and sit at the world origin.",
            "planHash": tg.plan_hash(),
            "landmarks": self.data,
            "cemeteryPlots": {
                "_doc": "Burial order: founders' row first, then each row downhill, west to east. A stone stands at the location, its face toward the Falls (yaw).",
                "plots": [[p["location"][0], p["location"][1], p["location"][2], p["yaw"]] for p in self.plots],
                "founders": sum(1 for p in self.plots if p.get("founders")),
            },
        }


def dumps(doc):
    """Indented JSON, but one plot per line (thousands of them)."""
    plots = doc["cemeteryPlots"]["plots"]
    doc["cemeteryPlots"]["plots"] = "@PLOTS@"
    text = json.dumps(doc, indent=1, ensure_ascii=False) + "\n"
    rows = ",\n   ".join(json.dumps(p) for p in plots)
    doc["cemeteryPlots"]["plots"] = plots
    return text.replace('"@PLOTS@"', "[\n   " + rows + "\n  ]")


def build(gen=None):
    gen = gen or tg.generate()
    return Landmarks(gen).run()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=os.path.join(tg.ROOT, "SourceArt", "Town", "Generated"))
    ap.add_argument("--check", action="store_true", help="fail if Data/Town/landmarks.json would change")
    ap.add_argument("--meshes-only", action="store_true", help="write the .glb files, leave Data/Town alone")
    args = ap.parse_args(argv)
    b = build()
    text = dumps(b.doc())
    if args.check:
        with open(DATA_OUT, encoding="utf-8") as f:
            if f.read().replace("\r\n", "\n") != text:
                print("Data/Town/landmarks.json is stale: run SourceArt/Town/Tools/landmarks.py")
                return 1
        print("landmarks.json current: %d landmarks, %d plots" % (len(b.data), len(b.plots)))
        return 0
    if not args.meshes_only:
        with open(DATA_OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    os.makedirs(args.out, exist_ok=True)
    for mesh in b.meshes.values():
        path = os.path.join(args.out, mesh.name + ".glb")
        tm.write_glb(mesh, path, {"planHash": tg.plan_hash()})
        print("%s: %d triangles" % (path, mesh.triangle_count()))
    print("%s: %d landmarks, %d plots" % (DATA_OUT, len(b.data), len(b.plots)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
