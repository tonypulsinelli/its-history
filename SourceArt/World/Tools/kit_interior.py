"""kit_interior -- kitgen builders for House A's interior kit (WLD-08, for Interiors' INT-01).

"It's History", a game by Apoth/TP.

Modules are listed in Data/World/kit_interior.json (merged into kit.json via "module_files").
kitgen.register_builder_modules() imports this file and merges BUILDERS and SLOT_PREVIEW.

Placeholders only: final art replaces each mesh later with the same name, size, pivot and slots.
Same rules as the building kit: cm, UE axes, pivot at the bottom-left-back corner, every module inside
[0,sx] x [0,sy] x [0,sz]. Interior walls are 20 cm modules (12 cm plaster core, trim on both faces)
so they snap like the exterior walls; floors are 20 cm thick like SM_Floor_1x1 so storeys stack.
Sizes, snapping and the stair layout are documented in SourceArt/World/Docs/BuildingKit.md
("Interior pieces (WLD-08)").

kitgen imports this file while it is still loading (and, run as a script, kitgen is "__main__"),
so kitgen is never imported at module level here: _kg() finds the loaded kitgen when a builder runs.
"""
from __future__ import annotations

import sys

# Preview colours for glTF viewers only (slot -> palette group, key, metallic, roughness).
SLOT_PREVIEW = {
    "Plaster": ("siding", "cream", 0.0, 0.9),
}

# -- shared interior dimensions (mirrored in Data/World/kit_interior.json "interior") -------------
CORE = (4.0, 16.0)      # plaster core of a 20 cm interior wall module (12 cm thick, centred)
CEILING_Z = 280.0       # storey 300 - floor 20: underside of the floor above = room ceiling
BASE_H = 10.0           # baseboard height
CROWN_H = 12.0          # crown moulding drop below the ceiling
DOOR_Y = (105.0, 195.0)  # rough opening in the doorway module (90 cm)
DOOR_H = 210.0          # rough opening height
JAMB = 2.0              # jamb lining thickness -> clear opening 86 x 208
CASING_W = 7.0          # architrave width on each face

# Stair (SM_Stairs_L): 17 equal risers over one 300 cm storey, 28.57 cm going (same going as
# SM_Stairs_1x1: 200 cm per 7 treads), 100 cm flights.
STAIR_RISERS = 17
STAIR_FLIGHT1 = 8       # treads in flight 1 (along +Y), then the quarter landing (riser 9)
STAIR_FLIGHT2 = 7       # treads in flight 2 (along +X); riser 17 steps onto the floor beyond X = 300
STAIR_WIDTH = 100.0
STAIR_GOING = 200.0 / 7.0
STAIR_RISE = 300.0
LANDING_Y = 500.0       # landing occupies X 0..100, Y 500..600
NOSING = 3.0
TREAD_T = 3.5


def _kg():
    """The loaded kitgen module (imported as kitgen, or run as __main__)."""
    for name in ("kitgen", "__main__"):
        mod = sys.modules.get(name)
        if mod is not None and hasattr(mod, "ModuleMesh") and hasattr(mod, "register_builder_modules"):
            return mod
    import kitgen  # noqa: WPS433 -- only reached when a builder is called without kitgen loaded
    return kitgen


def _h(i, salt=0):
    """Deterministic hash -> [0,1). Placeholder jitter never uses a random generator."""
    x = (i * 2654435761 + salt * 40503 + 12345) & 0xFFFFFFFF
    x ^= x >> 13
    x = (x * 1274126177) & 0xFFFFFFFF
    x ^= x >> 16
    return x / 4294967296.0


def slope_bar(m, slot, axis, p0, p1, half, c0, c1, bevel=1.0):
    """Sloped beam with plumb ends in the plane across `axis` (thickness c0..c1 along it).

    p0, p1 are (u, z) centre-line points (u = Y for axis "x", X for axis "y"); half = half depth in Z.
    """
    (u0, z0), (u1, z1) = p0, p1
    m.prism(slot, axis, [(u0, z0 - half), (u1, z1 - half), (u1, z1 + half), (u0, z0 + half)], c0, c1, bevel)


