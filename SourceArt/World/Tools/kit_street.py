"""kit_street -- placeholder builders for the street-dressing kit (WLD-07).

*A game by Apoth/TP.* Modules are declared in Data/World/kit_street.json (merged
into kit.json through "module_files"); kitgen.register_builder_modules() imports
this file and merges BUILDERS. Same contract as kitgen's own builders:

    builder(m: kitgen.ModuleMesh, sx, sy, sz, variant) -> None

Units cm, module space X out of the "front" of the prop, Y along it, Z up, pivot
bottom-left-back; every mesh fills [0,sx] x [0,sy] x [0,sz] and touches the three
pivot planes exactly (KitTests checks this). Shapes are convex solids with
chamfers, like the building kit: chunky, believable proportions, no brands,
no logos, no text.

Import note: kitgen imports this module while kitgen itself is still loading
(and kitgen may be running as __main__), so nothing from kitgen is imported at
module level. _kg() finds the live kitgen module lazily, at build time.
"""
from __future__ import annotations

import math
import sys

BEVEL = 4.0
SMALL = 2.0
TILE_Y = ("-y", "+y")


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------
def _kg():
    """The loaded kitgen module (imported normally, or running as __main__)."""
    for name in ("kitgen", "__main__"):
        mod = sys.modules.get(name)
        if mod is not None and hasattr(mod, "ModuleMesh") and hasattr(mod, "Solid"):
            return mod
    import kitgen  # noqa: WPS433 (lazy on purpose, see module doc)
    return kitgen


def ngon(cu, cv, r, n=12):
    """Regular n-gon with APOTHEM r: flat faces (not vertices) sit at cu+-r and cv+-r
    when n % 4 == 0, so chamfered cylinders still touch the module box exactly."""
    R = r / math.cos(math.pi / n)
    ph = math.pi / n
    return [(cu + R * math.cos(ph + 2 * math.pi * k / n), cv + R * math.sin(ph + 2 * math.pi * k / n))
            for k in range(n)]


def cyl(m, slot, axis, cu, cv, r, a, b, n=12, bevel=SMALL, no_bevel=()):
    """Cylinder along `axis` from a to b; (cu, cv) as in kitgen.prism_solid."""
    m.prism(slot, axis, ngon(cu, cv, r, n), a, b, bevel, no_bevel)


def frustum(m, slot, cx, cy, z0, z1, r0, r1, n=12, bevel=SMALL, no_bevel=()):
    """Upright cone frustum, apothem r0 at z0 and r1 at z1 (both > 0)."""
    kg = _kg()
    normals, offsets, labels = [], [], []
    for k in range(n):
        phi = 2 * math.pi * k / n
        c, s = math.cos(phi), math.sin(phi)
        nrm = (c * (z1 - z0), s * (z1 - z0), r0 - r1)
        p = (cx + r0 * c, cy + r0 * s, z0)
        normals.append(nrm)
        offsets.append(nrm[0] * p[0] + nrm[1] * p[1] + nrm[2] * p[2])
        labels.append(f"s{k}")
    normals += [(0, 0, -1), (0, 0, 1)]
    offsets += [-z0, z1]
    labels += ["-z", "+z"]
    m.add(slot, kg.Solid(normals, offsets, labels), bevel, no_bevel)


def bar(m, slot, axis, p0, p1, t, a, b, bevel=1.0):
    """Straight bar of thickness t between 2D points p0, p1 in the plane normal to `axis`
    (coordinates as in kitgen.prism_solid), extruded from a to b along `axis`."""
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    ln = math.hypot(dx, dy)
    nx, ny = -dy / ln * t / 2.0, dx / ln * t / 2.0
    poly = [(p0[0] + nx, p0[1] + ny), (p1[0] + nx, p1[1] + ny),
            (p1[0] - nx, p1[1] - ny), (p0[0] - nx, p0[1] - ny)]
    m.prism(slot, axis, poly, a, b, bevel)


def leg(m, slot, axis, p0, p1, w, a, b, bevel=1.0):
    """Slanted member with horizontal ends (cut along u): width w measured along u.
    Use for legs and braces that must stand exactly on v = p0[1]."""
    poly = [(p0[0] - w / 2.0, p0[1]), (p0[0] + w / 2.0, p0[1]), (p1[0] + w / 2.0, p1[1]), (p1[0] - w / 2.0, p1[1])]
    m.prism(slot, axis, poly, a, b, bevel)


def strip(m, slot, axis, p0, p1, t, a, b, bevel=0.3):
    """Slanted member with vertical ends (cut along v): thickness t measured along v.
    Use for wires and rails that must end exactly at u = p0[0] / p1[0]."""
    poly = [(p0[0], p0[1] - t / 2.0), (p1[0], p1[1] - t / 2.0), (p1[0], p1[1] + t / 2.0), (p0[0], p0[1] + t / 2.0)]
    m.prism(slot, axis, poly, a, b, bevel)


def ring_xy(m, slot, cx, cy, r, z0, z1, t=2.0, n=12):
    """Horizontal ring (hoop rim, lid band) as n short bars in the XY plane."""
    pts = [(cx + r * math.cos(2 * math.pi * k / n), cy + r * math.sin(2 * math.pi * k / n)) for k in range(n)]
    for k in range(n):
        bar(m, slot, "z", pts[k], pts[(k + 1) % n], t, z0, z1, 0.5)


def wheel_y(m, tire_slot, hub_slot, cx, cz, r, y0, y1, hub_side, n=16):
    """Tyre along Y from y0 to y1 with a hub cap on the outer face (hub_side -1 = y0, +1 = y1)."""
    cyl(m, tire_slot, "y", cx, cz, r, y0, y1, n, 3.0)
    hr = r * 0.55
    if hub_side < 0:
        cyl(m, hub_slot, "y", cx, cz, hr, y0 - 3.0, y0 + 1.0, n, 1.0)
    else:
        cyl(m, hub_slot, "y", cx, cz, hr, y1 - 1.0, y1 + 3.0, n, 1.0)


# ---------------------------------------------------------------------------
# lighting
# ---------------------------------------------------------------------------
def b_streetlight_cobra(m, sx, sy, sz, v):
    """Galvanised davit pole with a cobra-head luminaire overhanging +X (the carriageway)."""
    c = 30.0
    m.box("Metal", (0, 0, 0), (60, 60, 12), BEVEL)                    # anchor-bolt base plate
    frustum(m, "Metal", c, c, 12, 40, 24, 18, 12, 2)                 # base cover
    cyl(m, "Metal", "z", c, c, 13, 40, 140, 12, 2)                   # lower shaft
    frustum(m, "Metal", c, c, 140, 840, 13, 8, 12, 1.5)              # tapered shaft
    m.box("Metal", (c + 12, c - 7, 70), (c + 15, c + 7, 100), 1)       # hand-hole cover
    # davit arm: rising curve made of three straight bars in the XZ plane
    pts = [(c, 820), (c + 40, 862), (c + 110, 880), (sx - 70, 884)]
    for p0, p1 in zip(pts, pts[1:]):
        bar(m, "Metal", "y", p0, p1, 9, c - 4.5, c + 4.5, 1.5)
    # luminaire housing (cobra head) and lens
    head = [(sx - 92, 872), (sx - 10, 868), (sx, 876), (sx - 6, 890), (sx - 40, sz), (sx - 88, 892)]
    m.prism("Metal", "y", head, c - 22, c + 22, 3)
    m.box("Glass", (sx - 80, c - 17, 862), (sx - 14, c + 17, 870), 1)
    m.box("Metal", (sx - 50, c - 6, sz - 6), (sx - 34, c + 6, sz - 2), 1)   # photocell


