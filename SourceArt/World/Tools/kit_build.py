"""kit_build -- kitgen builders for the Build studio's build-and-buy pieces (BLD-04 / COL-13).

"It's History", a game by Apoth/TP.

Modules are listed in Data/World/kit_build.json (merged into kit.json via "module_files"); the
catalog that names them is Data/Build/catalog.csv (owned by Build). kitgen.register_builder_modules()
imports this file and merges BUILDERS (and SLOT_PREVIEW, preview colours for the new slots).

Placeholders only: final art replaces each mesh later with the same name, size, pivot and slots.
Same rules as the building kit: cm, UE axes (X out of the front, Y along it, Z up), pivot at the
bottom-left-back corner, every module inside [0,sx] x [0,sy] x [0,sz]. Furniture faces +X (its back
sits against a wall at X = 0). Below-grade pieces (basement, pool) keep the pivot at their lowest
point; kit_build.json "grade_z" says where ground level is inside the module.

Survivor pieces (catalog survivor=1) get a "remnant" variant: the ruin / empty-lot look from
SourceArt/World/Docs/BuildKit.md.

kitgen imports this file while it is still loading (and, run as a script, kitgen is "__main__"),
so kitgen is never imported at module level here: _kg() finds the loaded kitgen when a builder runs.
"""
from __future__ import annotations

import math
import sys

# Preview colours for glTF viewers only (slot -> palette group, key, metallic, roughness).
SLOT_PREVIEW = {
    "Floor": ("masonry", "concrete", 0.0, 0.9),
    "Wood": ("wood", "fresh", 0.0, 0.7),
    "Fabric": ("siding", "sage", 0.0, 0.95),
    "Foliage": ("foliage", "summer", 0.0, 0.9),
    "Water": ("glass", "day", 0.0, 0.05),
    "Decal": ("decay", "soot", 0.0, 0.9),
}


def _kg():
    """The loaded kitgen module (imported as kitgen, or run as __main__)."""
    for name in ("kitgen", "__main__"):
        mod = sys.modules.get(name)
        if mod is not None and hasattr(mod, "ModuleMesh") and hasattr(mod, "register_builder_modules"):
            return mod
    import kitgen  # noqa: WPS433 -- only reached when a builder is called without kitgen loaded
    return kitgen


# --------------------------------------------------------------------------
# small helpers (geometry that kitgen does not have; they build on kitgen.Solid)
# --------------------------------------------------------------------------
def _h(i, salt=0):
    """Deterministic hash -> [0,1). Placeholder jitter never uses a random generator."""
    x = (i * 2654435761 + salt * 40503 + 12345) & 0xFFFFFFFF
    x ^= x >> 13
    x = (x * 1274126177) & 0xFFFFFFFF
    x ^= x >> 16
    return x / 4294967296.0


def ngon(cx, cy, r, n=8, phase=None):
    """Regular polygon; default phase puts flat faces on the axes (extent = apothem)."""
    if phase is None:
        phase = math.pi / n
    return [(cx + r * math.cos(phase + 2 * math.pi * k / n), cy + r * math.sin(phase + 2 * math.pi * k / n))
            for k in range(n)]


def cyl(m, slot, axis, c0, c1, r, a, b, n=8, bevel=1.0, no_bevel=()):
    """Faceted cylinder along `axis` from a to b; (c0, c1) is the centre in kitgen's prism plane."""
    m.prism(slot, axis, ngon(c0, c1, r, n), a, b, bevel, no_bevel)


def rot_rect(cx, cy, w, h, deg):
    a = math.radians(deg)
    ca, sa = math.cos(a), math.sin(a)
    pts = []
    for (u, v) in ((-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)):
        pts.append((cx + u * ca - v * sa, cy + u * sa + v * ca))
    return pts


def clip_poly(poly, idx, lo=None, hi=None):
    """Clip a convex 2D polygon to lo <= p[idx] <= hi (Sutherland-Hodgman, one axis)."""
    def clip(pts, keep, val):
        out = []
        for i in range(len(pts)):
            p, q = pts[i], pts[(i + 1) % len(pts)]
            pin, qin = keep(p[idx]), keep(q[idx])
            if pin:
                out.append(p)
            if pin != qin:
                t = (val - p[idx]) / (q[idx] - p[idx])
                out.append((p[0] + t * (q[0] - p[0]), p[1] + t * (q[1] - p[1])))
        return out
    pts = list(poly)
    if lo is not None:
        pts = clip(pts, lambda v: v >= lo, lo)
    if hi is not None and pts:
        pts = clip(pts, lambda v: v <= hi, hi)
    return pts


def bar_poly(p0, p1, hw):
    """Rectangle of half-width hw around the 2D segment p0-p1."""
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    ln = math.hypot(dx, dy)
    nx, ny = -dy / ln * hw, dx / ln * hw
    return [(p0[0] + nx, p0[1] + ny), (p1[0] + nx, p1[1] + ny), (p1[0] - nx, p1[1] - ny), (p0[0] - nx, p0[1] - ny)]


def bar(m, slot, axis, p0, p1, hw, a, b, bevel=1.0, clip=None):
    """Straight beam in the plane across `axis` (thickness a..b along it). clip: [(idx, lo, hi)]."""
    poly = bar_poly(p0, p1, hw)
    for (idx, lo, hi) in clip or ():
        poly = clip_poly(poly, idx, lo, hi)
    if len(poly) >= 3:
        m.prism(slot, axis, poly, a, b, bevel)


def blob(m, slot, c, r, bevel=0.0):
    """Faceted ellipsoid (26 face directions). Axis faces sit exactly at c +/- r, so extents are exact."""
    K = _kg()
    normals, offsets, labels = [], [], []
    k = 0
    for i in (-1, 0, 1):
        for j in (-1, 0, 1):
            for l in (-1, 0, 1):
                if i == j == l == 0:
                    continue
                ln = math.sqrt(i * i + j * j + l * l)
                n = (i / ln, j / ln, l / ln)
                d = n[0] * c[0] + n[1] * c[1] + n[2] * c[2] + math.sqrt(
                    (r[0] * n[0]) ** 2 + (r[1] * n[1]) ** 2 + (r[2] * n[2]) ** 2)
                normals.append(n)
                offsets.append(d)
                labels.append(f"b{k}")
                k += 1
    m.add(slot, K.Solid(normals, offsets, labels), bevel)


def frustum(m, slot, cx, cy, z0, z1, r0, r1, n=8, bevel=0.0):
    """Tapered n-sided post (trunks, turned legs). r0/r1 are apothems at z0/z1."""
    K = _kg()
    s = (r0 - r1) / (z1 - z0)
    normals, offsets, labels = [(0, 0, -1), (0, 0, 1)], [-z0, z1], ["-z", "+z"]
    for k in range(n):
        phi = 2 * math.pi * k / n
        c, si = math.cos(phi), math.sin(phi)
        normals.append((c, si, s))
        offsets.append(cx * c + cy * si + r0 + s * z0)
        labels.append(f"s{k}")
    m.add(slot, K.Solid(normals, offsets, labels), bevel, ("-z",))