# --------------------------------------------------------------------------
# walls
# --------------------------------------------------------------------------
def _crown(m, sx, sy):
    """Crown moulding on both faces under the ceiling: chamfered cove with a small bead."""
    a, b = CORE
    z1, z0 = CEILING_Z, CEILING_Z - CROWN_H
    # face toward -X: from the plaster face (X = a) out to X = 0 at the ceiling
    m.prism("Trim", "y", [(a, z0), (a, z1), (0.0, z1), (0.0, z1 - 3.0), (a - 2.5, z0 + 1.0)], 0, sy, 0.8,
            ("-y", "+y"))
    m.prism("Trim", "y", [(b, z0), (b + 2.5, z0 + 1.0), (sx, z1 - 3.0), (sx, z1), (b, z1)], 0, sy, 0.8,
            ("-y", "+y"))


def _baseboard(m, sx, y0, y1, no_bevel=("-y", "+y")):
    a, b = CORE
    # 2 cm board with a chamfered top and a 1 cm shoe at the floor, both faces
    m.prism("Trim", "y", [(a, 0.0), (a, BASE_H), (a - 1.0, BASE_H), (a - 2.0, BASE_H - 1.5), (a - 2.0, 0.0)],
            y0, y1, 0.5, no_bevel)
    m.box("Trim", (a - 3.0, y0, 0), (a - 2.0, y1, 1.5), 0.4, no_bevel)
    m.prism("Trim", "y", [(b, 0.0), (b + 2.0, 0.0), (b + 2.0, BASE_H - 1.5), (b + 1.0, BASE_H), (b, BASE_H)],
            y0, y1, 0.5, no_bevel)
    m.box("Trim", (b + 2.0, y0, 0), (b + 3.0, y1, 1.5), 0.4, no_bevel)


def _chair_rail(m, sx, y0, y1, no_bevel=("-y", "+y")):
    a, b = CORE
    m.box("Trim", (a - 2.0, y0, 84), (a, y1, 92), 0.6, no_bevel)
    m.box("Trim", (b, y0, 84), (b + 2.0, y1, 92), 0.6, no_bevel)


def b_wall_interior(m, sx, sy, sz, v):
    """Partition wall: 12 cm plaster core, baseboard and crown on both faces, top 20 cm hidden in the
    floor above. Variant chair_rail adds an 80s dining-room chair rail at 84-92 cm."""
    v = v or "plain"
    a, b = CORE
    m.box("Plaster", (a, 0, 0), (b, sy, sz), 0)
    _baseboard(m, sx, 0, sy)
    _crown(m, sx, sy)
    if v == "chair_rail":
        _chair_rail(m, sx, 0, sy)
    elif v != "plain":
        raise ValueError(v)


def _door_leaf(m, y0, y1, z1):
    """Hollow-core six-panel style leaf (two tall + two short raised panels per face), closed,
    centred in the jamb; knob on the +Y side, hinges on the -Y jamb."""
    x0, x1 = 8.0, 12.0
    m.box("Trim", (x0, y0, 1.0), (x1, y1, z1), 1.0)
    w = y1 - y0
    cols = ((y0 + 9, y0 + w / 2 - 4), (y0 + w / 2 + 4, y1 - 9))
    for (ya, yb) in cols:
        for (za, zb) in ((16.0, 92.0), (104.0, z1 - 14.0)):
            m.box("Trim", (x0 - 0.8, ya, za), (x0, yb, zb), 0.4)
            m.box("Trim", (x1, ya, za), (x1 + 0.8, yb, zb), 0.4)
    ky = y1 - 7.0
    for (xa, xb) in ((x0 - 3.0, x0), (x1, x1 + 3.0)):
        m.box("Metal", (xa, ky - 2.5, 93.5), (xb, ky + 2.5, 98.5), 1.0)        # knob
    m.box("Metal", (x0 - 0.3, ky - 3.5, 89.0), (x1 + 0.3, ky + 3.5, 103.0), 0.3)  # rose plates
    for z in (20.0, 105.0, z1 - 30.0):
        m.box("Metal", (x0 - 0.3, y0 - 0.5, z), (x1 + 0.3, y0 + 2.0, z + 9.0), 0.3)  # hinges