def b_postlamp_acorn(m, sx, sy, sz, v):
    """Older cast-iron post lamp with an acorn globe (downtown and the square)."""
    c = sx / 2.0
    m.box("Metal", (0, 0, 0), (sx, sy, 8), BEVEL)
    frustum(m, "Metal", c, c, 8, 46, 24, 16, 8, 2)
    cyl(m, "Metal", "z", c, c, 17, 46, 60, 8, 2)
    frustum(m, "Metal", c, c, 60, 120, 12, 9, 16, 1)
    cyl(m, "Metal", "z", c, c, 8, 120, 315, 16, 1)
    for k in range(8):  # fluting
        a = 2 * math.pi * (k + 0.5) / 8
        px, py = c + 8.5 * math.cos(a), c + 8.5 * math.sin(a)
        m.box("Metal", (px - 1.2, py - 1.2, 130), (px + 1.2, py + 1.2, 300), 0.5)
    cyl(m, "Metal", "z", c, c, 13, 315, 330, 12, 2)                   # collar
    frustum(m, "Metal", c, c, 330, 340, 13, 17, 12, 1)                # fitter
    frustum(m, "Glass", c, c, 340, 362, 16, 21, 16, 2)                # acorn globe
    cyl(m, "Glass", "z", c, c, 21, 362, 380, 16, 2)
    frustum(m, "Glass", c, c, 380, 400, 21, 12, 16, 2)
    frustum(m, "Metal", c, c, 400, 410, 13, 7, 12, 1)                 # cap
    cyl(m, "Metal", "z", c, c, 2.5, 410, sz, 8, 0.8)                   # finial


# ---------------------------------------------------------------------------
# utilities
# ---------------------------------------------------------------------------
POLE_INSULATORS_Y = (11.0, 91.0, 171.0, 251.0)   # crossarm insulator positions (module Y)
POLE_ARM_Z = 1000.0                                # crossarm bottom
POLE_WIRE_Z = 1030.0                               # conductor height on the insulators
POLE_CABLE_Z = 730.0                               # telephone/cable bundle clamp height


def b_utility_pole(m, sx, sy, sz, v):
    """Creosoted wood pole with a crossarm (across Y), pin insulators, braces and a cable clamp."""
    cx, cy = sx / 2.0, sy / 2.0
    cyl(m, "Wall", "z", cx, cy, sx / 2.0, 0, 60, 12, 0)                # butt at grade (exact pivot)
    frustum(m, "Wall", cx, cy, 60, sz, 19.5, 13, 12, 3)
    m.box("Wall", (cx - 6, 0, POLE_ARM_Z), (cx + 6, sy, POLE_ARM_Z + 10), 1.5, ())   # crossarm
    for s in (-1, 1):  # flat braces from pole to arm
        bar(m, "Metal", "x", (cy, POLE_ARM_Z - 60), (cy + s * 70, POLE_ARM_Z), 4, cx + 7, cx + 8, 0.5)
    for y in POLE_INSULATORS_Y:
        cyl(m, "Metal", "z", cx, y, 1.2, POLE_ARM_Z + 10, POLE_ARM_Z + 16, 8, 0.4)
        frustum(m, "Glass", cx, y, POLE_ARM_Z + 16, POLE_WIRE_Z, 6, 3.5, 12, 1)
    m.box("Metal", (sx - 4, cy - 5, POLE_CABLE_Z - 8), (sx, cy + 5, POLE_CABLE_Z + 8), 1)  # cable clamp
    for i, z in enumerate(range(140, 640, 45)):  # step bolts, alternating sides
        if i % 2:
            m.box("Metal", (cx - 1, cy + 13, z), (cx + 1, cy + 25, z + 2), 0.3)
        else:
            m.box("Metal", (cx - 1, cy - 25, z), (cx + 1, cy - 13, z + 2), 0.3)
    m.box("Sign", (cx + 12, cy - 5, 180), (cx + 14, cy + 5, 192), 0.5)  # pole number tag (blank)


def b_pole_transformer(m, sx, sy, sz, v):
    """Pole-top distribution transformer can; +X faces away from the pole."""
    c = sx / 2.0
    m.box("Metal", (0, c - 12, 10), (8, c + 12, 95), 1)               # hanger bracket on the pole side
    cyl(m, "Metal", "z", c, c, c, 0, 88, 16, 3)
    frustum(m, "Metal", c, c, 88, 98, c - 2, c - 8, 16, 2)            # lid
    for y in (c - 12, c + 12):
        frustum(m, "Glass", c, y, 98, sz - 4, 5, 3, 12, 1)              # bushings
        cyl(m, "Metal", "z", c, y, 1.5, sz - 4, sz, 8, 0.4)
    m.box("Metal", (sx - 3, c - 8, 30), (sx, c + 8, 60), 1)            # rating plate (blank)


def b_power_span(m, sx, sy, sz, v):
    """Overhead conductors between two poles: four conductors at the crossarm insulators
    (module X = 1, 81, 161, 241) and a heavier telephone/cable bundle 300 cm lower.
    The span is authored 1000 cm long and scaled along Y to the pole spacing."""
    def sag_line(xc, z_end, sag, t, slot):
        n = 10
        pts = []
        for i in range(n + 1):
            yy = sy * i / n
            u = 2.0 * i / n - 1.0
            pts.append((yy, z_end - sag * (1.0 - u * u)))
        for p0, p1 in zip(pts, pts[1:]):
            strip(m, slot, "x", p0, p1, t, xc - t / 2.0, xc + t / 2.0, 0.0)
        for (y0, y1) in ((0.0, 8.0), (sy - 8.0, sy)):  # dead-end sleeves
            m.box(slot, (xc - t / 2.0, y0, z_end - t / 2.0 - 0.5), (xc + t / 2.0, y1, z_end + t / 2.0), 0.4)
    for xc in (1.0, 81.0, 161.0, 241.0):
        sag_line(xc, sz - 1.0, 56.0, 2.0, "Metal")
    sag_line(121.0, 97.0, 94.0, 6.0, "Metal")


def b_hydrant(m, sx, sy, sz, v):
    """Two-way fire hydrant with a pumper nozzle facing +X (the street)."""
    c = sx / 2.0
    m.box("Metal", (0, 0, 0), (sx, sy, 4), 1)                         # ground flange
    cyl(m, "Metal", "z", c, c, 15, 4, 12, 12, 1.5)
    cyl(m, "Metal", "z", c, c, 11, 12, 58, 12, 1.5)                   # barrel
    cyl(m, "Metal", "z", c, c, 13, 54, 60, 12, 1)                     # bonnet flange
    frustum(m, "Metal", c, c, 60, 76, 12, 6, 12, 1.5)                 # bonnet dome
    cyl(m, "Metal", "z", c, c, 3.5, 76, sz, 8, 0.5)   # operating nut
    cyl(m, "Metal", "y", c, 42, 5, 0, sy, 12, 1)                      # hose nozzles (both sides)
    for y0, y1 in ((0, 3), (sy - 3, sy)):
        cyl(m, "Metal", "y", c, 42, 6.5, y0, y1, 8, 0.6)               # caps
    cyl(m, "Metal", "x", c, 36, 7.5, c, sx, 12, 1)                    # pumper nozzle
    cyl(m, "Metal", "x", c, 36, 8.5, sx - 4, sx, 8, 0.6)
    bar(m, "Metal", "y", (sx - 2, 30), (c + 8, 50), 1.2, c - 0.6 + 6, c + 0.6 + 6, 0.2)   # cap chain


# ---------------------------------------------------------------------------
# bins and boxes
# ---------------------------------------------------------------------------
def b_trash_can(m, sx, sy, sz, v):
    v = v or "metal"
    c = sx / 2.0
    if v == "metal":
        cyl(m, "Trim", "z", c, c, c, 0, 84, 8, 3)                       # octagonal painted can
        for z in (8.0, 44.0, 76.0):
            cyl(m, "Metal", "z", c, c, c - 1.5, z, z + 4, 8, 0.8)        # inset bands (reads as hoops)
        frustum(m, "Metal", c, c, 84, 94, c - 2, c - 12, 8, 2)          # domed lid
        m.box("Metal", (c - 20, c - 22, 74), (c + 22 - 2, c + 22, 86), 1)  # side opening hood
        m.box("Metal", (c - 6, c - 3, 94), (c + 6, c + 3, sz), 1)       # lid knob
    else:  # "wire": classic wire-mesh basket on a ring base
        cyl(m, "Metal", "z", c, c, c, 0, 6, 16, 1.5)
        n = 20
        for k in range(n):
            a = 2 * math.pi * (k + 0.5) / n
            r = c - 3
            px, py = c + r * math.cos(a), c + r * math.sin(a)
            m.box("Metal", (px - 1, py - 1, 6), (px + 1, py + 1, sz - 6), 0.3)
        for z in (6.0, 40.0, sz - 8):
            ring_xy(m, "Metal", c, c, c - 3, z, z + 2, 2.0, 16)
        cyl(m, "Metal", "z", c, c, c - 1, sz - 6, sz, 16, 1)