# --------------------------------------------------------------------------
# yard and structure pieces
# --------------------------------------------------------------------------
def _block_wall(m, x0, x1, y0, y1, z0, top, course=20.0, broken=None, salt=0):
    """Concrete-block wall as courses (alternate courses inset 0.6 cm so the joints read).

    broken: None for a whole wall, else the wall breaks into 40 cm blocks above `broken` cm and
    each block column stops at a seeded height (ruin look)."""
    along_y = (y1 - y0) > (x1 - x0)
    n = int(round((top - z0) / course))
    full_to = top if broken is None else broken
    for i in range(n):
        za, zb = z0 + i * course, min(top, z0 + (i + 1) * course)
        if zb <= full_to + 1e-6:
            ins = 0.6 if i % 2 else 0.0
            if along_y:
                m.box("Wall", (x0 + ins, y0, za), (x1 - ins, y1, zb), 1.0)
            else:
                m.box("Wall", (x0, y0 + ins, za), (x1, y1 - ins, zb), 1.0)
            continue
        # broken courses: per-block, stepped
        L = (y1 - y0) if along_y else (x1 - x0)
        nb = max(1, int(L // 40))
        for b in range(nb):
            lim = full_to + (top - full_to) * _h(b, salt)
            if zb > lim:
                continue
            off = (i % 2) * 20.0
            a = b * L / nb + (off if b > 0 else 0)
            e = min(L, (b + 1) * L / nb + off)
            if e - a < 8:
                continue
            if along_y:
                m.box("Wall", (x0, y0 + a, za), (x1, y0 + e - 0.8, zb), 1.0)
            else:
                m.box("Wall", (x0 + a, y0, za), (x0 + e - 0.8, y1, zb), 1.0)


def b_basement(m, sx, sy, sz, v):
    """Poured slab + concrete-block walls on all four sides, bond beam on top (grade = sz)."""
    v = v or "intact"
    t = 20.0
    ruin = v == "remnant"
    walls = [((0, t), (0, sy)), ((sx - t, sx), (0, sy)), ((t, sx - t), (0, t)), ((t, sx - t), (sy - t, sy))]
    for k, ((x0, x1), (y0, y1)) in enumerate(walls):
        if ruin:
            _block_wall(m, x0, x1, y0, y1, 0, sz - 30, broken=sz * (0.35 + 0.2 * _h(k, 7)), salt=k + 11)
        else:
            _block_wall(m, x0, x1, y0, y1, 0, sz - 14)
            m.box("Wall", (x0, y0, sz - 14), (x1, y1, sz), 2.0)  # bond beam under the sill plate
    # slab with a floor drain and a damp patch
    if not ruin:
        m.box("Floor", (t, t, 0), (sx - t, sy - t, 10), 1.0)
        m.box("Floor", (sx / 2 - 10, sy / 2 - 10, 10), (sx / 2 + 10, sy / 2 + 10, 10.6), 0.3)
        m.prism("Water", "z", [(120, 120), (175, 112), (196, 140), (184, 172), (138, 180), (112, 156)], 10, 10.4, 0)
        # lally column and a shelf of jars: the room was used
        cyl(m, "Wall", "z", 150, 150, 5, 10, sz - 14, 8, 0.8)
        m.box("Wall", (t, 30, 120), (t + 30, 130, 124), 1.0)
        for i in range(5):
            cyl(m, "Wall", "z", t + 15, 42 + 20 * i, 4.5, 124, 136 + 4 * _h(i, 3), 8, 0.8)
    else:
        # cracked slab plates (one tilted), rubble, standing water
        plates = [((t, t), (140, 155)), ((143, t), (sx - t, 128)), ((143, 131), (sx - t, sy - t))]
        for (lo, hi) in plates:
            m.box("Floor", (lo[0], lo[1], 0), (hi[0], hi[1], 10), 1.0)
        m.prism("Floor", "y", [(t, 0), (140, 0), (140, 16), (t, 6)], 158, sy - t, 1.0)
        for i in range(9):
            x = t + 15 + (sx - 2 * t - 40) * _h(i, 21)
            y = t + 15 + (sy - 2 * t - 40) * _h(i, 22)
            m.prism("Wall", "z", rot_rect(x, y, 40, 20, 90 * _h(i, 23)), 10, 30 + 12 * _h(i, 24), 1.0)
        m.box("Water", (t, t, 10), (sx - t, sy - t, 34), 0)


def b_stairs(m, sx, sy, sz, v):
    """Switchback (U) stair: flight up +Y, half landing, flight back -Y to the floor above.

    16 equal risers of 18.75 cm (building code: <= 19), 28.57 cm going (200 cm per 7 treads), the same
    going as SM_Stairs_L (kit_interior.py). The 16th riser steps from the last tread at Y 0..28.6 onto
    the floor of the cell beyond -Y."""
    n = 8                      # risers per flight, 16 in all
    r = sz / (2 * n)
    run = 200.0
    tr = run / (n - 1)         # 7 treads per flight
    w1 = (0.0, 140.0)          # flight 1 width in X
    w2 = (160.0, sx)           # flight 2
    land = sz / 2
    # flight 1 (Floor treads, Trim risers)
    for i in range(n - 1):
        y0, y1 = i * tr, (i + 1) * tr
        ztop = (i + 1) * r
        m.box("Floor", (w1[0] + 4, y0, ztop - 4), (w1[1] - 4, y1 + 2.5, ztop), 1.0)
        m.box("Trim", (w1[0] + 4, y0, ztop - r), (w1[1] - 4, y0 + 2, ztop - 4), 0.5)
    # landing across the full width
    m.box("Floor", (0, run, land - 4), (sx, sy, land), 1.5)
    m.box("Trim", (0, run, land - r), (sx, run + 2, land - 4), 0.5)
    m.box("Trim", (0, run + 2, land - 24), (sx, sy, land - 4), 1.0)     # landing joists
    for (x0, x1) in ((140, 150), (150, 160)):
        m.box("Trim", (x0, run + 2, 0), (x1, run + 12, land - 24), 1.0)  # landing posts
    # flight 2
    for j in range(n - 1):
        y1 = run - j * tr
        y0 = max(0.0, y1 - tr)
        ztop = land + (j + 1) * r
        m.box("Floor", (w2[0] + 4, y0 - (2.5 if y0 > 0 else 0), ztop - 4), (w2[1] - 4, y1, ztop), 1.0)
        m.box("Trim", (w2[0] + 4, y1 - 2, ztop - r), (w2[1] - 4, y1, ztop - 4), 0.5)
    # stringers (sloped beams, 30 cm deep)
    for (x0, x1) in ((0, 4), (136, 140)):
        bar(m, "Trim", "x", (0, 0), (run, land), 15, x0, x1, 1.0, clip=[(1, 0, None), (0, 0, run)])
    for (x0, x1) in ((160, 164), (sx - 4, sx)):
        bar(m, "Trim", "x", (run, land), (0, sz), 15, x0, x1, 1.0, clip=[(1, land - 20, sz), (0, 0, run)])
    # balustrade on the open well: newels, sloped handrail, square balusters
    m.box("Trim", (140, 0, 0), (150, 8, 108), 1.5)
    m.box("Trim", (139, -0.0, 104), (151, 9, 110), 1.5)
    bar(m, "Trim", "x", (4, 104), (run, land + 92), 3, 142, 148, 1.0, clip=[(0, 4, run)])
    for i in range(n - 1):
        yc = (i + 0.5) * tr
        m.box("Trim", (143.5, yc - 1.5, (i + 1) * r), (146.5, yc + 1.5, (i + 1) * r + 90 + 0.5 * tr * land / run), 0.5)
    m.box("Trim", (150, run + 2, land), (160, run + 12, land + 100), 1.5)       # newel on the landing
    bar(m, "Trim", "x", (run + 6, land + 96), (0, sz + 96), 3, 156, 162, 1.0, clip=[(1, None, sz - 2)])
    for j in range(n - 1):
        yc = run - (j + 0.5) * tr
        ztop = land + (j + 1) * r
        hi = min(sz - 4, ztop + 90 + 0.5 * tr * land / run)
        if hi - ztop > 10:
            m.box("Trim", (157.5, yc - 1.5, ztop), (160.5, yc + 1.5, hi), 0.5)
    # wall-side handrail on brackets (flight 1)
    bar(m, "Trim", "x", (10, 92), (run - 6, land + 88), 2.5, 6, 10, 1.0)
    for yb in (40.0, 160.0):
        m.box("Trim", (4, yb - 1, yb * land / run + 80), (8, yb + 1, yb * land / run + 88), 0.5)


def b_deck(m, sx, sy, sz, v):
    """Raised timber deck: posts on pads, two beams, joists at 40 cm, 14 cm boards with 1 cm gaps."""
    top = sz
    for (x0, x1) in ((20, 32), (sx - 32, sx - 20)):
        for (y0, y1) in ((10, 22), (sy / 2 - 6, sy / 2 + 6), (sy - 22, sy - 10)):
            m.box("Floor", (x0 - 6, y0 - 6, 0), (x1 + 6, y1 + 6, 6), 1.5)   # concrete pads
            m.box("Trim", (x0, y0, 6), (x1, y1, top - 32), 1.5)
        m.box("Trim", (x0 - 2, 0, top - 32), (x1 + 2, sy, top - 20), 1.5, ("-y", "+y"))
    for k in range(8):
        yc = 4 + k * (sy - 8) / 7
        m.box("Trim", (4, yc - 2.5, top - 20), (sx - 4, yc + 2.5, top - 4), 1.0)
    for (x0, x1) in ((0, 4), (sx - 4, sx)):
        m.box("Trim", (x0, 0, top - 20), (x1, sy, top - 4), 1.0, ("-y", "+y"))
    nb = 20
    pitch = sx / nb
    for k in range(nb):
        x0 = k * pitch
        sag = 0.25 * _h(k, 5)       # boards cup a little
        m.box("Floor", (x0, 0, top - 4 - sag), (x0 + pitch - 1, sy, top - sag), 1.0, ("-y", "+y"))


def _pool(m, X, Y, remnant, grade=180.0, top=190.0):
    t = 20.0
    coping = 30.0
    deep_end = 0.4 * X
    if not remnant:
        for (lo, hi) in (((0, 0, 0), (t, Y, grade)), ((X - t, 0, 0), (X, Y, grade)),
                         ((t, 0, 0), (X - t, t, grade)), ((t, Y - t, 0), (X - t, Y, grade))):
            m.box("Wall", lo, hi, 0)
    else:
        # cracked shell: wall tops break into 60 cm panels at seeded heights near the shallow end
        for k, ((x0, x1), (y0, y1)) in enumerate((((0, t), (0, Y)), ((X - t, X), (0, Y)),
                                                   ((t, X - t), (0, t)), ((t, X - t), (Y - t, Y)))):
            along_y = (y1 - y0) > (x1 - x0)
            L = (y1 - y0) if along_y else (x1 - x0)
            nb = int(L // 60)
            for b in range(nb):
                a, e = b * L / nb, (b + 1) * L / nb - (1.5 if b < nb - 1 else 0)
                hgt = grade if _h(b, k + 40) > 0.3 else grade - 20 - 50 * _h(b, k + 41)
                if along_y:
                    m.box("Wall", (x0, y0 + a, 0), (x1, y0 + e, hgt), 0)
                else:
                    m.box("Wall", (x0 + a, y0, 0), (x0 + e, y1, hgt), 0)
    # floor: deep end, slope, shallow end
    m.box("Floor", (t, t, 0), (X - t, Y - t, 20), 0)
    m.prism("Floor", "y", [(deep_end, 20), (X - t, 20), (X - t, 90), (0.6 * X, 90)], t, Y - t, 0)
    # shallow-end corner steps
    for k, (dx, ztop) in enumerate(((120, 120), (80, 150))):
        m.box("Floor", (X - t - dx, t, 90), (X - t, t + 150, ztop), 2.0)
    # waterline tile band
    for (lo, hi) in (((t, t, 150), (t + 1, Y - t, 175)), ((X - t - 1, t, 150), (X - t, Y - t, 175)),
                     ((t + 1, t, 150), (X - t - 1, t + 1, 175)), ((t + 1, Y - t - 1, 150), (X - t - 1, Y - t, 175))):
        if remnant and lo[0] > X / 2:
            continue
        m.box("Floor", lo, hi, 0)
    if not remnant:
        m.box("Water", (t + 1, t + 1, 160), (X - t - 1, Y - t - 1, 164), 0)
    # coping (Trim): bullnose slabs, 10 cm proud of grade
    segs = []
    for x in range(0, int(X), 60):
        segs.append(((x, 0), (min(X, x + 60), coping)))
        segs.append(((x, Y - coping), (min(X, x + 60), Y)))
    for y in range(int(coping), int(Y - coping), 60):
        segs.append(((0, y), (coping, min(Y - coping, y + 60))))
        segs.append(((X - coping, y), (X, min(Y - coping, y + 60))))
    for i, (lo, hi) in enumerate(segs):
        if remnant and _h(i, 50) < 0.35:
            continue
        lift = 3 * _h(i, 51) if remnant else 0.0
        m.box("Trim", (lo[0], lo[1], grade - lift), (hi[0] - 0.6, hi[1] - 0.6, top - lift), 1.5)
    # deep-end ladder (Metal): two rails and three treads, just inside the coping lip
    yl = Y / 2
    rails = (yl - 25, yl + 25) if not remnant else (yl - 25,)
    for yc in rails:
        cyl(m, "Metal", "z", t + 13, yc, 2.2, 40, grade - 4, 8, 0.6)
    if not remnant:
        for z in (70.0, 100.0, 130.0):
            m.box("Metal", (t + 6, yl - 25, z), (t + 16, yl + 25, z + 2), 0.5)
    else:
        m.box("Metal", (t + 6, yl - 25, 100), (t + 16, yl - 2, 102), 0.5)
        # leaves and silt in the deep end, a fallen coping slab, a tilted floor plate
        for i in range(10):
            cx = t + 30 + (deep_end - 60) * _h(i, 60)
            cy = t + 30 + (Y - 2 * t - 60) * _h(i, 61)
            blob(m, "Floor", (cx, cy, 22), (18 + 14 * _h(i, 62), 16 + 14 * _h(i, 63), 5))
        m.prism("Trim", "y", [(t + 40, 20), (t + 100, 20), (t + 100, 30), (t + 40, 24)], t + 60, t + 90, 1.0)
        m.prism("Floor", "y", [(0.45 * X, 20), (0.6 * X, 30), (0.6 * X, 38), (0.45 * X, 28)], Y / 2, Y - t - 10, 1.0)


POOL_SIZES = {"large": (1200.0, 900.0), "small": (900.0, 600.0)}


def b_pool(m, sx, sy, sz, v):
    """In-ground pool: block shell, sloped floor (deep end at -X), corner steps, coping, ladder, water.

    Variants: large (3x4 cells, the base mesh), small (2x3), and a cracked, empty, leaf-filled
    *_remnant of each. Grade is at Z 180; coping stands 10 cm proud."""
    v = v or "large"
    size_key = "small" if v.startswith("small") else "large"
    X, Y = POOL_SIZES[size_key]
    _pool(m, X, Y, v.endswith("remnant"))


def b_path(m, sx, sy, sz, v):
    """Stepping-slab path along X, slabs set in a 2 cm lawn plate (tiles along X)."""
    m.box("Ground", (0, 0, 0), (sx, sy, 2), 0)
    for i in range(5):
        cx = 30 + 60 * i + 6 * (_h(i, 1) - 0.5)
        cy = sy / 2 + 14 * (_h(i, 2) - 0.5)
        m.prism("Floor", "z", rot_rect(cx, cy, 46, 66 + 6 * _h(i, 3), 8 * (_h(i, 4) - 0.5)), 0, sz - 0.6 * _h(i, 5), 1.5)
    for i in range(14):   # loose gravel kicked onto the lawn
        cx = 15 + (sx - 30) * _h(i, 11)
        cy = sy / 2 + 60 * (_h(i, 12) - 0.5)
        m.box("Floor", (cx - 2, cy - 2, 2), (cx + 2, cy + 1.5, 3.2), 0.5)


def b_driveway(m, sx, sy, sz, v):
    """Asphalt driveway (300 wide, 600 deep; the street end is +X) with a concrete apron and an oil stain."""
    m.box("Floor", (0, 0, 0), (sx - 60, sy, sz - 1), 2.0, ("-x",))
    m.box("Floor", (sx - 59, 0, 0), (sx, sy, sz), 1.5)            # apron slab at the curb cut
    m.box("Floor", (sx - 59, 10, sz - 0.5), (sx - 50, sy - 10, sz), 0.5)
    m.prism("Decal", "z", [(250, 120), (300, 108), (330, 130), (322, 170), (280, 182), (246, 160)], sz - 1, sz - 0.9, 0)
    m.prism("Decal", "z", [(400, 135), (418, 130), (424, 146), (408, 154)], sz - 1, sz - 0.9, 0)
    # hairline crack patched with tar
    m.prism("Decal", "z", bar_poly((40, 60), (180, 92), 1.2), sz - 1, sz - 0.9, 0)


def b_patio(m, sx, sy, sz, v):
    """Precast slabs (5 x 5 of 58 cm, 2 cm joints) on a mortar bed."""
    m.box("Floor", (0, 0, 0), (sx, sy, 4), 0)
    n = 5
    p = sx / n
    for i in range(n):
        for j in range(n):
            lip = 0.4 * _h(i * n + j, 9)
            m.box("Floor", (i * p + 1, j * p + 1, 4), ((i + 1) * p - 1, (j + 1) * p - 1, sz - lip), 1.5)
    # the edge course is set 1 cm proud at the house side
    m.box("Floor", (0, 0, 4), (1, sy, sz), 0)


def b_hedge(m, sx, sy, sz, v):
    """Clipped privet hedge: rounded-top body plus lumps on the faces (tiles along Y)."""
    prof = [(6, 0), (sx - 6, 0), (sx - 6, sz - 30), (sx - 14, sz - 8), (sx - 30, sz - 1),
            (30, sz - 1), (14, sz - 8), (6, sz - 30)]
    m.prism("Foliage", "y", prof, 0, sy, 4.0, ("-y", "+y"))
    for i in range(6):
        yc = 30 + i * 46 + 8 * _h(i, 31)
        side = i % 2
        rx = 10 + 4 * _h(i, 32)
        cx = rx if side == 0 else sx - rx
        blob(m, "Foliage", (cx, yc, 50 + 50 * _h(i, 33)), (rx, 26, 34))
    for i in range(4):
        blob(m, "Foliage", (sx / 2, 40 + i * 75, sz - 10), (26, 30, 10))


def _brick_courses(m, x0, x1, y0, y1, z0, z1, course=7.5, tops=None, seg=25.0):
    """Brick wall body as courses with recessed mortar joints. tops(j) -> max z for segment j (ruin)."""
    n = int(round((z1 - z0) / course))
    L = y1 - y0
    nseg = max(1, int(L // seg))
    for i in range(n):
        za, zb = z0 + i * course, z0 + (i + 1) * course
        if tops is None:
            m.box("Wall", (x0, y0, za + 1.0), (x1, y1, zb), 0.6, ("-y", "+y"))
            m.box("Wall", (x0 + 0.8, y0, za), (x1 - 0.8, y1, za + 1.0), 0, ("-y", "+y"))
        else:
            for j in range(nseg):
                if zb > tops(j):
                    continue
                off = 0.5 * seg * (i % 2)
                a = y0 + j * L / nseg + (off if j else 0)
                e = min(y1, y0 + (j + 1) * L / nseg + off)
                m.box("Wall", (x0, a, za + 1.0), (x1, e - 1.0, zb), 0.6)


def b_garden_wall(m, sx, sy, sz, v):
    """Brick garden wall: a pier every module (at Y 0..40), 30 cm wall, concrete footing, coping."""
    v = v or "intact"
    pier = 40.0
    m.box("Wall", (0, 0, 0), (sx, sy, 10), 1.0, ("+y",))                       # footing
    if v != "remnant":
        _brick_courses(m, 0, sx, 0, pier, 10, sz - 8)
        m.box("Trim", (0, 0, sz - 8), (sx, pier, sz), 2.0)                     # pier cap
        _brick_courses(m, 5, sx - 5, pier, sy, 10, sz - 22)
        m.prism("Trim", "y", [(2, sz - 22), (sx - 2, sz - 22), (sx - 2, sz - 17), (sx / 2, sz - 12), (2, sz - 17)],
                pier, sy, 1.5, ("+y",))
    else:
        _brick_courses(m, 0, sx, 0, pier, 10, sz - 8)
        m.box("Trim", (0, 0, sz - 8), (sx, pier - 6, sz - 2), 2.0)               # cap slipped
        tops = lambda j: 10 + (sz - 32) * (0.15 + 0.85 * _h(j, 70) ** 1.6)
        _brick_courses(m, 5, sx - 5, pier, sy, 10, sz - 22, tops=tops)
        for i in range(3):                                                      # surviving coping pieces
            y0 = pier + 20 + i * 85 * _h(i, 72)
            if _h(i, 73) < 0.5:
                m.prism("Trim", "y", [(2, 2), (sx - 2, 2), (sx - 2, 7), (sx / 2, 12), (2, 7)], y0, y0 + 30, 1.5)
        for i in range(12):                                                     # fallen bricks
            cx = (sx + 20) * _h(i, 74) - 10
            cx = min(max(cx, 12), sx - 12)
            cy = pier + 12 + (sy - pier - 24) * _h(i, 75)
            m.prism("Wall", "z", rot_rect(cx, cy, 10, 21.5, 180 * _h(i, 76)), 10, 16.5, 0.6)


def b_garden_bed(m, sx, sy, sz, v):
    """Raised bed: two courses of timber sleepers, soil, rows of greens and staked tomatoes."""
    for k, (za, zb) in enumerate(((0, 15), (15, 30))):
        m.box("Wood", (0, 0, za), (sx, 12, zb), 1.5)
        m.box("Wood", (0, sy - 12, za), (sx, sy, zb), 1.5)
        m.box("Wood", (0, 12, za), (12, sy - 12, zb), 1.5)
        m.box("Wood", (sx - 12, 12, za), (sx, sy - 12, zb), 1.5)
    m.box("Ground", (12, 12, 0), (sx - 12, sy - 12, 25), 0)
    for r in range(3):              # rows of greens
        for i in range(7):
            cx = 40 + r * 55 + 6 * _h(r * 7 + i, 80)
            cy = 30 + i * 36 + 6 * _h(r * 7 + i, 81)
            blob(m, "Foliage", (cx, cy, 28), (13 + 4 * _h(i, 82), 13, 8 + 4 * _h(i, 83)))
    for i in range(4):              # tomatoes on stakes at the back of the bed
        cx, cy = 235, 45 + i * 70
        m.box("Wood", (cx - 1.5, cy - 1.5, 25), (cx + 1.5, cy + 1.5, sz), 0.5)
        blob(m, "Foliage", (cx, cy, 44), (18, 18, 14 + 2 * _h(i, 84)))


def _tree(m, sx, sy, sz, old=False):
    cx, cy = sx / 2, sy / 2
    m.prism("Ground", "z", ngon(cx, cy, 55, 12), 0, 3, 1.0)                    # mulch ring
    r0 = 13.0 if old else 9.0
    frustum(m, "Wood", cx, cy, 0, 24, r0 + 7, r0, 8, 1.0)                       # root flare
    frustum(m, "Wood", cx, cy, 24, 300, r0, r0 * 0.6, 8, 0.0)
    # scaffold branches (Wood) in two planes
    for k, (dx, dy, z0, z1) in enumerate(((60, 0, 200, 300), (-55, 10, 220, 320), (10, 55, 240, 330),
                                          (-10, -58, 230, 310))):
        if old and k == 1:
            bar(m, "Wood", "y", (cx, z0), (cx - 22, z0 + 30), 6, cy - 6, cy + 6, 1.0)   # storm-broken stub
            continue
        if dy == 0 or abs(dx) > abs(dy):
            bar(m, "Wood", "y", (cx, z0), (cx + dx, z1), 4, cy + dy / 2 - 4, cy + dy / 2 + 4, 1.0)
        else:
            bar(m, "Wood", "x", (cy, z0), (cy + dy, z1), 4, cx + dx / 2 - 4, cx + dx / 2 + 4, 1.0)
    if not old:
        # nursery stake and tie: it was planted, not wild
        m.box("Wood", (cx + 16, cy - 2, 0), (cx + 20, cy + 2, 170), 0.8)
        m.box("Wood", (cx + 8, cy - 3, 150), (cx + 17, cy + 3, 154), 0.5)
        blob(m, "Foliage", (cx, cy, sz - 160), (cx, cy, 160))
        for k, (ox, oy, oz, rr) in enumerate(((70, 30, 330, 60), (-75, -20, 350, 55), (20, -70, 380, 60),
                                              (-30, 75, 370, 55))):
            blob(m, "Foliage", (cx + ox, cy + oy, oz), (rr, rr, rr * 0.8))
    else:
        for k, (ox, oy, oz, rr) in enumerate(((60, 10, 380, 80), (-10, 60, 400, 70), (0, -60, 420, 75))):
            blob(m, "Foliage", (cx + ox, cy + oy, oz), (rr, rr, rr * 0.8))
        # ivy up the trunk
        for k in range(4):
            blob(m, "Foliage", (cx + r0 * 0.7, cy - 3 + 6 * _h(k, 90), 40 + 45 * k), (6, 10, 22))


def b_tree_sapling(m, sx, sy, sz, v):
    """Young lot tree (the sim grows it by scale). remnant: an old tree that lost a limb, ivy on the trunk."""
    _tree(m, sx, sy, sz, old=(v == "remnant"))


def b_treehouse(m, sx, sy, sz, v):
    """Tree with a board platform, a gabled hut built round the trunk, ladder, railing, and the carved
    name board over the door (Decal = the owner's name, written by the game)."""
    v = v or "intact"
    ruin = v == "remnant"
    cx, cy = sx / 2, sy / 2
    frustum(m, "Wood", cx, cy, 0, 30, 34, 24, 8, 1.0)
    frustum(m, "Wood", cx, cy, 30, 520 if not ruin else 470, 24, 14, 8, 0.0)
    for k, (dx, dy) in enumerate(((90, 20), (-80, 40), (30, -95))):
        bar(m, "Wood", "y" if abs(dx) > abs(dy) else "x",
            (cx if abs(dx) > abs(dy) else cy, 400), ((cx + dx) if abs(dx) > abs(dy) else (cy + dy), 470), 6,
            (cy + dy / 2 - 6) if abs(dx) > abs(dy) else (cx + dx / 2 - 6),
            (cy + dy / 2 + 6) if abs(dx) > abs(dy) else (cx + dx / 2 + 6), 1.0)
    pz = 250.0
    # beams and knee braces
    for (x0, x1) in ((60, 70), (230, 240)):
        m.box("Trim", (x0, 40, pz - 14), (x1, 260, pz), 1.5)
        for ys in (1, -1):
            bar(m, "Trim", "y", (cx + (x0 - cx) * 0.25, pz - 90), ((x0 + x1) / 2, pz - 14), 3,
                cy + ys * 20 - 3, cy + ys * 20 + 3, 1.0)
    # platform boards (some missing on the remnant)
    for k in range(16):
        x0 = 40 + k * 14
        if ruin and _h(k, 100) < 0.3:
            continue
        m.box("Trim", (x0, 40, pz), (x0 + 13, 260, pz + 3), 0.8, ())
    # ladder up the +X side
    for yc in (138.0, 162.0):
        m.box("Trim", (262, yc - 2.5, 0), (268, yc + 2.5, pz + 40), 1.0)
    for k in range(8):
        if ruin and k in (2, 5):
            continue
        z = 25 + k * 30
        m.box("Trim", (263, 140.5, z), (267, 159.5, z + 4), 0.6)
    # name board: on the hut door head, or nailed to the trunk on the remnant
    if not ruin:
        t = 5.0
        m.box("Wall", (50, 60, pz + 3), (50 + t, 240, 400), 1.0)
        m.box("Wall", (50 + t, 60, pz + 3), (210, 60 + t, 400), 1.0)
        m.box("Wall", (50 + t, 240 - t, pz + 3), (210, 240, 400), 1.0)
        # front wall with door and a side window cut in the -Y wall
        m.box("Wall", (210 - t, 60, pz + 3), (210, 128, 400), 1.0)
        m.box("Wall", (210 - t, 172, pz + 3), (210, 240, 400), 1.0)
        m.box("Wall", (210 - t, 128, 360), (210, 172, 400), 1.0)
        m.box("Trim", (210, 116, 362), (212, 184, 388), 1.0)
        m.box("Decal", (212, 120, 366), (212.4, 180, 384), 0)
        m.prism("Roof", "y", [(36, 398), (224, 398), (130, 470)], 50, 250, 3.0)
        for yc in (44.0, 110.0, 190.0, 256.0):
            m.box("Trim", (252, yc - 3, pz + 3), (258, yc + 3, pz + 95), 1.0)
        for z in (pz + 45, pz + 90):
            m.box("Trim", (253, 41, z), (257, 128, z + 5), 1.0)
            m.box("Trim", (253, 172, z), (257, 259, z + 5), 1.0)
        blob(m, "Foliage", (cx, cy, sz - 85), (cx, cy, 85))
        for (ox, oy, oz, rr) in ((80, -60, 470, 60), (-85, 55, 480, 55), (-60, -80, 500, 50)):
            blob(m, "Foliage", (cx + ox, cy + oy, oz), (rr, rr, rr * 0.7))
    else:
        m.box("Trim", (cx + 24, cy - 30, 300), (cx + 27, cy + 30, 322), 1.0)
        m.box("Decal", (cx + 27, cy - 26, 304), (cx + 27.4, cy + 26, 318), 0)
        for (ox, oy, oz, rr) in ((60, 0, 490, 70), (-40, 50, 500, 60), (0, -60, 505, 60)):
            blob(m, "Foliage", (cx + ox, cy + oy, oz), (rr, rr, rr * 0.7))
        for k in range(5):                          # loose boards at the foot of the tree
            m.prism("Trim", "z", rot_rect(80 + 30 * k * _h(k, 101) + 20, 60 + 180 * _h(k, 102), 13, 110,
                                          180 * _h(k, 103)), 0, 3, 0.6)


def b_height_chart(m, sx, sy, sz, v):
    """Pencil height marks on a door frame (Decal card; marks and dates added by the game).
    Mount: on the inside face of a SM_Wall_Door_1x1 casing, 0..50 cm along it."""
    m.box("Decal", (0, 0, 0), (0.5, sy, sz), 0)
    marks = [78, 91, 99, 108, 118, 126, 133, 141, 150, 158, 163, 171, 176, 182]
    for i, z in enumerate(marks):
        w = 7 + 5 * _h(i, 110)
        y0 = 4 + 3 * _h(i, 111)
        m.box("Decal", (0.5, y0, z), (sx, y0 + w, z + 0.4), 0.15)
        m.box("Decal", (0.5, y0 + w + 2, z - 1.2), (sx * 0.8, y0 + w + 2 + 10 + 8 * _h(i, 112), z + 1.0), 0)


# --------------------------------------------------------------------------
# furniture (front = +X, back to the wall at X = 0)
# --------------------------------------------------------------------------
def _bed(m, sx, sy, sz, pillows):
    head_h = sz
    m.box("Wood", (0, 0, 0), (6, 6, head_h), 1.5)                             # head posts
    m.box("Wood", (0, sy - 6, 0), (6, sy, head_h), 1.5)
    m.box("Wood", (0, 6, 30), (5, sy - 6, head_h - 8), 1.0)                   # head panel
    m.box("Wood", (0, 4, head_h - 10), (7, sy - 4, head_h - 2), 1.5)          # top rail
    m.box("Wood", (sx - 6, 0, 0), (sx, 6, 58), 1.5)                            # foot posts
    m.box("Wood", (sx - 6, sy - 6, 0), (sx, sy, 58), 1.5)
    m.box("Wood", (sx - 5, 6, 26), (sx, sy - 6, 52), 1.0)
    for (y0, y1) in ((1, 4), (sy - 4, sy - 1)):
        m.box("Wood", (6, y0, 22), (sx - 6, y1, 36), 1.0)                     # side rails
    m.box("Fabric", (6, 4, 32), (sx - 6, sy - 4, 54), 4.0)                     # mattress
    m.box("Fabric", (60, 2, 52), (sx - 7, sy - 2, 59), 3.0)                    # duvet
    m.box("Fabric", (60, 0.5, 36), (sx - 7, 2, 57), 0.5)                       # duvet drop
    m.box("Fabric", (60, sy - 2, 36), (sx - 7, sy - 0.5, 57), 0.5)
    m.box("Fabric", (60, 2, 59), (84, sy - 2, 63), 2.0)                        # folded-back hem
    for k in range(pillows):
        w = (sy - 16) / pillows
        y0 = 8 + k * w
        m.box("Fabric", (8, y0 + 1, 54), (46, y0 + w - 1, 66 + 2 * _h(k, 120)), 5.0)


def b_bed_single(m, sx, sy, sz, v):
    """Single bed (90x190 mattress), turned posts and a slatted headboard, duvet folded back."""
    _bed(m, sx, sy, sz, 1)


def b_bed_double(m, sx, sy, sz, v):
    _bed(m, sx, sy, sz, 2)


def _upholstered(m, sx, sy, sz, seats, arm_w=22.0, back_d=24.0, seat_z=44.0, arm_z=64.0):
    for (x, y) in ((6, 6), (6, sy - 6), (sx - 6, 6), (sx - 6, sy - 6)):        # bun feet
        cyl(m, "Wood", "z", x, y, 4.5, 0, 12, 8, 1.0)
    m.box("Fabric", (0, 0, 12), (sx, sy, seat_z - 12), 4.0)                   # plinth
    for (y0, y1) in ((0, arm_w), (sy - arm_w, sy)):
        m.box("Fabric", (0, y0, seat_z - 12), (sx, y1, arm_z - 6), 4.0)
        cyl(m, "Fabric", "x", (y0 + y1) / 2, arm_z - 7, arm_w / 2, 4, sx, 10, 1.5)   # rolled arm
    m.box("Fabric", (0, arm_w, seat_z - 12), (back_d, sy - arm_w, sz - 4), 6.0)
    w = (sy - 2 * arm_w) / seats
    for k in range(seats):
        y0 = arm_w + k * w
        sag = 1.5 * _h(k, 130)
        m.box("Fabric", (back_d, y0 + 0.5, seat_z - 12), (sx - 2, y0 + w - 0.5, seat_z - sag), 5.0)
        m.prism("Fabric", "y", [(back_d - 6, seat_z), (back_d + 12, seat_z), (back_d + 2, sz - 2), (back_d - 10, sz - 2)],
                y0 + 1, y0 + w - 1, 5.0)


def b_sofa(m, sx, sy, sz, v):
    """Three-seat 80s sofa: rolled arms, loose cushions, a crocheted throw over one arm."""
    _upholstered(m, sx, sy, sz, 3)
    m.box("Fabric", (20, sy - 23, 60), (70, sy + 0.0 - 0.5, 64), 1.5)          # throw over the arm
    m.box("Fabric", (20, sy - 1.5, 30), (70, sy, 62), 0.5)
    m.prism("Fabric", "x", rot_rect(40, 60, 34, 30, 18), 30, 44, 5.0)         # scatter cushion


def b_armchair(m, sx, sy, sz, v):
    """Wing-back armchair (the one somebody's grandfather always sat in)."""
    _upholstered(m, sx, sy, sz - 10, 1, arm_w=18.0, back_d=22.0)
    for (y0, y1) in ((0, 18), (sy - 18, sy)):
        m.prism("Fabric", "y", [(0, 50), (22, 50), (34, 70), (22, sz), (0, sz)], y0, y1, 4.0)   # wings
    m.box("Fabric", (0, 18, sz - 14), (22, sy - 18, sz), 5.0)
    m.box("Fabric", (22, 30, 62), (24, 70, 80), 0.5)                          # antimacassar


def _turned_leg(m, x, y, z0, z1, slot="Wood"):
    h = z1 - z0
    frustum(m, slot, x, y, z0, z0 + 0.1 * h, 2.2, 3.0, 8, 0.3)
    frustum(m, slot, x, y, z0 + 0.1 * h, z0 + 0.55 * h, 3.0, 2.2, 8, 0.0)
    cyl(m, slot, "z", x, y, 3.4, z0 + 0.55 * h, z0 + 0.62 * h, 8, 0.6)
    frustum(m, slot, x, y, z0 + 0.62 * h, z1, 2.6, 3.6, 8, 0.0)


def b_table_dining(m, sx, sy, sz, v):
    """Oak dining table with turned legs and a runner (seats six)."""
    top = sz - 0.4
    m.box("Wood", (0, 0, top - 3.6), (sx, sy, top), 1.5)
    m.box("Wood", (6, 6, top - 13), (sx - 6, sy - 6, top - 3.6), 1.0)
    for (x, y) in ((9, 9), (9, sy - 9), (sx - 9, 9), (sx - 9, sy - 9)):
        _turned_leg(m, x, y, 0, top - 13)
    m.box("Fabric", (sx / 2 - 17, 4, top), (sx / 2 + 17, sy - 4, sz), 0)


def b_desk(m, sx, sy, sz, v):
    """Writing desk with a drawer pedestal, a bendy desk lamp, a stack of books, and its chair pushed in."""
    d = 72.0
    top = 76.0
    m.box("Wood", (0, 0, top - 3), (d, sy, top), 1.5)
    m.box("Wood", (2, 2, 0), (d - 2, 46, top - 3), 1.5)                       # pedestal
    for k, (za, zb) in enumerate(((4, 26), (28, 48), (50, 70))):
        m.box("Wood", (d - 2, 4, za), (d, 44, zb), 0.8)                         # drawer fronts
        m.box("Metal", (d, 19, (za + zb) / 2 - 1), (d + 2, 29, (za + zb) / 2 + 1), 0.4)
    m.box("Wood", (2, sy - 4, 0), (d - 2, sy - 2, top - 3), 1.0)               # end panel
    m.box("Wood", (2, 46, 30), (5, sy - 4, top - 3), 1.0)                     # modesty panel
    # lamp
    cyl(m, "Metal", "z", 12, sy - 22, 8, top, top + 2.5, 10, 0.6)
    bar(m, "Metal", "y", (12, top + 2), (22, top + 30), 1.0, sy - 23, sy - 21, 0.3)
    bar(m, "Metal", "y", (22, top + 30), (36, top + 38), 1.0, sy - 23, sy - 21, 0.3)
    m.prism("Metal", "y", [(32, top + 34), (44, top + 32), (42, sz - 2), (34, sz)], sy - 28, sy - 16, 0.8)
    # books, a blotter
    for k in range(4):
        m.prism("Fabric", "z", rot_rect(22, 70, 24 - 2 * k, 17, 6 * (_h(k, 140) - 0.5)), top + k * 3.2, top + (k + 1) * 3.2 - 0.2, 0.6)
    m.box("Fabric", (34, 64, top), (64, 108, top + 0.4), 0)
    # chair, back to +X
    cx0, cy0, cy1 = 54.0, 70.0, 112.0
    for (x, y) in ((cx0 + 3, cy0 + 3), (cx0 + 3, cy1 - 3), (sx - 4, cy0 + 3), (sx - 4, cy1 - 3)):
        m.box("Wood", (x - 2, y - 2, 0), (x + 2, y + 2, 44), 0.6)
    m.box("Wood", (cx0, cy0, 44), (sx - 1, cy1, 48), 1.2)
    for (y0, y1) in ((cy0 + 1, cy0 + 5), (cy1 - 5, cy1 - 1)):
        m.box("Wood", (sx - 6, y0, 48), (sx - 2, y1, 92), 0.6)
    m.box("Wood", (sx - 6, cy0 + 1, 80), (sx - 2, cy1 - 1, 92), 1.0)
    m.box("Wood", (sx - 5, cy0 + 1, 60), (sx - 3, cy1 - 1, 64), 0.5)


def b_bookcase(m, sx, sy, sz, v):
    """Five-shelf bookcase with plinth and cornice, filled the way a family fills one."""
    d = 42.0
    m.box("Wood", (0, 0, 0), (d + 2, sy, 8), 1.0)
    m.box("Wood", (0, 0, 0), (d, 2.5, sz - 8), 1.0)
    m.box("Wood", (0, sy - 2.5, 0), (d, sy, sz - 8), 1.0)
    m.box("Wood", (0, 2.5, 8), (1.5, sy - 2.5, sz - 8), 0)
    m.box("Wood", (0, 0, sz - 10), (sx - 3, sy, sz - 7), 1.0)
    m.box("Wood", (0, 0, sz - 7), (sx, sy, sz), 2.0)                           # cornice
    shelves = [8.0, 46.0, 84.0, 120.0, 152.0, sz - 10]
    for z in shelves[1:-1]:
        m.box("Wood", (1.5, 2.5, z), (d - 1, sy - 2.5, z + 2.2), 0.6)
    k = 0
    for s in range(len(shelves) - 1):
        z0 = shelves[s] + (0 if s == 0 else 2.2)
        room = shelves[s + 1] - z0 - 2
        y = 3.5
        while y < sy - 8:
            k += 1
            w = 2.0 + 3.5 * _h(k, 150)
            if _h(k, 151) < 0.06 and y < sy - 30:      # a gap with an ornament box
                m.box("Fabric", (10, y + 2, z0), (26, y + 14, z0 + 10), 1.0)
                y += 18
                continue
            h = min(room, room * (0.62 + 0.36 * _h(k, 152)))
            dep = 18 + 8 * _h(k, 153)
            if _h(k, 154) < 0.08 and y + h < sy - 4:   # one leaning book
                lean = math.degrees(math.atan2(h * 0.25, h))
                m.prism("Fabric", "x", rot_rect(y + w / 2 + h * 0.12, z0 + h / 2, w, h, -lean),
                        3, 3 + dep, 0.4)
                y += w + h * 0.3
                continue
            m.box("Fabric", (3 + (24 - dep) * 0.2, y, z0), (3 + (24 - dep) * 0.2 + dep, y + w - 0.2, z0 + h), 0.4)
            y += w


def b_tv_crt(m, sx, sy, sz, v):
    """27-inch CRT on a laminate TV cabinet with a VCR shelf, rabbit-ear antenna on top."""
    cab = 50.0
    m.box("Wood", (0, 0, 0), (sx, sy, 4), 1.0)
    m.box("Wood", (0, 0, 4), (sx - 2, 2.5, cab), 1.0)
    m.box("Wood", (0, sy - 2.5, 4), (sx - 2, sy, cab), 1.0)
    m.box("Wood", (0, 0, cab - 3), (sx, sy, cab), 1.2)
    m.box("Wood", (0, 2.5, 4), (1.5, sy - 2.5, cab - 3), 0)
    m.box("Wood", (1.5, 2.5, 24), (sx - 4, sy - 2.5, 26), 0.6)
    m.box("Trim", (8, 20, 26), (sx - 6, 63, 35), 1.0)                         # VCR
    m.box("Glass", (sx - 6, 26, 30), (sx - 5.6, 44, 32), 0)                   # VCR display window
    for k in range(6):                                                       # tapes
        m.box("Trim", (12, 6 + k * 3.2, 4), (32, 8.8 + k * 3.2, 23), 0.4)
    for (y0, y1) in ((2.5, sy / 2 - 0.5), (sy / 2 + 0.5, sy - 2.5)):          # lower doors
        m.box("Wood", (sx - 4, y0, 4), (sx - 2, y1, 23), 0.8)
    # set: bezel, tapered back, screen, control strip
    b0 = cab
    m.box("Trim", (28, 10, b0), (46, 90, b0 + 58), 4.0)
    m.box("Trim", (8, 22, b0 + 6), (28, 78, b0 + 52), 6.0)
    m.box("Trim", (2, 32, b0 + 14), (8, 68, b0 + 44), 3.0)
    m.box("Glass", (46, 15, b0 + 6), (47.5, 74, b0 + 52), 3.0)
    m.box("Trim", (46, 76, b0 + 8), (46.6, 86, b0 + 50), 0.3)
    for k in range(3):
        cyl(m, "Metal", "x", 81, b0 + 42 - k * 7, 2.0, 46, 48.5, 8, 0.4)
    for k in range(5):                                                       # speaker slots
        m.box("Metal", (46, 77, b0 + 12 + 3 * k), (46.4, 85, b0 + 13 + 3 * k), 0)
    # rabbit ears
    m.box("Metal", (14, 44, b0 + 52), (24, 56, b0 + 55), 1.0)
    bar(m, "Metal", "x", (48, b0 + 55), (30, sz), 0.6, 18, 20, 0.2, clip=[(1, None, sz)])
    bar(m, "Metal", "x", (52, b0 + 55), (74, sz), 0.6, 18, 20, 0.2, clip=[(1, None, sz)])


def b_record_player(m, sx, sy, sz, v):
    """Turntable on a little record cabinet, dust cover up, a few LPs in the rack below."""
    st = 50.0
    m.box("Wood", (0, 0, 0), (sx - 6, sy, 6), 1.0)
    m.box("Wood", (0, 0, 6), (sx - 6, 2, st), 1.0)
    m.box("Wood", (0, sy - 2, 6), (sx - 6, sy, st), 1.0)
    m.box("Wood", (0, 0, st - 3), (sx - 6, sy, st), 1.0)
    m.box("Wood", (0, 2, 6), (1.5, sy - 2, st - 3), 0)
    for k in range(11):                                                      # LPs in the rack
        y = 4 + k * 3.8
        m.box("Fabric", (4, y, 6), (35, y + 0.8 + 0.6 * _h(k, 160), 37), 0.3)
    # deck
    m.box("Wood", (8, 3, st), (sx - 4, sy - 3, st + 8), 1.5)
    m.box("Metal", (sx - 6, 5, st + 1), (sx - 4, 20, st + 4), 0.3)           # front strip/buttons
    cyl(m, "Metal", "z", 26, 21, 15, st + 8, st + 10, 16, 0.4)               # platter
    cyl(m, "Fabric", "z", 26, 21, 14.8, st + 10, st + 10.4, 16, 0)           # record
    cyl(m, "Metal", "z", 15, 42, 2.5, st + 8, st + 13, 8, 0.3)               # tonearm pivot
    bar(m, "Metal", "z", (15, 42), (34, 32), 0.6, st + 12, st + 13, 0.2)
    m.box("Metal", (33, 30, st + 10.4), (37, 34, st + 13), 0.3)
    # dust cover hinged at the back, open
    ang = math.radians(78)
    lid = 37.0
    hx, hz = 8.0, st + 8
    tip = (hx - lid * math.cos(ang), hz + lid * math.sin(ang))
    m.prism("Glass", "y", bar_poly((hx + 0.6, hz), (tip[0] + 0.6, tip[1]), 0.5), 3, sy - 3, 0.2)
    for (y0, y1) in ((3, 3.6), (sy - 3.6, sy - 3)):
        m.prism("Glass", "y", [(hx, hz), (hx + 6, hz + 1.5), (tip[0] + 6, tip[1]), (tip[0], tip[1])], y0, y1, 0)


def b_poster(m, sx, sy, sz, v):
    """Band/film poster (art from data, no real brands), drawing pins, one corner curling."""
    m.prism("Decal", "x", [(0, 0), (sy - 9, 0), (sy, 9), (sy, sz), (0, sz)], 0, 0.5, 0)
    m.prism("Decal", "x", [(sy - 9, 0), (sy, 9), (sy - 6, 6)], 0.5, 2.0, 0)   # curl
    for (y, z) in ((2.5, sz - 2.5), (sy - 2.5, sz - 2.5), (2.5, 2.5)):
        cyl(m, "Metal", "x", y, z, 1.0, 0.5, 1.2, 8, 0.2)
        cyl(m, "Metal", "x", y, z, 0.4, 1.2, sx, 6, 0)


def b_fridge(m, sx, sy, sz, v):
    """Side-by-side fridge, almond enamel, chrome handles, kid's drawings and magnets on the door."""
    body = 86.0
    m.box("Trim", (0, 0, 4), (body, sy, sz), 4.0)
    m.box("Metal", (4, 4, 0), (body - 2, sy - 4, 4), 0.5)
    m.box("Metal", (body - 2, 8, 0.5), (body, sy - 8, 3.5), 0.3)              # toe grille
    for (y0, y1) in ((1, sy / 2 - 0.6), (sy / 2 + 0.6, sy - 1)):
        m.box("Trim", (body, y0, 6), (body + 4, y1, sz - 3), 2.0)
    m.box("Metal", (body + 4, 14, 96), (body + 4.6, 38, 128), 0.5)            # dispenser recess
    for yc in (sy / 2 - 5, sy / 2 + 5):
        for z in (72.0, 150.0):
            m.box("Metal", (body + 4, yc - 1.2, z - 2), (body + 7, yc + 1.2, z + 2), 0.4)
        m.box("Metal", (body + 7, yc - 1.5, 70), (sx - 6, yc + 1.5, 152), 0.6)
    for k, (yc, zc, w, h, a) in enumerate(((70, 140, 21, 28, -5), (84, 112, 15, 20, 7), (66, 100, 13, 9, 2))):
        m.prism("Decal", "x", rot_rect(yc, zc, w, h, a), body + 4, body + 4.3, 0)
        cyl(m, "Metal", "x", yc, zc + h / 2 - 2, 1.4, body + 4.3, body + 5.3, 8, 0.2)


def b_stove(m, sx, sy, sz, v):
    """Freestanding electric range, 80s: coil rings, backguard with clock and knobs, oven window,
    and a kettle on the back burner."""
    body = 90.0
    top = 91.0
    m.box("Trim", (0, 0, 4), (body, sy, top), 3.0)
    m.box("Metal", (4, 4, 0), (body - 4, sy - 4, 4), 0.5)
    m.box("Metal", (0, 0, top), (body + 2, sy, top + 2), 1.0)                # cooktop
    for (x, y, r) in ((32, 28, 10), (32, 72, 8), (66, 28, 8), (66, 72, 10)):
        cyl(m, "Metal", "z", x, y, r + 2, top + 2, top + 2.4, 12, 0)          # drip pan
        for k in range(3):
            rr = r - 3 * k
            if rr > 2:
                cyl(m, "Metal", "z", x, y, rr, top + 2.4, top + 3.2, 12, 0.2)
    m.box("Trim", (body, 8, 16), (body + 3, sy - 8, 76), 2.0)                 # oven door
    m.box("Glass", (body + 3, 24, 34), (body + 3.4, sy - 24, 64), 0)
    m.box("Metal", (body + 3, 14, 70), (body + 7, 16, 73), 0.3)
    m.box("Metal", (body + 3, sy - 16, 70), (body + 7, sy - 14, 73), 0.3)
    m.box("Metal", (body + 6, 14, 70), (sx - 2, sy - 14, 73), 0.6)
    m.box("Trim", (body, 8, 5), (body + 2, sy - 8, 14), 1.0)                  # broiler drawer
    m.box("Trim", (0, 0, top + 2), (8, sy, sz - 2), 2.0)                      # backguard
    m.box("Metal", (0, 0, sz - 2), (9, sy, sz), 0.5)
    m.box("Glass", (8, 42, top + 10), (8.4, 58, top + 18), 0)                 # clock window
    for y in (12.0, 24.0, 76.0, 88.0):
        cyl(m, "Metal", "x", y, top + 13, 2.6, 8, 11, 8, 0.4)
    # kettle
    frustum(m, "Metal", 32, 72, top + 3.2, top + 18, 9, 7, 8, 0.6)
    cyl(m, "Metal", "z", 32, 72, 3, top + 18, top + 20, 6, 0.3)
    bar(m, "Metal", "y", (38, top + 8), (46, top + 16), 1.2, 71, 73, 0.2)
    bar(m, "Metal", "y", (26, top + 20), (38, top + 20), 0.8, 71, 73, 0.2)


def b_grandfather_clock(m, sx, sy, sz, v):
    """Longcase clock: plinth, trunk with a glass lenticle over the pendulum, hood with a broken
    pediment and a finial. An heirloom (keep_pct 85)."""
    m.box("Wood", (0, 0, 0), (44, sy, 8), 1.0)
    m.box("Wood", (0, 2, 8), (40, sy - 2, 46), 1.5)
    m.box("Wood", (0, 1, 46), (42, sy - 1, 50), 1.0)
    m.box("Wood", (0, 7, 50), (32, sy - 7, 140), 1.5)
    m.box("Wood", (32, 9, 56), (34, sy - 9, 134), 1.0)                        # trunk door
    m.box("Glass", (34, 17, 76), (34.4, sy - 17, 124), 0.5)                   # lenticle
    m.box("Metal", (24, sy / 2 - 0.6, 82), (25, sy / 2 + 0.6, 128), 0)        # pendulum rod
    cyl(m, "Metal", "x", sy / 2, 86, 5.5, 22, 26, 12, 0.6)                    # bob
    m.box("Wood", (0, 1, 140), (42, sy - 1, 144), 1.0)
    m.box("Wood", (0, 3, 144), (40, sy - 3, 192), 1.5)                        # hood
    for y in (4.0, sy - 8.0):
        cyl(m, "Wood", "z", 40, y + 2, 2, 144, 190, 8, 0.4)                   # hood columns
    m.box("Trim", (40, 10, 150), (41, sy - 10, 174), 0.5)                     # dial
    m.prism("Trim", "x", [(10, 174)] + [(sy / 2 + 15 * math.cos(a), 174 + 15 * math.sin(a))
                                        for a in [math.radians(d) for d in range(0, 181, 30)]] + [(sy - 10, 174)],
            40, 41, 0)
    m.box("Glass", (41, 10, 150), (41.3, sy - 10, 174), 0)
    m.box("Metal", (41.3, sy / 2 - 0.5, 162), (41.8, sy / 2 + 0.5, 171), 0)  # hands at ten past ten
    m.box("Metal", (41.3, sy / 2 - 7, 162), (41.8, sy / 2, 163), 0)
    m.box("Wood", (0, 0, 192), (46, sy, 197), 1.5)                            # cornice
    for (ya, yb) in ((0, 18), (sy - 18, sy)):                                 # broken pediment
        m.prism("Wood", "x", [(ya, 197), (yb, 197), ((ya + yb) / 2 + (6 if ya == 0 else -6), 205)], 0, 44, 1.0)
    cyl(m, "Metal", "z", 30, sy / 2, 2.6, 197, 203, 8, 0.4)
    m.add("Metal", _kg().pyramid_solid(30, sy / 2, 203, sz, 2.6, 8, math.pi / 8), 0)


def b_piano(m, sx, sy, sz, v):
    """Upright piano with its bench, lid closed, family photos on top."""
    pd = 60.0
    m.box("Wood", (0, 0, 0), (pd - 4, sy, 4), 1.0)                            # toe
    m.box("Wood", (0, 2, 4), (pd - 8, sy - 2, 62), 1.5)                       # bottom board
    for (y0, y1) in ((0, 6), (sy - 6, sy)):
        m.box("Wood", (0, y0, 4), (pd + 6, y1, 80), 1.5)                      # cheeks
        cyl(m, "Wood", "z", pd + 1, (y0 + y1) / 2, 2.8, 4, 62, 8, 0.5)        # toe legs
    m.box("Wood", (0, 6, 62), (pd + 6, sy - 6, 70), 1.0)                      # keybed
    nkeys = 52
    kw = (sy - 12) / nkeys
    for k in range(nkeys):
        y0 = 6 + k * kw
        m.box("Trim", (pd - 10, y0 + 0.1, 70), (pd + 5, y0 + kw - 0.1, 72), 0.3)
        if k % 7 not in (2, 6) and k < nkeys - 1:
            m.box("Wood", (pd - 10, y0 + kw * 0.68, 72), (pd - 1, y0 + kw * 1.32, 73.2), 0.3)
    m.box("Wood", (0, 6, 70), (pd - 10, sy - 6, 115), 1.5)                    # upper case
    m.box("Wood", (0, 0, 115), (pd - 14, sy, 118), 1.5)                       # lid
    m.prism("Wood", "y", [(pd - 10, 80), (pd - 6, 80), (pd - 12, 102), (pd - 15, 102)], 20, sy - 20, 0.6)  # music desk
    m.prism("Trim", "y", [(pd - 6, 80), (pd - 5, 80), (pd - 11, 100), (pd - 12, 100)], 50, 80, 0)        # sheet music
    for k, y in enumerate((65.0, 75.0, 85.0)):
        m.box("Metal", (pd - 6, y - 1.5, 4), (pd + 6, y + 1.5, 6), 0.4)       # pedals
    # photo frames on top
    for k, (y, w, h) in enumerate(((20, 14, 18), (44, 18, 13), (110, 12, 16))):
        m.prism("Wood", "y", [(16, 118), (20, 118), (17, 118 + h), (14, 118 + h)], y, y + w, 0.3)
    m.prism("Wood", "y", [(16, 118), (19, 118), (19, sz), (16, sz)], 128, 132, 0.2)
    # bench
    bx0 = 76.0
    m.box("Wood", (bx0, 40, 46), (sx, 110, 50), 1.2)
    m.box("Fabric", (bx0 + 1, 41, 50), (sx - 1, 109, 54), 2.0)
    for (x, y) in ((bx0 + 3, 43), (bx0 + 3, 107), (sx - 3, 43), (sx - 3, 107)):
        m.box("Wood", (x - 2.5, y - 2.5, 0), (x + 2.5, y + 2.5, 46), 0.6)


def b_bench_garden(m, sx, sy, sz, v):
    """Park-style garden bench: cast-iron ends, wooden slats, a small plaque on the back rail."""
    for (y0, y1) in ((2, 6), (sy - 6, sy - 2)):
        bar(m, "Metal", "y", (12, 0), (2, sz - 2), 2.2, y0, y1, 0.6, clip=[(0, 0, None), (1, 0, None)])
        bar(m, "Metal", "y", (sx - 8, 0), (sx - 10, 62), 2.2, y0, y1, 0.6, clip=[(1, 0, None)])
        bar(m, "Metal", "y", (6, 40), (sx - 4, 40), 2.0, y0, y1, 0.6)
        bar(m, "Metal", "y", (8, 62), (sx - 2, 62), 2.0, y0, y1, 0.6)
        bar(m, "Metal", "y", (12, 6), (sx - 8, 40), 1.4, y0, y1, 0.4)
    for (y0, y1) in ((0, 7), (sy - 7, sy)):
        m.box("Wood", (6, y0, 64), (sx, y1, 67), 0.8)                           # arm caps
    for k in range(5):                                                         # seat slats
        x0 = 9 + k * 7.6
        m.box("Wood", (x0, 6, 42), (x0 + 6, sy - 6, 45), 0.8)
    for k in range(4):                                                         # back slats on the slope
        z0 = 50 + k * 9
        x = 12 - (z0 - 0) * 10 / (sz - 2) + 2
        m.prism("Wood", "y", bar_poly((x + 3, z0), (x + 3 - 6 * 10 / (sz - 2), z0 + 6), 1.5), 6, sy - 6, 0.6)
    m.prism("Metal", "y", bar_poly((5.5, 76), (5.2, 79), 0.35), sy / 2 - 6, sy / 2 + 6, 0)


def b_grill(m, sx, sy, sz, v):
    """Gas grill on a cart: lid closed with thermometer, side shelves, knobs, propane bottle,
    a spatula on the hook. Rusts first (wear_pct 150)."""
    x0, x1 = 26.0, 84.0
    # cart frame
    for x in (x0 + 2, x1 - 2):
        for y in (22.0, 78.0):
            m.box("Metal", (x - 1.5, y - 1.5, 6), (x + 1.5, y + 1.5, 70), 0.4)
    m.box("Metal", (x0, 20, 16), (x1, 80, 18), 0.4)                             # bottom shelf
    for y in (18.0, 82.0):
        cyl(m, "Metal", "y", x0 + 2, 7, 7, y - 2 if y < 50 else y, y + 2 if y > 50 else y + 2, 10, 0.4)
    cyl(m, "Trim", "z", 56, 50, 15, 18, 58, 12, 1.0)                           # propane bottle
    cyl(m, "Metal", "z", 56, 50, 4, 58, 64, 8, 0.4)
    # firebox and lid
    m.box("Metal", (x0, 18, 70), (x1, 82, 88), 2.0)
    m.prism("Metal", "y", [(x0, 88), (x1, 88), (x1 - 4, 102), (x1 - 16, 110), (x0 + 12, 110), (x0 + 2, 102)],
            19, 81, 2.0)
    cyl(m, "Metal", "x", 50, 104, 2.6, x1 - 10, x1 - 7, 8, 0.3)                # thermometer
    for y in (26.0, 74.0):
        m.box("Metal", (x1 - 2, y - 1, 96), (x1 + 6, y + 1, 99), 0.3)
    m.box("Metal", (x1 + 5, 24, 98), (x1 + 8, 76, 101), 0.6)                    # lid handle
    m.box("Metal", (x1, 20, 72), (x1 + 3, 80, 86), 1.0)                         # control panel
    for y in (32.0, 50.0, 68.0):
        cyl(m, "Metal", "x", y, 79, 2.4, x1 + 3, x1 + 6, 8, 0.4)
    # side shelves (Wood slats) with brackets
    for (ya, yb) in ((0, 18), (82, sy)):
        for k in range(4):
            xa = x0 + 4 + k * 13
            m.box("Wood", (xa, ya, 86), (xa + 11.5, yb, 88.5), 0.5)
        bar(m, "Metal", "x", ((ya + yb) / 2 if ya else 9, 86), ((ya + yb) / 2 if ya else 9, 70), 1.0,
            x0 + 6, x0 + 8, 0.3)
    m.box("Metal", (x1 - 6, sy - 1, 76), (x1 - 4, sy, 86), 0.2)                # hook
    bar(m, "Metal", "y", (x1 - 5, 78), (x1 - 5, 58), 0.8, sy - 1.6, sy - 0.4, 0.1)
    m.box("Metal", (x1 - 9, sy - 1.6, 50), (x1 - 1, sy - 0.4, 59), 0.2)         # spatula blade
    # grease-stained ground under the grill
    m.prism("Decal", "z", [(0, 46), (24, 14), (66, 18), (sx - 4, 48), (82, 86), (30, 90)], 0, 0.3, 0)


def b_swing_set(m, sx, sy, sz, v):
    """Tubular A-frame swing set, two seats on chains (summer 1989 in every back yard)."""
    top = sz - 6
    cx = sx / 2
    for (y0, y1) in ((4, 10), (sy - 10, sy - 4)):
        for xf in (0.0, sx):
            bar(m, "Metal", "y", (xf + (3 if xf == 0 else -3), 0), (cx, top), 3.0, y0, y1, 0.8,
                clip=[(0, 0, sx), (1, 0, None)])
        bar(m, "Metal", "y", (22, 60), (sx - 22, 60), 1.6, y0, y1, 0.4)
        for xf in (0.0, sx - 10):                                             # ground anchors
            m.box("Metal", (xf, y0 - 2, 0), (xf + 10, y1 + 2, 1.5), 0.3)
    cyl(m, "Metal", "y", cx, top, 6, 0, sy, 10, 1.0)                          # top beam
    for (ya, yb) in ((40.0, 88.0), (112.0, 160.0)):
        for y in (ya + 2, yb - 2):
            m.box("Metal", (cx - 0.6, y - 0.6, 46), (cx + 0.6, y + 0.6, top - 5), 0)
            m.box("Metal", (cx - 2, y - 2, top - 6), (cx + 2, y + 2, top - 4), 0.3)
        m.prism("Trim", "y", [(cx - 10, 43), (cx + 10, 43), (cx + 11, 47), (cx - 11, 47)], ya, yb, 1.0)
    # worn patch of grass under the swings
    m.prism("Decal", "z", [(cx - 30, 50), (cx + 30, 46), (cx + 36, 150), (cx - 28, 156)], 0, 0.3, 0)


BUILDERS = {
    "SM_Basement_1x1": b_basement,
    "SM_Stairs_1x1": b_stairs,
    "SM_Deck_1x1": b_deck,
    "SM_Pool": b_pool,
    "SM_Path_1x1": b_path,
    "SM_Driveway": b_driveway,
    "SM_Patio_1x1": b_patio,
    "SM_Hedge_1x1": b_hedge,
    "SM_GardenWall_1x1": b_garden_wall,
    "SM_GardenBed_1x1": b_garden_bed,
    "SM_Tree_Sapling": b_tree_sapling,
    "SM_Treehouse": b_treehouse,
    "SM_HeightChart": b_height_chart,
    "SM_Bed_Single": b_bed_single,
    "SM_Bed_Double": b_bed_double,
    "SM_Sofa": b_sofa,
    "SM_Armchair": b_armchair,
    "SM_Table_Dining": b_table_dining,
    "SM_Desk": b_desk,
    "SM_Bookcase": b_bookcase,
    "SM_TV_CRT": b_tv_crt,
    "SM_RecordPlayer": b_record_player,
    "SM_Poster": b_poster,
    "SM_Fridge": b_fridge,
    "SM_Stove": b_stove,
    "SM_GrandfatherClock": b_grandfather_clock,
    "SM_Piano": b_piano,
    "SM_Bench_Garden": b_bench_garden,
    "SM_Grill": b_grill,
    "SM_SwingSet": b_swing_set,
}