def b_wall_interior_doorway(m, sx, sy, sz, v):
    """Partition with a cased opening (jamb lining + architrave both faces). Variant door adds a closed
    leaf on the stop line; variant open leaves the opening clear."""
    v = v or "door"
    K = _kg()
    a, b = CORE
    oy0, oy1 = DOOR_Y
    K.wall_with_openings(m, a, b, sy, sz, [(oy0, oy1, 0.0, DOOR_H)], slot="Plaster")
    # baseboards stop at the casing, crown runs through
    _baseboard(m, sx, 0, oy0 - CASING_W, ("-y",))
    _baseboard(m, sx, oy1 + CASING_W, sy, ("+y",))
    _crown(m, sx, sy)
    # jamb lining (inside the rough opening)
    m.box("Trim", (a, oy0, 0), (b, oy0 + JAMB, DOOR_H), 0.5)
    m.box("Trim", (a, oy1 - JAMB, 0), (b, oy1, DOOR_H), 0.5)
    m.box("Trim", (a, oy0 + JAMB, DOOR_H - JAMB), (b, oy1 - JAMB, DOOR_H), 0.5)
    # architrave both faces: legs + head with a back band
    for (xa, xb) in ((a - 2.0, a), (b, b + 2.0)):
        m.box("Trim", (xa, oy0 - CASING_W, 0), (xb, oy0, DOOR_H + CASING_W), 0.8)
        m.box("Trim", (xa, oy1, 0), (xb, oy1 + CASING_W, DOOR_H + CASING_W), 0.8)
        m.box("Trim", (xa, oy0 - CASING_W - 1.0, DOOR_H), (xb, oy1 + CASING_W + 1.0, DOOR_H + CASING_W + 1.5), 0.8)
        m.box("Trim", (xa, oy0 - CASING_W - 1.0, 0), (xb, oy0 - CASING_W + 1.0, 14), 0.5)  # plinth blocks
        m.box("Trim", (xa, oy1 + CASING_W - 1.0, 0), (xb, oy1 + CASING_W + 1.0, 14), 0.5)
    if v == "door":
        # door stop on the jamb (+X side of the leaf), then the leaf with 0.5 cm reveals
        m.box("Trim", (12.0, oy0 + JAMB, 0), (13.5, oy0 + JAMB + 1.5, DOOR_H - JAMB), 0.3)
        m.box("Trim", (12.0, oy1 - JAMB - 1.5, 0), (13.5, oy1 - JAMB, DOOR_H - JAMB), 0.3)
        m.box("Trim", (12.0, oy0 + JAMB, DOOR_H - JAMB - 1.5), (13.5, oy1 - JAMB, DOOR_H - JAMB), 0.3)
        _door_leaf(m, oy0 + JAMB + 0.5, oy1 - JAMB - 0.5, DOOR_H - JAMB - 0.5)
    elif v != "open":
        raise ValueError(v)


# --------------------------------------------------------------------------
# floor
# --------------------------------------------------------------------------
JOIST_PITCH = 40.0
FINISH_Z = 18.0         # top of the subfloor; finishes fill 18..20


def _floor_structure(m, sx, sy, sz):
    """Ceiling board under, joists along Y at 40 cm centres (tile across modules), plywood subfloor."""
    m.box("Plaster", (0, 0, 0), (sx, sy, 1.5), 0, ("-x", "+x", "-y", "+y"))
    k = 0
    while (k + 0.5) * JOIST_PITCH < sx:
        xc = (k + 0.5) * JOIST_PITCH
        m.box("Wood", (xc - 2.5, 0, 1.5), (xc + 2.5, sy, 16.0), 0.6, ("-y", "+y"))
        k += 1
    for yb in (sy / 2.0 - 2.5,):  # mid-span blocking row
        for j in range(k - 1):
            x0 = (j + 0.5) * JOIST_PITCH + 2.5
            m.box("Wood", (x0, yb, 3.0), (x0 + JOIST_PITCH - 5.0, yb + 5.0, 15.0), 0.4)
    m.box("Wood", (0, 0, 16.0), (sx, sy, FINISH_Z), 0, ("-x", "+x", "-y", "+y"))