def b_recycle_bin(m, sx, sy, sz, v):
    """Wheeled curbside cart (lid hinge at the back, -X), tapered body."""
    wheel_y(m, "Ground", "Metal", 12, 10, 10, 3, 9, -1, 12)
    wheel_y(m, "Ground", "Metal", 12, 10, 10, sy - 9, sy - 3, 1, 12)
    m.prism("Trim", "y", [(8, 8), (sx - 4, 8), (sx - 2, 95), (6, 95)], 6, sy - 6, 3)   # body
    m.prism("Trim", "y", [(0, 95), (sx, 95), (sx, 101), (2, sz)], 4, sy - 4, 2)        # lid with lip
    cyl(m, "Metal", "y", 6, 10, 2, 3, sy - 3, 8, 0.5)                                    # axle
    m.box("Trim", (0, 8, 86), (8, sy - 8, 92), 1.5)                                     # handle bar
    m.box("Trim", (sx - 4, sy / 2 - 10, 40), (sx, sy / 2 + 10, 60), 1)                  # front grip


def b_news_box(m, sx, sy, sz, v):
    """Generic coin-op newspaper box: pedestal, window door facing +X, coin mech on top."""
    m.box("Metal", (0, 0, 0), (sx, sy, 3), 1)
    m.box("Metal", (sx / 2 - 8, sy / 2 - 8, 3), (sx / 2 + 8, sy / 2 + 8, 30), 1)
    m.box("Trim", (0, 0, 30), (sx - 3, sy, 100), 3)
    m.box("Trim", (sx - 3, 2, 60), (sx - 1, sy - 2, 98), 1)            # door frame
    m.box("Glass", (sx - 1, 6, 64), (sx, sy - 6, 94), 0)               # window
    m.box("Metal", (sx - 2, sy / 2 - 6, 54), (sx, sy / 2 + 6, 58), 0.5)  # handle
    m.box("Metal", (sx - 18, 8, 100), (sx - 3, sy - 8, sz), 2)        # coin mechanism
    m.box("Metal", (sx - 4, sy - 16, 103), (sx - 3 + 1, sy - 12, 107), 0.3)


def b_payphone(m, sx, sy, sz, v):
    """80s/90s outdoor payphone on a pedestal with a three-sided hood; phone faces +X."""
    m.box("Metal", (6, 24, 0), (40, 56, 4), 1)                         # base plate
    m.box("Metal", (14, 32, 4), (28, 48, 104), 2)                      # pedestal post
    m.box("Metal", (0, 0, 100), (5, sy, 215), 2)                       # back panel
    for y0, y1 in ((0, 4), (sy - 4, sy)):
        m.box("Metal", (0, y0, 100), (sx, y1, 108), 1)                  # side frames
        m.box("Metal", (sx - 4, y0, 108), (sx, y1, 215), 1)
        m.box("Glass", (5, y0 + 1, 108), (sx - 4, y1 - 1, 207), 0)
        m.box("Metal", (0, y0, 207), (sx, y1, 215), 1)
    m.box("Sign", (0, 0, 215), (sx, sy, sz), 2)                        # lit header (no text)
    m.box("Metal", (5, 22, 112), (18, 58, 190), 2)                     # phone body
    m.box("Trim", (17, 30, 160), (19, 50, 180), 0.5)                   # card/instruction plate
    for r in range(4):
        for col in range(3):
            y = 34 + col * 5
            z = 128 + r * 6
            m.box("Trim", (18, y, z), (19.5, y + 3, z + 3), 0.3)        # keypad
    m.box("Metal", (18, 46, 140), (19.5, 52, 142), 0.3)                # coin slot
    m.box("Trim", (18, 18, 140), (24, 23, 186), 1.5)                   # handset in its cradle
    m.box("Trim", (16, 17, 140), (22, 24, 150), 1)
    m.box("Trim", (16, 17, 176), (22, 24, 186), 1)
    bar(m, "Metal", "x", (20, 140), (24, 118), 1.6, 18, 19.5, 0.3)     # armoured cord
    m.box("Metal", (5, 8, 108), (30, sy - 8, 112), 1)                  # shelf


def b_collection_mailbox(m, sx, sy, sz, v):
    """Generic blue street collection box (unbranded): legs, rounded top, pull-down chute on +X."""
    for (x0, y0) in ((0, 0), (sx - 8, 0), (0, sy - 8), (sx - 8, sy - 8)):
        m.box("Metal", (x0, y0, 0), (x0 + 8, y0 + 8, 24), 1)
    m.box("Trim", (2, 0, 20), (sx - 4, sy, 100), 3)
    r = sy / 2.0
    top = [(0.0, 100.0), (sy, 100.0)] + [(r + r * math.cos(math.radians(a)), 100 + (sz - 100) * math.sin(math.radians(a)))
                                         for a in range(15, 180, 15)]
    m.prism("Trim", "x", top, 2, sx - 4, 2)
    m.prism("Metal", "y", [(sx - 4, 88), (sx, 92), (sx, 106), (sx - 4, 108)], 8, sy - 8, 1)   # chute
    m.box("Metal", (sx - 2, sy / 2 - 6, 104), (sx, sy / 2 + 6, 107), 0.5)                      # pull
    m.box("Trim", (sx - 4.5, 6, 30), (sx - 3, sy - 6, 82), 1)                                   # door panel


# ---------------------------------------------------------------------------
# transit and traffic
# ---------------------------------------------------------------------------
def b_bus_shelter(m, sx, sy, sz, v):
    """Glass bus shelter, open to +X (the curb), ad lightbox at the +Y end, bench inside."""
    for x0 in (0.0, sx - 8):
        for y0 in (0.0, sy - 8):
            m.box("Metal", (x0, y0, 0), (x0 + 8, y0 + 8, 246), 1.5)
    m.prism("Metal", "y", [(-0.0, 246), (sx, 246), (sx, 252), (0, sz)], 0, sy, 3)   # roof, falls to the curb
    m.box("Metal", (2, 8, 10), (6, sy - 8, 16), 1)                     # back rails
    m.box("Metal", (2, 8, 226), (6, sy - 8, 232), 1)
    m.box("Glass", (3, 8, 16), (5, sy - 8, 226), 0)                    # back glass
    m.box("Metal", (2, sy / 2 - 3, 16), (6, sy / 2 + 3, 226), 0.8)      # mullion
    m.box("Metal", (8, 2, 10), (120, 6, 16), 1)                        # -Y side panel
    m.box("Metal", (8, 2, 226), (120, 6, 232), 1)
    m.box("Glass", (8, 3, 16), (120, 5, 226), 0)
    m.box("Metal", (118, 2, 16), (124, 6, 226), 1)
    m.box("Metal", (8, sy - 18, 10), (124, sy - 2, 232), 2)            # +Y ad lightbox frame
    m.box("Sign", (12, sy - 19, 30), (120, sy - 17, 212), 0)           # ad panel (blank art)
    m.box("Sign", (12, sy - 3, 30), (120, sy - 1, 212), 0)
    m.box("Trim", (18, 40, 44), (56, sy - 60, 48), 1.5)                # bench
    for y in (60.0, sy / 2.0, sy - 80.0):
        m.box("Metal", (24, y - 2, 0), (50, y + 2, 44), 0.8)
    m.box("Sign", (sx - 3, sy / 2 - 40, 252), (sx, sy / 2 + 40, 256), 0.5)   # route strip on the fascia


def b_bus_stop_sign(m, sx, sy, sz, v):
    c = sy / 2.0
    cyl(m, "Metal", "z", 10, c, 3.5, 0, 284, 8, 0.6)
    m.box("Sign", (8, 0, 232), (12, sy, sz), 2)                        # stop flag (icon art only)
    m.box("Metal", (0, c - 7, 140), (20, c + 7, 188), 2)               # timetable case
    m.box("Glass", (19, c - 5, 144), (20, c + 5, 184), 0)


def b_street_name_sign(m, sx, sy, sz, v):
    """Corner post with two crossed street-name blades (Y blade low, X blade high)."""
    c = sx / 2.0
    m.box("Metal", (c - 4, c - 4, 0), (c + 4, c + 4, 300), 1)
    m.box("Sign", (c - 1.5, 0, 284), (c + 1.5, sy, 302), 1)
    m.box("Metal", (c - 4, c - 4, 302), (c + 4, c + 4, 306), 0.5)
    m.box("Sign", (0, c - 1.5, 306), (sx, c + 1.5, 324), 1)
    m.box("Metal", (c - 3, c - 3, 324), (c + 3, c + 3, sz), 1)         # cap bracket


def b_stop_sign(m, sx, sy, sz, v):
    """Square-tube post with an octagonal sign facing +X. White border = Trim octagon behind."""
    c = sy / 2.0
    zc = sz - c
    m.box("Metal", (0, c - 3, 0), (6, c + 3, zc + 20), 0.8)
    m.prism("Trim", "x", ngon(c, zc, c, 8), 6, 7.5, 0.4)
    m.prism("Sign", "x", ngon(c, zc, c - 3, 8), 7.5, sx, 0.6)


def b_signal_mast(m, sx, sy, sz, v):
    """Traffic signal pole at the +Y end with a mast arm reaching back along -Y over the
    approach lanes; heads face +X (the arriving traffic). Placed on the right-hand curb.
    Variant 'flasher': one blinking head (for signal_blinking_yellow junctions)."""
    v = v or "standard"
    c = sx / 2.0
    py = sy - c                                                        # pole axis (module Y)
    m.box("Metal", (0, sy - sx, 0), (sx, sy, 10), 2)                   # base plate
    frustum(m, "Metal", c, py, 10, 40, 24, 17, 12, 2)
    cyl(m, "Metal", "z", c, py, 15, 40, sz - 30, 12, 2)
    frustum(m, "Metal", c, py, sz - 30, sz, 15, 6, 12, 2)              # pole cap
    m.box("Metal", (c - 12, py - 18, 610), (c + 12, py - 10, 660), 1)  # arm clamp
    bar(m, "Metal", "x", (6, 690), (py - 14, 640), 12, c - 6, c + 6, 2)          # mast arm
    bar(m, "Metal", "x", (sy * 0.55, 692), (py - 14, 700), 4, c - 2, c + 2, 0.5)  # tie rod
    cyl(m, "Metal", "y", c, 690, 8, 0, 8, 8, 1)                        # arm end cap
    m.box("Sign", (c - 1.5, py - 300, 690), (c + 1.5, py - 120, 712), 1)   # street-name blade on the arm

    def head(yc, lenses):
        top = 680.0
        h = 34.0 * lenses + 8
        m.box("Metal", (c - 2, yc - 3, top - 4), (c + 2, yc + 3, top + 6), 0.5)       # hanger
        m.box("Metal", (c - 14, yc - 17, top - 4 - h), (c + 14, yc + 17, top - 4), 2)  # housing
        m.box("Trim", (c - 16, yc - 25, top - 8 - h), (c - 14, yc + 25, top), 0.5)     # back plate
        for i in range(lenses):
            zc = top - 4 - 21 - 34 * i
            cyl(m, "Glass", "x", yc, zc, 11, c + 14, c + 16, 12, 0.5)
            m.prism("Metal", "x", [(yc - 13, zc + 13), (yc + 13, zc + 13), (yc + 13, zc + 10), (yc - 13, zc + 10)],
                    c + 14, c + 26, 0.5)                                                  # visor
    if v == "standard":
        head(sy * 0.45, 3)
        head(sy * 0.15, 3)
        # pole-mounted near-side head
        m.box("Metal", (c + 15, py - 14, 300), (sx - 2, py + 14, 400), 2)
        for zc in (330.0, 372.0):
            cyl(m, "Glass", "x", py, zc, 10, sx - 2, sx, 12, 0.5)
    elif v == "flasher":
        head(sy * 0.4, 1)
    else:
        raise ValueError(v)


def b_traffic_cone(m, sx, sy, sz, v):
    c = sx / 2.0
    m.box("Sign", (0, 0, 0), (sx, sy, 4), 1.5)
    frustum(m, "Sign", c, c, 4, sz, 14, 3, 16, 1)
    frustum(m, "Trim", c, c, 34, 46, 14 - 11 * 30 / 68.0 + 0.6, 14 - 11 * 42 / 68.0 + 0.6, 16, 0.5)


# ---------------------------------------------------------------------------
# street surface
# ---------------------------------------------------------------------------
def b_curb(m, sx, sy, sz, v):
    """Concrete curb tile, 200 cm long; +X faces the carriageway (rounded nose), tiles along Y."""
    m.prism("Ground", "y", [(0, 0), (sx, 0), (sx, sz - 5), (sx - 5, sz), (0, sz)], 0, sy, 1.5, TILE_Y)


def b_sidewalk_slab(m, sx, sy, sz, v):
    """One poured sidewalk flag; the chamfer reads as the tooled joint."""
    m.box("Ground", (0, 0, 0), (sx, sy, sz), 1.5)


def b_manhole(m, sx, sy, sz, v):
    c = sx / 2.0
    cyl(m, "Metal", "z", c, c, c, 0, 1.5, 16, 0.4)
    cyl(m, "Metal", "z", c, c, c - 6, 1.5, sz - 1.0, 16, 0.3)
    for k in range(5):  # cast tread bars
        y = c - 24 + 12 * k
        m.box("Metal", (c - 26 + abs(k - 2) * 4, y - 1.5, sz - 1.0), (c + 26 - abs(k - 2) * 4, y + 1.5, sz), 0)


def b_storm_drain(m, sx, sy, sz, v):
    """Curb-inlet grate in the gutter; +X faces the curb."""
    m.box("Metal", (0, 0, 0), (sx, sy, 1.5), 0.4)
    for k in range(9):
        y = 8 + k * (sy - 16) / 8.0
        m.box("Metal", (4, y - 1.5, 1.5), (sx - 4, y + 1.5, sz), 0.3)
    m.box("Metal", (4, 4, 1.5), (sx - 4, 8, sz), 0.3)
    m.box("Metal", (4, sy - 8, 1.5), (sx - 4, sy - 4, sz), 0.3)


# ---------------------------------------------------------------------------
# seating, planting, bikes
# ---------------------------------------------------------------------------
def b_bench(m, sx, sy, sz, v):
    """Park bench, cast ends and wooden slats; sitter faces +X."""
    for y0 in (8.0, sy - 16.0):
        m.box("Metal", (6, y0, 0), (14, y0 + 8, 44), 1)                  # back leg
        m.box("Metal", (sx - 16, y0, 0), (sx - 8, y0 + 8, 44), 1)        # front leg
        m.box("Metal", (6, y0, 38), (sx - 8, y0 + 8, 44), 1)             # seat rail
        leg(m, "Metal", "y", (12, 40), (5, sz - 6), 6, y0, y0 + 8, 1)    # back upright
        m.box("Metal", (8, y0, 60), (sx, y0 + 8, 64), 1)                 # armrest
        m.box("Metal", (sx - 6, y0, 44), (sx - 2, y0 + 8, 64), 0.8)
    for k in range(4):                                                   # seat slats
        x0 = 10 + k * 13
        m.box("Trim", (x0, 0, 44), (x0 + 11, sy, 48), 1)
    for k in range(3):                                                   # back slats, raked
        t0 = 0.22 + 0.24 * k
        p0 = (16 - 8 * t0, 40 + (sz - 46) * t0)
        p1 = (16 - 8 * (t0 + 0.17), 40 + (sz - 46) * (t0 + 0.17))
        bar(m, "Trim", "y", p0, p1, 3, 0, sy, 1)
    m.box("Trim", (0, 0, sz - 7), (8, sy, sz), 1.5)                      # top back rail