def _floor_wood(m, sx, sy, sz):
    """Oak strip boards along X, 9.6 cm wide with 0.4 cm gaps, staggered butt joints (hashed)."""
    pitch, gap = 10.0, 0.4
    rows = int(round(sy / pitch))
    for r in range(rows):
        y0, y1 = r * pitch + gap / 2, (r + 1) * pitch - gap / 2
        cuts = [0.0]
        x = 40.0 + 90.0 * _h(r, 3)
        while x < sx - 30.0:
            cuts.append(x)
            x += 90.0 + 80.0 * _h(r * 7 + len(cuts), 5)
        cuts.append(sx)
        for i in range(len(cuts) - 1):
            xa = cuts[i] + (0.2 if i > 0 else 0.0)
            xb = cuts[i + 1] - (0.2 if i < len(cuts) - 2 else 0.0)
            nb = (("-x",) if i == 0 else ()) + (("+x",) if i == len(cuts) - 2 else ())
            m.box("Floor", (xa, y0, FINISH_Z), (xb, y1, sz), 0.5, nb)


def _floor_carpet(m, sx, sy, sz):
    """Wall-to-wall carpet on underlay (carpet tiles across modules without a seam)."""
    m.box("Floor", (0, 0, FINISH_Z), (sx, sy, sz), 0, ("-x", "+x", "-y", "+y"))


def _floor_tile(m, sx, sy, sz):
    """30 cm ceramic tiles, 0.6 cm grout joints, on a mortar bed."""
    m.box("Floor", (0, 0, FINISH_Z), (sx, sy, FINISH_Z + 0.8), 0, ("-x", "+x", "-y", "+y"))
    t, g = 30.0, 0.6
    n = int(round(sx / t))
    for i in range(n):
        for j in range(int(round(sy / t))):
            m.box("Floor", (i * t + g / 2, j * t + g / 2, FINISH_Z + 0.8), ((i + 1) * t - g / 2, (j + 1) * t - g / 2, sz),
                  0.3)


def _floor_linoleum(m, sx, sy, sz):
    """Sheet vinyl / linoleum: a 1 cm sheet on 1 cm hardboard underlay, butt seam at Y 150."""
    m.box("Floor", (0, 0, FINISH_Z), (sx, sy, FINISH_Z + 1.0), 0, ("-x", "+x", "-y", "+y"))
    m.box("Floor", (0, 0, FINISH_Z + 1.0), (sx, sy / 2 - 0.1, sz), 0.3, ("-x", "+x", "-y"))
    m.box("Floor", (0, sy / 2 + 0.1, FINISH_Z + 1.0), (sx, sy, sz), 0.3, ("-x", "+x", "+y"))


FLOOR_FINISHES = {"wood": _floor_wood, "carpet": _floor_carpet, "tile": _floor_tile, "linoleum": _floor_linoleum}


def b_floor_interior(m, sx, sy, sz, v):
    """Interior floor cell: finish (Floor slot) on subfloor and joists (Wood), ceiling below (Plaster).
    Same 20 cm as SM_Floor_1x1: top = storey line, underside = ceiling of the room below."""
    v = v or "wood"
    if v not in FLOOR_FINISHES:
        raise ValueError(v)
    _floor_structure(m, sx, sy, sz)
    FLOOR_FINISHES[v](m, sx, sy, sz)


# --------------------------------------------------------------------------
# stairs
# --------------------------------------------------------------------------
def stair_layout():
    """Pure description of SM_Stairs_L, used by the builder and the tests.

    Returns dict with r (riser), g (going), y_start (first riser, flight 1), treads: list of
    (axis, lo, hi, top_z) where lo/hi are (X, Y) corners of the walkable tread (without nosing).
    """
    r = STAIR_RISE / STAIR_RISERS
    g = STAIR_GOING
    ys = LANDING_Y - STAIR_FLIGHT1 * g
    treads = []
    for i in range(STAIR_FLIGHT1):
        treads.append(("y", (0.0, ys + i * g), (STAIR_WIDTH, ys + (i + 1) * g), (i + 1) * r))
    treads.append(("landing", (0.0, LANDING_Y), (STAIR_WIDTH, 600.0), (STAIR_FLIGHT1 + 1) * r))
    for j in range(STAIR_FLIGHT2):
        k = STAIR_FLIGHT1 + 2 + j
        treads.append(("x", (STAIR_WIDTH + j * g, LANDING_Y), (STAIR_WIDTH + (j + 1) * g, 600.0), k * r))
    return {"r": r, "g": g, "y_start": ys, "treads": treads}


def _baluster_run(m, axis, u0, u1, c, z_floor, z_rail, step=12.0):
    """Square 3 cm balusters at ~12 cm centres between u0 and u1 (u = Y for axis x, X for axis y);
    z_floor(u) is the tread/floor top under the baluster, z_rail(u) the underside of the rail."""
    n = max(1, int((u1 - u0) // step))
    for k in range(n):
        u = u0 + (u1 - u0) * (k + 0.5) / n
        z0, z1 = z_floor(u), z_rail(u)
        if z1 - z0 < 10:
            continue
        if axis == "x":
            m.box("Trim", (c - 1.5, u - 1.5, z0), (c + 1.5, u + 1.5, z1), 0.4)
        else:
            m.box("Trim", (u - 1.5, c - 1.5, z0), (u + 1.5, c + 1.5, z1), 0.4)


def _newel(m, x0, y0, z1, z0=0.0):
    """9 x 9 newel post with a 12 x 12 cap and a finial block; (x0, y0) is the cap's low corner."""
    m.box("Trim", (x0 + 1.5, y0 + 1.5, z0), (x0 + 10.5, y0 + 10.5, z1 - 6), 1.0)
    m.box("Trim", (x0, y0, z1 - 6), (x0 + 12, y0 + 12, z1 - 3), 0.8)
    m.box("Trim", (x0 + 3, y0 + 3, z1 - 3), (x0 + 9, y0 + 9, z1), 1.0)


def b_stairs_l(m, sx, sy, sz, v):
    """L-shaped stair in a 1 x 2 cell strip (X 300, Y 600), see stair_layout() and BuildingKit.md.

    Flight 1 runs +Y along the back wall (X 0..100) from Y 271 to the quarter landing in the back-right
    corner (X 0..100, Y 500..600); flight 2 turns +X along the end wall (Y 500..600) and arrives at
    X = 300 on the floor of the next cell. The upper storey keeps cell 0 (Y 0..300) floored; cell 1
    (Y 300..600) is the stair well, guarded by the gallery rail on its -Y and +X edges (Z 300..400).
    variant wall: walls at X 0 and Y 600 (skirt boards + wall rail); open: balustrades on every side.
    """
    v = v or "wall"
    if v not in ("wall", "open"):
        raise ValueError(v)
    L = stair_layout()
    r, g, ys = L["r"], L["g"], L["y_start"]
    W = STAIR_WIDTH
    n1, n2 = STAIR_FLIGHT1, STAIR_FLIGHT2
    land_z = (n1 + 1) * r
    k = r / g  # pitch
    wall = v == "wall"
    w0 = 2.5 if wall else 0.0       # treads start after the skirt board in the wall variant

    # ---- flight 1 (+Y): treads with nosing, closed risers ----
    for i in range(n1):
        y0 = ys + i * g
        top = (i + 1) * r
        m.box("Floor", (w0, y0 - NOSING, top - TREAD_T), (W, y0 + g, top), 1.0)
        m.box("Trim", (w0, y0, i * r), (W - 2.0, y0 + 2.0, top - TREAD_T), 0.4)
    # landing riser, landing platform and its frame
    m.box("Trim", (w0, LANDING_Y, n1 * r), (W - 2.0, LANDING_Y + 2.0, land_z - TREAD_T), 0.4)
    m.box("Floor", (w0, LANDING_Y - NOSING, land_z - TREAD_T), (W, sy - w0, land_z), 1.0)
    m.box("Trim", (w0 + 2.0, LANDING_Y + 2.0, land_z - TREAD_T - 18.0), (W - 2.0, sy - w0 - 2.0, land_z - TREAD_T),
          1.0)

    # ---- flight 2 (+X) ----
    for j in range(n2):
        x0 = W + j * g
        top = (n1 + 2 + j) * r
        m.box("Floor", (x0 - NOSING, LANDING_Y, top - TREAD_T), (x0 + g, sy - w0, top), 1.0,
              ("+x",) if j == n2 - 1 else ())
        m.box("Trim", (x0, LANDING_Y + 2.0, top - r), (x0 + 2.0, sy - w0, top - TREAD_T), 0.4)

    # ---- stringers: cut stringers under the open sides, skirt boards on the walls ----
    D = 24.0
    # flight 1 underside line through the back-bottom corners of the treads: z = (y - ys) * k - TREAD_T
    def zt1(y):
        return (y - ys) * k - TREAD_T
    yb = ys + TREAD_T / k
    ya = yb + D / k
    sides1 = [(W - 6.0, W - 2.0)] + ([] if wall else [(0.0, 4.0)])
    for (c0, c1) in sides1:
        m.prism("Trim", "x", [(yb, 0.0), (ya, 0.0), (LANDING_Y, zt1(LANDING_Y) - D), (LANDING_Y, zt1(LANDING_Y))],
                c0, c1, 1.0)
    def zt2(x):
        return land_z + (x - W) * k - TREAD_T
    sides2 = [(LANDING_Y, LANDING_Y + 4.0)] + ([] if wall else [(sy - 4.0, sy)])
    for (c0, c1) in sides2:
        m.prism("Trim", "y", [(W, zt2(W) - D - 18.0), (sx, zt2(sx) - D), (sx, zt2(sx)), (W, zt2(W))], c0, c1, 1.0,
                ("+x",))
    if wall:
        # skirt boards: 2.5 cm boards on the wall, 20 cm above the nosing line
        m.prism("Trim", "x", [(ys - NOSING - 12.0, 0.0), (LANDING_Y, zt1(LANDING_Y) - 1.0),
                              (LANDING_Y, zt1(LANDING_Y) + 25.0), (ys - NOSING - 12.0, 16.0)], 0.0, w0, 0.6)
        # the skirt continues as the hall baseboard along the back wall to the module's -Y edge
        m.prism("Trim", "x", [(0.0, 0.0), (ys - NOSING - 12.0, 0.0), (ys - NOSING - 12.0, BASE_H),
                              (0.0, BASE_H)], 0.0, w0, 0.5, ("-y",))
        m.box("Trim", (0.0, LANDING_Y, land_z - TREAD_T - 18.0), (w0, sy, land_z + 18.0), 0.6)
        m.box("Trim", (0.0, sy - w0, land_z - TREAD_T - 18.0), (W, sy, land_z + 18.0), 0.6)
        slope_bar(m, "Trim", "y", (W, zt2(W) + 12.0), (sx, zt2(sx) + 12.0), 13.0, sy - w0, sy, 0.6)
        # wall handrails on brackets (90 cm above the nosing line)
        slope_bar(m, "Trim", "x", (ys + 10.0, r + 10.0 * k + 90.0), (LANDING_Y - 6.0, n1 * r + 90.0), 2.5, 5.0, 9.5, 0.8)
        for yq in (ys + 40.0, ys + 2 * g * 3, LANDING_Y - 30.0):
            zq = r + (yq - ys) * k + 82.0
            m.box("Metal", (w0, yq - 1.0, zq), (6.0, yq + 1.0, zq + 6.0), 0.3)
        slope_bar(m, "Trim", "y", (W + 6.0, land_z + 6.0 * k + 90.0), (sx - 6.0, land_z + (sx - W - 6.0) * k + 90.0),
                  2.5, sy - 9.5, sy - 5.0, 0.8)
        for xq in (W + 30.0, sx - 40.0):
            zq = land_z + (xq - W) * k + 82.0
            m.box("Metal", (xq - 1.0, sy - 6.0, zq), (xq + 1.0, sy - w0, zq + 6.0), 0.3)

    # ---- balustrades ----
    rail_h = 90.0
    rail1 = lambda y: r + (y - ys) * k + rail_h       # noqa: E731 -- top of rail over flight 1
    rail2 = lambda x: land_z + r + (x - W) * k + rail_h  # noqa: E731 -- over flight 2

    def tread1_top(y):
        i = min(n1 - 1, max(0, int((y - ys) // g)))
        return (i + 1) * r

    def tread2_top(x):
        j = min(n2 - 1, max(0, int((x - W) // g)))
        return (n1 + 2 + j) * r

    bottom_newel_y = ys - NOSING - 10.5
    flight1_rails = [W - 10.5] + ([] if wall else [-1.5])       # newel x0 for each open side of flight 1
    for nx in flight1_rails:
        _newel(m, max(0.0, nx), bottom_newel_y, r + rail_h + 18.0)
        nx += 1.5
        slope_bar(m, "Trim", "x", (bottom_newel_y + 9.0, rail1(bottom_newel_y + 9.0) - 3.0),
                  (LANDING_Y - (0.0 if nx > 0 else 9.0), rail1(LANDING_Y) - 3.0), 3.0, nx + 1.5, nx + 7.5, 0.8)
        _baluster_run(m, "x", ys + 2.0, LANDING_Y - 2.0, nx + 4.5, tread1_top, lambda y: rail1(y) - 6.0, g / 2)
    # corner newel at the landing's open corner; doubles as the landing post
    _newel(m, W - 10.5, LANDING_Y - 1.5, land_z + rail_h + 30.0)
    # flight 2 inner side (faces -Y)
    slope_bar(m, "Trim", "y", (W, rail2(W) - 3.0), (sx - 9.0, rail2(sx - 9.0) - 3.0), 3.0,
              LANDING_Y + 1.5, LANDING_Y + 7.5, 0.8)
    _baluster_run(m, "y", W + 2.0, sx - 11.0, LANDING_Y + 4.5, tread2_top, lambda x: rail2(x) - 6.0, g / 2)
    if not wall:
        # outer side of flight 2 and the two outer landing edges
        slope_bar(m, "Trim", "y", (W, rail2(W) - 3.0), (sx - 9.0, rail2(sx - 9.0) - 3.0), 3.0, sy - 7.5, sy - 1.5,
                  0.8)
        _baluster_run(m, "y", W + 2.0, sx - 11.0, sy - 4.5, tread2_top, lambda x: rail2(x) - 6.0, g / 2)
        _newel(m, 0.0, sy - 12.0, land_z + rail_h + 18.0)
        _newel(m, sx - 12.0, sy - 12.0, sz)
        m.box("Trim", (1.5, LANDING_Y, land_z + rail_h - 6.0), (7.5, sy - 9.0, land_z + rail_h), 0.8)
        m.box("Trim", (9.0, sy - 7.5, land_z + rail_h - 6.0), (W, sy - 1.5, land_z + rail_h), 0.8)
        _baluster_run(m, "x", LANDING_Y + 2.0, sy - 10.0, 4.5, lambda y: land_z, lambda y: land_z + rail_h - 6.0)
        _baluster_run(m, "y", 10.0, W - 2.0, sy - 4.5, lambda x: land_z, lambda x: land_z + rail_h - 6.0)

    # ---- upper storey: well fascia and gallery guard (cell 1 = Y 300..600 is open) ----
    up = STAIR_RISE
    m.box("Trim", (0.0, 300.0, up - 20.0), (sx, 306.0, up), 0.8, ("-x",))                 # header, -Y edge
    m.box("Trim", (sx - 6.0, 306.0, up - 20.0), (sx, LANDING_Y, up), 0.8, ("+x",))        # +X edge
    gh = 92.0
    m.box("Trim", (0.0, 300.0, up), (sx - 9.0, 306.0, up + 6.0), 0.6, ("-x",))           # bottom rail
    m.box("Trim", (0.0, 300.0, up + gh - 6.0), (sx - 9.0, 306.0, up + gh), 0.8, ("-x",))  # handrail
    _baluster_run(m, "y", 3.0, sx - 12.0, 303.0, lambda u: up + 6.0, lambda u: up + gh - 6.0)
    _newel(m, sx - 12.0, 300.0, sz, up - 20.0)
    m.box("Trim", (sx - 7.5, 306.0, up), (sx - 1.5, LANDING_Y, up + 6.0), 0.6)
    m.box("Trim", (sx - 7.5, 306.0, up + gh - 6.0), (sx - 1.5, LANDING_Y, up + gh), 0.8)
    _baluster_run(m, "x", 309.0, LANDING_Y - 3.0, sx - 4.5, lambda u: up + 6.0, lambda u: up + gh - 6.0)
    # top newel at the arrival, where flight 2's rail meets the gallery
    _newel(m, sx - 12.0, LANDING_Y - 1.5, sz, zt2(sx - 10.5) - D)


BUILDERS = {
    "SM_Wall_Interior_1x1": b_wall_interior,
    "SM_Wall_InteriorDoorway_1x1": b_wall_interior_doorway,
    "SM_Floor_Interior_1x1": b_floor_interior,
    "SM_Stairs_L": b_stairs_l,
}