def b_planter(m, sx, sy, sz, v):
    """Concrete sidewalk planter with low shrubs."""
    m.box("Wall", (0, 0, 0), (sx, sy, 50), BEVEL)
    m.box("Ground", (5, 5, 50), (sx - 5, sy - 5, 52), 0)
    kg = _kg()
    for (cx, cy, r, h) in ((sx * 0.3, sy * 0.28, 16, sz), (sx * 0.62, sy * 0.55, 18, sz - 3), (sx * 0.35, sy * 0.78, 14, sz - 6)):
        m.add("Ground", kg.pyramid_solid(cx, cy, 50, h, r, 7, 0.3), 1.0, ("-z",))


def b_bike_rack(m, sx, sy, sz, v):
    """Three inverted-U hoops on a base rail; hoops run along X."""
    m.box("Metal", (0, 0, 0), (sx, sy, 3), 1)
    for k in range(3):
        y = 25 + k * (sy - 50) / 2.0
        for x in (6.0, sx - 6.0):
            cyl(m, "Metal", "z", x, y, 3, 3, sz - 6, 8, 0.6)
        m.box("Metal", (3, y - 3, sz - 6), (sx - 3, y + 3, sz), 2)


def b_picnic_table(m, sx, sy, sz, v):
    """Classic A-frame picnic table; boards along Y."""
    for k in range(5):                                                   # top boards
        x0 = 34 + k * 19
        m.box("Trim", (x0, 0, sz - 5), (x0 + 17, sy, sz), 1)
    for x0 in (0.0, sx - 26):                                            # seat planks
        m.box("Trim", (x0, 8, 41), (x0 + 26, sy - 8, 46), 1)
    for y0 in (22.0, sy - 30.0):
        leg(m, "Trim", "y", (32, 0), (62, sz - 5), 9, y0, y0 + 8, 1)    # A legs
        leg(m, "Trim", "y", (sx - 32, 0), (sx - 62, sz - 5), 9, y0, y0 + 8, 1)
        m.box("Trim", (0, y0, 33), (sx, y0 + 8, 41), 1)                  # seat bearer
        m.box("Trim", (30, y0, sz - 13), (sx - 30, y0 + 8, sz - 5), 1)   # top bearer


def b_basketball_hoop(m, sx, sy, sz, v):
    """Driveway hoop on a fill-able base; board faces +X, rim reaches the +X edge."""
    c = sy / 2.0
    m.prism("Trim", "y", [(0, 0), (70, 0), (70, 28), (8, 36), (0, 36)], c - 45, c + 45, 3)   # base tank
    for y in (c - 46, c + 44):
        cyl(m, "Metal", "y", 14, 8, 8, y, y + 2, 12, 0.5)                                    # wheels
    cyl(m, "Metal", "z", 30, c, 6, 28, 300, 12, 1)                                           # pole
    bar(m, "Metal", "y", (30, 290), (sx - 30, 300), 5, c - 30, c - 26, 0.8)                  # arms
    bar(m, "Metal", "y", (30, 290), (sx - 30, 300), 5, c + 26, c + 30, 0.8)
    bar(m, "Metal", "y", (30, 250), (sx - 30, 262), 5, c - 30, c - 26, 0.8)
    bar(m, "Metal", "y", (30, 250), (sx - 30, 262), 5, c + 26, c + 30, 0.8)
    m.box("Trim", (sx - 30, 0, 240), (sx - 26, sy, sz), 2)                                    # backboard
    m.box("Metal", (sx - 26, c - 10, 276), (sx - 22, c + 10, 290), 0.5)                       # rim bracket
    ring_xy(m, "Metal", sx - 11, c, 10.5, 286, 288, 1.2, 12)                                  # rim
    frustum(m, "Glass", sx - 11, c, 250, 286, 7, 9.5, 12, 0.3)                                 # net (pale)


def b_chainlink(m, sx, sy, sz, v):
    """Chain-link fence bay, 300 cm along Y (tiles; the next bay brings the next post)."""
    c = sx / 2.0
    cyl(m, "Metal", "z", c, c, c, 0, sz - 4, 12, 1)                      # line post
    frustum(m, "Metal", c, c, sz - 4, sz, c, c - 1.5, 12, 0.4)
    cyl(m, "Metal", "y", c, sz - 10, 2.2, 0, sy, 8, 0.0, TILE_Y)         # top rail
    cyl(m, "Metal", "y", c, 6, 0.8, 0, sy, 6, 0.0, TILE_Y)               # tension wire
    # diamond mesh: two families of 45 deg wires clipped to the panel
    z0, z1, y0, y1 = 6.0, sz - 10.0, 2 * c, sy - 0.5
    pitch = 16.0
    for fam in (1, -1):
        k0 = int(math.floor((y0 - (z1 - z0)) / pitch)) - 1
        k1 = int(math.ceil(y1 / pitch)) + 1
        for k in range(k0, k1):
            b = k * pitch  # line: y = b + fam * (z - z0) for fam 1; y = b + (z1 - z) for fam -1
            pts = []
            for z in (z0, z1):
                y = b + (z - z0) if fam == 1 else b + (z1 - z)
                pts.append((y, z))
            # clip segment to y0..y1
            (ya, za), (yb, zb) = pts
            def lerp(t):
                return (ya + (yb - ya) * t, za + (zb - za) * t)
            ts = [0.0, 1.0]
            for yy in (y0, y1):
                if (ya - yy) * (yb - yy) < 0:
                    ts.append((yy - ya) / (yb - ya))
            ts.sort()
            seg = None
            for t0, t1 in zip(ts, ts[1:]):
                pm = lerp(0.5 * (t0 + t1))
                if y0 <= pm[0] <= y1 and t1 - t0 > 1e-3:
                    seg = (lerp(t0), lerp(t1))
            if seg is None:
                continue
            (pa, pb) = seg
            if math.hypot(pb[0] - pa[0], pb[1] - pa[1]) < 3.0:
                continue
            bar(m, "Metal", "x", pa, pb, 0.6, c - 0.3 + (0.35 if fam > 0 else -0.35), c + 0.3 + (0.35 if fam > 0 else -0.35), 0.0)


# ---------------------------------------------------------------------------
# cars (boxy 80s-90s, unbranded). X forward = +X (front bumper at X = size), Y across.
# ---------------------------------------------------------------------------
def _car_common(m, L, W, wheel_r, wheel_x, body_z0, belt_z, ride_slot="Trim"):
    for x in wheel_x:
        wheel_y(m, "Ground", "Metal", x, wheel_r, wheel_r, 3, 23, -1, 16)
        wheel_y(m, "Ground", "Metal", x, wheel_r, wheel_r, W - 23, W - 3, 1, 16)
    m.box(ride_slot, (8, 5, body_z0), (L - 8, W - 5, belt_z), 4)                 # lower body (tub)
    m.box("Metal", (L - 10, 4, body_z0 + 4), (L, W - 4, body_z0 + 20), 3)         # front bumper
    m.box("Metal", (0, 4, body_z0 + 4), (10, W - 4, body_z0 + 20), 3)             # rear bumper
    m.box("Metal", (L - 9, W * 0.28, body_z0 + 24), (L - 7, W * 0.72, belt_z - 6), 0.5)   # grille
    for y0 in (10.0, W - 32.0):
        m.box("Glass", (L - 9, y0, belt_z - 22), (L - 7, y0 + 22, belt_z - 8), 0.5)       # square headlights
        m.box("Sign", (7, y0, belt_z - 24), (9, y0 + 22, belt_z - 8), 0.5)               # tail lamps
    m.box("Metal", (L * 0.25, 4, body_z0 + 26), (L * 0.8, 5, body_z0 + 30), 0.3)      # rub strips
    m.box("Metal", (L * 0.25, W - 5, body_z0 + 26), (L * 0.8, W - 4, body_z0 + 30), 0.3)


def _cabin(m, x_rear, x_rear_top, x_front_top, x_front, z0, z1, W, inset=10.0):
    poly = [(x_rear, z0), (x_front, z0), (x_front_top, z1 - 3), (x_rear_top, z1 - 3)]
    m.prism("Glass", "y", poly, inset, W - inset, 2)
    m.box("Trim", (x_rear_top - 2, inset - 2, z1 - 4), (x_front_top + 2, W - inset + 2, z1), 2)   # roof skin
    for y0, y1 in ((inset - 2, inset + 2), (W - inset - 2, W - inset + 2)):  # pillars
        bar(m, "Trim", "y", (x_front, z0), (x_front_top, z1 - 2), 7, y0, y1, 1)
        bar(m, "Trim", "y", (x_rear, z0), (x_rear_top, z1 - 2), 9, y0, y1, 1)
        bar(m, "Trim", "y", ((x_rear + x_front) / 2.0 - 2, z0), ((x_rear_top + x_front_top) / 2.0 - 2, z1 - 2), 6, y0, y1, 1)


def b_car_sedan(m, sx, sy, sz, v):
    L, W = sx, sy
    _car_common(m, L, W, 30, (90, L - 110), 18, 80)
    _cabin(m, 120, 150, 300, 340, 80, sz, W)
    for y0, y1 in ((0, 6), (W - 6, W)):
        m.box("Metal", (322, y0, 82), (332, y1, 92), 1)                           # mirrors


def b_car_wagon(m, sx, sy, sz, v):
    L, W = sx, sy
    _car_common(m, L, W, 30, (92, L - 112), 18, 82)
    _cabin(m, 20, 26, 312, 352, 82, sz - 6, W)
    for y0, y1 in ((W * 0.2, W * 0.2 + 5), (W * 0.8 - 5, W * 0.8)):
        m.box("Metal", (40, y0, sz - 8), (280, y1, sz), 1)                       # roof rack rails
    for y0, y1 in ((4.0, 5.0), (W - 5.0, W - 4.0)):
        m.box("Wall", (24, y0, 46), (L - 140, y1, 76), 0.4)                       # wood-panel sides
    for y0, y1 in ((0, 6), (W - 6, W)):
        m.box("Metal", (334, y0, 84), (344, y1, 94), 1)


def b_car_pickup(m, sx, sy, sz, v):
    L, W = sx, sy
    _car_common(m, L, W, 36, (104, L - 116), 22, 100)
    _cabin(m, 300, 310, 410, 440, 100, sz, W, 12)
    m.box("Trim", (12, 5, 100), (290, 12, 130), 2)                               # bed sides
    m.box("Trim", (12, W - 12, 100), (290, W - 5, 130), 2)
    m.box("Trim", (10, 5, 100), (18, W - 5, 128), 2)                             # tailgate
    m.box("Trim", (284, 5, 100), (296, W - 5, 136), 2)                           # bed front
    m.box("Metal", (18, 12, 100), (284, W - 12, 102), 0.5)                       # bed floor
    for y0, y1 in ((0, 6), (W - 6, W)):
        m.box("Metal", (420, y0, 104), (432, y1, 116), 1)


# ---------------------------------------------------------------------------
# lived-in clutter
# ---------------------------------------------------------------------------
def b_garbage_bags(m, sx, sy, sz, v):
    kg = _kg()
    bags = ((26, 28, 24, 0, sz), (sx - 24, 34, 22, 0, sz - 10), (42, sy - 24, 23, 0, sz - 14))
    for (cx, cy, r, z0, top) in bags:
        frustum(m, "Metal", cx, cy, z0, top * 0.62, r * 0.8, r, 8, 3)
        frustum(m, "Metal", cx, cy, top * 0.62, top - 10, r, r * 0.35, 8, 3)
        m.add("Metal", kg.pyramid_solid(cx, cy, top - 12, top, 6, 6, 0.2), 1.0, ("-z",))   # tie knot
    m.box("Metal", (0, 6, 0), (10, 50, 4), 1)                       # slumped bag skirt (touches X=0)
    m.box("Metal", (10, 0, 0), (40, 8, 3), 1)                       # (touches Y=0)
    m.box("Metal", (sx - 8, 20, 0), (sx, 50, 3), 1)
    m.box("Metal", (20, sy - 6, 0), (60, sy, 3), 1)


def b_leaf_pile(m, sx, sy, sz, v):
    kg = _kg()
    m.box("Ground", (0, 0, 0), (sx, sy, 3), 2)                      # scattered layer
    for (cx, cy, r, h) in ((sx * 0.4, sy * 0.45, 52, sz), (sx * 0.68, sy * 0.6, 40, sz - 8), (sx * 0.25, sy * 0.7, 30, sz - 14)):
        m.add("Ground", kg.pyramid_solid(cx, cy, 2, h, r, 9, 0.4), 3.0, ("-z",))


def b_kid_bike(m, sx, sy, sz, v):
    """Kid's bike on its kickstand; X forward, wheels 40 cm."""
    c = sy / 2.0
    r = 20.0
    for x in (r, sx - r):
        cyl(m, "Ground", "y", x, r, r, c - 2.5, c + 2.5, 16, 1)      # tyre
        cyl(m, "Metal", "y", x, r, 4, c - 4, c + 4, 8, 0.5)          # hub
    rear, front = (r, r), (sx - r, r)
    seat_p, head_p, bb = (44, 52), (sx - 34, 56), (54, 18)
    for p0, p1 in ((rear, seat_p), (rear, bb), (bb, seat_p), (seat_p, head_p), (bb, head_p), (head_p, front)):
        bar(m, "Sign", "y", p0, p1, 3.2, c - 1.6, c + 1.6, 0.4)
    m.box("Trim", (36, c - 6, 56), (56, c + 6, 62), 1.5)                 # saddle
    bar(m, "Metal", "y", (head_p[0], 56), (head_p[0] - 4, sz - 2), 2.4, c - 1.2, c + 1.2, 0.3)
    m.box("Metal", (head_p[0] - 8, 0, sz - 3), (head_p[0] - 4, sy, sz), 0.6)   # handlebar
    m.box("Trim", (head_p[0] - 9, 0, sz - 4), (head_p[0] - 3, 8, sz), 0.8)     # grips
    m.box("Trim", (head_p[0] - 9, sy - 8, sz - 4), (head_p[0] - 3, sy, sz), 0.8)
    bar(m, "Metal", "x", (c + 1, 18), (c + 12, 0.8), 1.6, 50, 52, 0.2)       # kickstand
    cyl(m, "Metal", "y", bb[0], bb[1], 6, c + 1.6, c + 3, 12, 0.3)          # chainring


def b_hose_reel(m, sx, sy, sz, v):
    """Garden hose reel cart: A frame, drum with green hose coiled on it, handle at the back."""
    c = sy / 2.0
    for y0 in (0.0, sy - 4):
        leg(m, "Metal", "y", (6, 0), (sx / 2.0, 52), 3, y0, y0 + 4, 0.5)
        leg(m, "Metal", "y", (sx - 6, 0), (sx / 2.0, 52), 3, y0, y0 + 4, 0.5)
        leg(m, "Metal", "y", (sx / 2.0, 52), (2, sz - 4), 3, y0, y0 + 4, 0.5)
        m.box("Metal", (0, y0, 0), (12, y0 + 4, 3), 0.5)
    m.box("Metal", (0, 0, sz - 4), (4, sy, sz), 0.8)                       # handle
    cyl(m, "Metal", "y", sx / 2.0, 44, 4, 3, sy - 3, 8, 0.5)               # axle
    cyl(m, "Metal", "y", sx / 2.0, 44, 20, 6, 10, 16, 0.8)                 # drum flanges
    cyl(m, "Metal", "y", sx / 2.0, 44, 20, sy - 10, sy - 6, 16, 0.8)
    cyl(m, "Ground", "y", sx / 2.0, 44, 15, 10, sy - 10, 16, 2)            # coiled hose
    m.box("Metal", (sx - 10, c - 3, 2), (sx, c + 3, 8), 1)                 # spray nozzle on the ground


# ---------------------------------------------------------------------------
# trees (WLD-09): seasonal street and yard trees
# ---------------------------------------------------------------------------
# Bark = the Wood slot (M_ITH_Building, bark instance via kit_street.json 'materials'); leaves = the
# Foliage slot (M_ITH_Foliage). Every leaf clump is ONE convex solid, so kitgen writes one stable
# random per clump into COLOR_0.B (kitgen.PART_RANDOM_SLOTS): the master colours the clumps through
# yellow/orange/red by it in autumn and clips them away in that order, leaving the limbs bare.
# Limbs reach ~75 % of the way into their clump, so the winter silhouette still reads as a crown.
def _hash01(i, salt=0):
    """Deterministic hash -> [0,1) (no random generator, no Python hash())."""
    x = (i * 2654435761 + salt * 40503 + 12345) & 0xFFFFFFFF
    x ^= x >> 13
    x = (x * 1274126177) & 0xFFFFFFFF
    x ^= x >> 16
    return x / 4294967296.0


def clump(m, slot, c, r, bevel=0.0):
    """Leaf clump: faceted ellipsoid from 26 face directions; axis faces sit exactly at c +/- r."""
    kg = _kg()
    normals, offsets, labels = [], [], []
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
                labels.append(f"b{len(labels)}")
    m.add(slot, kg.Solid(normals, offsets, labels), bevel)


def limb(m, slot, p0, p1, r0, r1, n=6, bevel=0.0):
    """Tapered n-sided branch along any 3D direction (apothem r0 at p0, r1 at p1), flat end caps."""
    kg = _kg()
    d = [p1[i] - p0[i] for i in range(3)]
    L = math.sqrt(sum(v * v for v in d))
    d = [v / L for v in d]
    a = (0.0, 0.0, 1.0) if abs(d[2]) < 0.9 else (1.0, 0.0, 0.0)
    u = [a[1] * d[2] - a[2] * d[1], a[2] * d[0] - a[0] * d[2], a[0] * d[1] - a[1] * d[0]]
    lu = math.sqrt(sum(v * v for v in u))
    u = [v / lu for v in u]
    w = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]]
    normals, offsets, labels = [], [], []
    for k in range(n):
        phi = 2 * math.pi * k / n
        e = [math.cos(phi) * u[i] + math.sin(phi) * w[i] for i in range(3)]
        nrm = [e[i] * L + d[i] * (r0 - r1) for i in range(3)]
        q = [p0[i] + r0 * e[i] for i in range(3)]
        normals.append(nrm)
        offsets.append(sum(nrm[i] * q[i] for i in range(3)))
        labels.append(f"s{k}")
    normals += [[-v for v in d], d]
    offsets += [-sum(d[i] * p0[i] for i in range(3)), sum(d[i] * p1[i] for i in range(3))]
    labels += ["-a", "+a"]
    m.add(slot, kg.Solid(normals, offsets, labels), bevel)


def _crown_clumps(sx, sy, sz, zc, az, n, rmin, rmax, salt, flat=0.8, low=-0.45):
    """Leaf clump list [(centre, radii)] filling an ellipsoid crown centred (sx/2, sy/2, zc) whose
    horizontal semi-axes are sx/2, sy/2 (vertical az, top exactly at sz). Five 'extreme' clumps touch
    the module box (+-X, +-Y, top) so the mesh fills it exactly; the rest sit on a jittered Fibonacci
    shell over the upper crown (directions with z > low), so the bare trunk shows under the crown."""
    cx, cy = sx / 2.0, sy / 2.0
    ax, ay = sx / 2.0, sy / 2.0
    out = []
    golden = math.pi * (3.0 - math.sqrt(5.0))
    for i in range(n):
        z = 1.0 - (1.0 - low) * (i + 0.5) / n
        rr = math.sqrt(max(0.0, 1.0 - z * z))
        phi = i * golden + 2 * math.pi * _hash01(salt, 7)
        r = rmin + (rmax - rmin) * _hash01(i, salt)
        shell = 0.62 + 0.38 * _hash01(i, salt + 1)
        rad = (r, r, r * flat)
        c = (cx + math.cos(phi) * rr * (ax - r) * shell,
             cy + math.sin(phi) * rr * (ay - r) * shell,
             min(sz - rad[2], zc + z * (az - rad[2]) * shell))
        out.append((c, rad))
    r = rmax
    rad = (r, r, r * flat)
    for k, c in enumerate(((r, cy, zc), (sx - r, cy, zc), (cx, r, zc), (cx, sy - r, zc))):
        ang = 0.25 * (_hash01(k, salt + 3) - 0.5)          # a little off-axis, still touching the face
        if k < 2:
            c = (c[0], cy + ang * (ay - r), zc + 0.3 * (az - rad[2]) * (_hash01(k, salt + 4) - 0.3))
        else:
            c = (cx + ang * (ax - r), c[1], zc + 0.3 * (az - rad[2]) * (_hash01(k, salt + 4) - 0.3))
        out.append((c, rad))
    out.append(((cx + 0.1 * (ax - r) * (_hash01(9, salt) - 0.5), cy, sz - rad[2]), rad))
    return out


def _deciduous(m, sx, sy, sz, v, spec):
    """Trunk + scaffold limbs + a twig into every clump (Wood), clumps (Foliage), base ring (Ground/Metal)."""
    cx, cy = sx / 2.0, sy / 2.0
    salt = spec["salt"]
    rt, clear = spec["trunk_r"], spec["clear"]
    # ground: grate (iron frame on soil, street) or lawn (mulch ring)
    if v == "grate":
        m.box("Ground", (cx - 56, cy - 56, 0), (cx + 56, cy + 56, 1.5), 0.5)
        for (x0, y0, x1, y1) in ((cx - 60, cy - 60, cx + 60, cy - 52), (cx - 60, cy + 52, cx + 60, cy + 60),
                                 (cx - 60, cy - 52, cx - 52, cy + 52), (cx + 52, cy - 52, cx + 60, cy + 52)):
            m.box("Metal", (x0, y0, 0), (x1, y1, 3), 1.0)
        for k in range(-3, 4):
            if abs(k) <= 1:
                continue                      # the trunk opening
            m.box("Metal", (cx - 52, cy + k * 14 - 2, 0), (cx + 52, cy + k * 14 + 2, 2.5), 0.4)
        for k in (-1, 1):
            m.box("Metal", (cx - 52, cy + k * 26 - 2, 0), (cx - rt - 8, cy + k * 26 + 2, 2.5), 0.4)
            m.box("Metal", (cx + rt + 8, cy + k * 26 - 2, 0), (cx + 52, cy + k * 26 + 2, 2.5), 0.4)
    elif v != "bare_ground":
        m.prism("Ground", "z", ngon(cx, cy, spec.get("mulch", 70), 12), 0, 3, 1.0)
    # trunk with a root flare, then a leader up into the crown
    frustum(m, "Wood", cx, cy, 0, 30, rt + 9, rt, 8, 1.0)
    lean = spec.get("lean", 0.0)
    top = (cx + lean, cy, clear + 0.55 * (sz - clear))
    limb(m, "Wood", (cx, cy, 28), (cx + lean * 0.5, cy, clear), rt, rt * 0.82, 8)
    limb(m, "Wood", (cx + lean * 0.5, cy, clear - 5), top, rt * 0.82, rt * 0.4, 8)
    # scaffold limbs
    K = spec["limbs"]
    segs = []
    for k in range(K):
        phi = 2 * math.pi * (k + 0.35 * _hash01(k, salt + 11)) / K
        zb = clear - 10 + (top[2] - clear) * (k / float(K)) * 0.8
        reach = spec["reach"] * (0.8 + 0.2 * _hash01(k, salt + 12))
        rise = spec["rise"] * (0.8 + 0.4 * _hash01(k, salt + 13))
        p0 = (cx + lean * 0.5, cy, zb)
        p1 = (cx + math.cos(phi) * reach * (sx / 2.0), cy + math.sin(phi) * reach * (sy / 2.0),
              min(sz - 60, zb + rise))
        limb(m, "Wood", p0, p1, rt * 0.55, rt * 0.22, 6)
        segs.append((p0, p1))
    segs.append(((cx + lean * 0.5, cy, clear - 5), top))
    # crown: clumps, each fed by a twig from the nearest point on a scaffold limb (or the leader), taken in
    # the outer half of that limb so the bare crown branches along its limbs instead of from their tips
    clumps = _crown_clumps(sx, sy, sz, spec["zc"], spec["az"], spec["clumps"], spec["rmin"], spec["rmax"],
                           salt, spec.get("flat", 0.8), spec.get("low", -0.45))

    def on_seg(c, seg):
        a, b = seg
        ab = [b[j] - a[j] for j in range(3)]
        t = sum((c[j] - a[j]) * ab[j] for j in range(3)) / max(1e-9, sum(v * v for v in ab))
        t = min(1.0, max(0.45, t))
        q = tuple(a[j] + t * ab[j] for j in range(3))
        return sum((c[j] - q[j]) ** 2 for j in range(3)), q

    for i, (c, rad) in enumerate(clumps):
        hub = min((on_seg(c, sg) for sg in segs), key=lambda dq: dq[0])[1]
        tip = tuple(hub[j] + 0.75 * (c[j] - hub[j]) for j in range(3))
        if sum((tip[j] - hub[j]) ** 2 for j in range(3)) > 400.0:
            limb(m, "Wood", hub, tip, spec["twig"], spec["twig"] * 0.45, 5)
    for c, rad in clumps:
        clump(m, "Foliage", c, rad)


TREE_SPECS = {
    # maple: round crown, clear trunk to ~2.5 m (sidewalk clearance), red-leaning autumn (MI LeafHue)
    "SM_StreetTree_Maple": dict(salt=11, trunk_r=14.0, clear=250.0, zc=560.0, az=320.0, clumps=56,
                                rmin=62.0, rmax=92.0, limbs=6, reach=0.55, rise=200.0, twig=4.0, mulch=70),
    # oak: broad, flatter crown, thick trunk, near-horizontal scaffold limbs
    "SM_StreetTree_Oak": dict(salt=23, trunk_r=24.0, clear=280.0, zc=640.0, az=360.0, clumps=72,
                              rmin=80.0, rmax=125.0, limbs=7, reach=0.6, rise=150.0, twig=5.0, flat=0.72,
                              mulch=90),
    # birch: small oval crown, slim slightly leaning white trunk, small clumps
    "SM_YardTree_Birch": dict(salt=37, trunk_r=8.0, clear=200.0, zc=400.0, az=200.0, clumps=40,
                              rmin=38.0, rmax=58.0, limbs=5, reach=0.5, rise=180.0, twig=2.5, lean=12.0,
                              mulch=50, low=-0.6),
}


def b_street_tree_maple(m, sx, sy, sz, v):
    """Street maple ~8.8 m, 7 m crown. Variants: grate (sidewalk, iron tree grate) / lawn (mulch ring)."""
    _deciduous(m, sx, sy, sz, v or "grate", TREE_SPECS["SM_StreetTree_Maple"])


def b_street_tree_oak(m, sx, sy, sz, v):
    """Street oak ~10 m, broad 10 m crown. Variants: grate / lawn."""
    _deciduous(m, sx, sy, sz, v or "grate", TREE_SPECS["SM_StreetTree_Oak"])


def b_yard_tree_birch(m, sx, sy, sz, v):
    """Yard birch ~6 m: white bark (MI override), small yellow-leaning crown, mulch ring."""
    _deciduous(m, sx, sy, sz, "lawn", TREE_SPECS["SM_YardTree_Birch"])


def b_tree_conifer(m, sx, sy, sz, v):
    """Spruce ~9 m: trunk + seven stacked 8-sided cone tiers (each tier one Foliage part), evergreen."""
    cx, cy = sx / 2.0, sy / 2.0
    m.prism("Ground", "z", ngon(cx, cy, 60, 12), 0, 3, 1.0)                     # needle litter ring
    frustum(m, "Wood", cx, cy, 0, 30, 20, 13, 8, 1.0)
    frustum(m, "Wood", cx, cy, 30, sz - 60, 13, 3, 8, 0.0)
    tiers = 7
    z0, R = 90.0, sx / 2.0
    for k in range(tiers):
        t = k / float(tiers - 1)
        zb = z0 + (sz - 160.0 - z0) * t * 0.92
        h = 260.0 - 90.0 * t
        r0 = R * (1.0 - 0.78 * t)
        ztop = min(sz, zb + h) if k < tiers - 1 else sz
        # tiers alternate a few degrees so their facets don't line up
        if k == 0:
            frustum(m, "Foliage", cx, cy, zb, ztop, r0, 10.0, 8, 0.0)
        else:
            j = 6.0 * (_hash01(k, 53) - 0.5)
            frustum(m, "Foliage", cx + j, cy - j, zb, ztop, r0, 8.0, 8, 0.0)
        # drooping skirt clumps under the lower tiers break the cone outline
        if k < 3:
            for q in range(4):
                a = 2 * math.pi * (q + 0.5 + 0.3 * _hash01(q + 4 * k, 59)) / 4.0
                rr = r0 * 0.55
                cr = 0.3 * r0
                clump(m, "Foliage", (cx + math.cos(a) * rr, cy + math.sin(a) * rr, zb + 25.0),
                      (cr, cr, 22.0))


BUILDERS = {
    "SM_StreetLight_Cobra": b_streetlight_cobra,
    "SM_PostLamp_Acorn": b_postlamp_acorn,
    "SM_UtilityPole": b_utility_pole,
    "SM_PoleTransformer": b_pole_transformer,
    "SM_PowerLine_Span": b_power_span,
    "SM_Hydrant": b_hydrant,
    "SM_TrashCan": b_trash_can,
    "SM_RecycleBin": b_recycle_bin,
    "SM_NewsBox": b_news_box,
    "SM_Payphone": b_payphone,
    "SM_CollectionMailbox": b_collection_mailbox,
    "SM_BusShelter": b_bus_shelter,
    "SM_BusStopSign": b_bus_stop_sign,
    "SM_StreetNameSign": b_street_name_sign,
    "SM_StopSign": b_stop_sign,
    "SM_TrafficSignalMast": b_signal_mast,
    "SM_TrafficCone": b_traffic_cone,
    "SM_Curb": b_curb,
    "SM_SidewalkSlab": b_sidewalk_slab,
    "SM_Manhole": b_manhole,
    "SM_StormDrain": b_storm_drain,
    "SM_Bench": b_bench,
    "SM_Planter": b_planter,
    "SM_BikeRack": b_bike_rack,
    "SM_PicnicTable": b_picnic_table,
    "SM_BasketballHoop": b_basketball_hoop,
    "SM_Fence_ChainLink_1x1": b_chainlink,
    "SM_Car_Sedan80s": b_car_sedan,
    "SM_Car_Wagon80s": b_car_wagon,
    "SM_Car_Pickup80s": b_car_pickup,
    "SM_GarbageBags": b_garbage_bags,
    "SM_LeafPile": b_leaf_pile,
    "SM_KidBike": b_kid_bike,
    "SM_HoseReel": b_hose_reel,
    "SM_StreetTree_Maple": b_street_tree_maple,
    "SM_StreetTree_Oak": b_street_tree_oak,
    "SM_YardTree_Birch": b_yard_tree_birch,
    "SM_Tree_Conifer": b_tree_conifer,
}
