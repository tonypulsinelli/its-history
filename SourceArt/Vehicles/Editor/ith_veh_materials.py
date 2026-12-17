"""ith_veh_materials -- the vehicle wear material (VEH-04; It's History, a game by Apoth/TP).

*** UNTESTED IN UE: written in a cloud container that cannot run Unreal. The node
*** calls mirror the ones World art proved on UE 5.8 (Game/Scripts/ith_world_house.py,
*** SourceArt/World/Editor/ith_scanned_masters.py): create_material_expression,
*** connect_material_expressions, connect_material_property, the Substrate slab
*** fallback, PerInstanceCustomData, CollectionParameter, shared texture samplers.
*** Unproven here: MaterialExpressionObjectPositionWS (height above the car's pivot)
*** and MaterialExpressionTransform (front vs rear lamps); both fall back if they fail.

Run: the PC runner's run_script step on Game/Scripts/ith_veh_materials.py, or the
Output Log: py "<repo>/Game/Scripts/ith_veh_materials.py". Prints, last:
    ITH_VEH_MATERIALS=<assets made or updated>

Makes, in /Game/ItsHistory/Vehicles/Materials:
  M_ITH_Vehicle            opaque master, used with instanced static meshes (and Nanite)
  MI_ITH_Vehicle_Body      Part 0: paint from custom data [1..3]
  MI_ITH_Vehicle_Trim      Part 1: chrome / bumpers / grille
  MI_ITH_Vehicle_Glass     Part 2: windows (opaque dark glass that dirties with wear)
  MI_ITH_Vehicle_Tyre      Part 3: rubber
  MI_ITH_Vehicle_Lights    Part 4: lamp lenses, glow from [5] headlights and [6] braking

Per-instance custom data (UIHVehiclesSubsystem, unchanged): [0] Wear 0..1 (World's
rule W = saturate(Wear + PerInstanceCustomData[0])), [1..3] paint linear, [4] dirt,
[5] headlights, [6] braking, [7] on blocks (not read: an opaque material cannot hide
the wheels; that needs a mesh swap).

Wear looks (Data/World/wear_stages.json, SourceArt/Vehicles/Docs/Sourcing.md) blend
smoothly with W; no random numbers, only Wear, Dirt and UV-space noise, so a car
looks the same every load. Textures are sampled on UV0 (kit meshes: 1 UV = 100 cm),
never world-aligned, so they don't swim on moving cars.

Megascans: World's textures are only referenced, never copied: roles metal_rust
(RustyCorrugatedMetal), grime_dirt (Dirt) and rain_streak_mask (TileableLeakage)
from Data/World/surfaces.json, found read-only with World's resolver
(ith_import_megascans: project_textures + plan_project + resolve_roles, the same
search as World's masters: /Game/ItsHistory/World/Textures/Megascans/<Slug>/T_ITH_<Slug>_<Map>
and /Game/Fab/Megascans). A missing role falls back to UV-space noise and constants.

Safe to re-run: the master is rebuilt in place (instances stay parented) only when it
carries this script's tag scalar "VehTag" or has no parameters; a hand-authored
M_ITH_Vehicle is kept unless ITH_VEH_REBUILD=1. Instances are created or updated.
"""
from __future__ import annotations

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.environ.get("ITH_REPO_ROOT") or os.path.join(HERE, "..", "..", ".."))
WORLD_EDITOR = os.path.join(REPO, "SourceArt", "World", "Editor")

try:
    import unreal  # type: ignore
except ImportError:  # dry run / tests
    unreal = None

DEST = "/Game/ItsHistory/Vehicles/Materials"
MASTER = "M_ITH_Vehicle"
MPC_PATH = "/Game/ItsHistory/World/Materials/MPC_ITH_World"
TAG = "VehTag"
GRAPH_VERSION = 1.0            # stored as the default of TAG; bump on any graph change
SHARED_SAMPLER = "SSM_WRAP_WORLD_GROUP_SETTINGS"
PARTS = ("Body", "Trim", "Glass", "Tyre", "Lights")   # Part scalar = index
REQUIRED_PARAMS = ("Wear", "Part", TAG)

# Megascans roles (Data/World/surfaces.json) -> vehicle tile in cm of UV0*100.
ROLES = {"metal_rust": 120.0, "grime_dirt": 160.0, "rain_streak_mask": 200.0}

# Look colours (sRGB hex); Echo amber is never a paint.
BLEACH = "#D9D3C3"     # World's decay.bleach_target
DULL = "#8C8A84"       # derelict flat grey
PRIMER = "#9A968C"     # stone chips
RUST = "#7E4526"
GRIME = "#5C4F3D"      # World's decay.grime
SNOW = "#F3F1EC"       # World's ground.snow
CHROME = "#B8BCC2"
GLASS = "#1B2228"
RUBBER = "#151515"
RUBBER_OLD = "#3A3836"
TAIL = "#C0281E"
HEAD = "#FFF1D6"

# Instance presets: Part plus a few look scalars per part.
INSTANCES = {
    "MI_ITH_Vehicle_Body": {"Part": 0.0},
    "MI_ITH_Vehicle_Trim": {"Part": 1.0},
    "MI_ITH_Vehicle_Glass": {"Part": 2.0},
    "MI_ITH_Vehicle_Tyre": {"Part": 3.0},
    "MI_ITH_Vehicle_Lights": {"Part": 4.0},
}

REPORT = []


def log(msg):
    REPORT.append(msg)
    if unreal is not None:
        unreal.log("[ITH VEH] " + msg)
    else:
        print("[ITH VEH] " + msg)


def srgb_to_linear(hexstr):
    h = hexstr.lstrip("#")
    out = []
    for i in range(3):
        c = int(h[2 * i:2 * i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return tuple(out)


# ---------------------------------------------------------------------------
# Backends (same shape as World's ith_scanned_masters: UE or a plan recorder)
# ---------------------------------------------------------------------------
class PlanNode:
    def __init__(self, id_, cls, props):
        self.id, self.cls, self.props = id_, cls, dict(props)

    def __repr__(self):
        return f"<{self.cls}#{self.id}>"


class PlanBackend:
    """Records the node plan (dry run outside Unreal)."""

    def __init__(self):
        self.nodes, self.links = [], []

    def create(self, cls, props):
        n = PlanNode(len(self.nodes), cls, props)
        self.nodes.append(n)
        return n

    def connect(self, src, out, dst, pin):
        assert isinstance(src, PlanNode) and isinstance(dst, PlanNode), (src, dst)
        self.links.append((src.id, out, dst.id, pin))
        return True

    def params(self):
        return sorted(n.props["parameter_name"] for n in self.nodes if "parameter_name" in n.props)


def _enum_name(v):
    n = getattr(v, "name", None)
    if isinstance(n, str):
        return n
    m = re.search(r"TC_[A-Z0-9_]+", str(v))
    return m.group(0) if m else str(v)


def _sampler_type_name(compression, srgb, virtual=False):
    """Same rule as World's ith_import_megascans.sampler_type_name (a mismatch fails to compile)."""
    c = (compression or "TC_DEFAULT").split(".")[-1].upper()
    if c == "TC_NORMALMAP":
        t = "NORMAL"
    elif c in ("TC_GRAYSCALE", "TC_ALPHA", "TC_SINGLEFLOAT", "TC_HALFFLOAT"):
        t = "GRAYSCALE" if (srgb and c in ("TC_GRAYSCALE", "TC_ALPHA")) else "LINEAR_GRAYSCALE"
    elif c == "TC_MASKS":
        t = "MASKS"
    else:
        t = "COLOR" if srgb else "LINEAR_COLOR"
    return ("SAMPLERTYPE_VIRTUAL_" if virtual else "SAMPLERTYPE_") + t


class UEBackend:
    def __init__(self, mat):
        self.mat, self.mel, self.n = mat, unreal.MaterialEditingLibrary, 0

    def create(self, cls, props):
        self.n += 1
        e = self.mel.create_material_expression(self.mat, getattr(unreal, cls),
                                                -2600 + 240 * (self.n % 11), -1400 + 130 * (self.n // 11))
        if e is None:
            raise RuntimeError(f"could not create {cls}")
        props = dict(props)
        tex_path = props.pop("texture", None)
        coll = props.pop("collection", None)
        if coll is not None:
            asset = unreal.EditorAssetLibrary.load_asset(coll)
            if asset is None:
                raise RuntimeError(f"{coll} missing")
            e.set_editor_property("collection", asset)
        for k, v in props.items():
            if isinstance(v, tuple):
                v = unreal.LinearColor(*v)
            elif k == "sampler_source":
                v = getattr(unreal.SamplerSourceMode, v)
            elif k == "transform_source_type":
                v = getattr(unreal.MaterialVectorCoordTransformSource, v)
            elif k == "transform_type":
                v = getattr(unreal.MaterialVectorCoordTransform, v)
            e.set_editor_property(k, v)
        if tex_path:
            t = unreal.EditorAssetLibrary.load_asset(tex_path)
            if t is None:
                raise RuntimeError(f"texture {tex_path} missing")
            e.set_editor_property("texture", t)
            try:
                virtual = bool(t.get_editor_property("virtual_texture_streaming"))
            except Exception:  # noqa: BLE001
                virtual = False
            st = _sampler_type_name(_enum_name(t.get_editor_property("compression_settings")),
                                    bool(t.get_editor_property("srgb")), virtual)
            e.set_editor_property("sampler_type", getattr(unreal.MaterialSamplerType, st))
        return e

    def connect(self, src, out, dst, pin):
        return self.mel.connect_material_expressions(src, out, dst, pin)


# ---------------------------------------------------------------------------
# Graph helper
# ---------------------------------------------------------------------------
class G:
    def __init__(self, backend, avail):
        self.b, self.avail = backend, avail or {}
        self._tex, self._uv = {}, {}
        self.uv_cm = None

    def node(self, cls, **props):
        return self.b.create(cls, props)

    def link(self, src, dst, pin):
        if isinstance(src, (int, float)) and not isinstance(src, bool):
            src = self.const(src)
        out = ""
        if isinstance(src, tuple):
            src, out = src
        return self.b.connect(src, out, dst, pin)

    def const(self, v):
        return self.node("MaterialExpressionConstant", r=float(v))

    def col(self, hexstr):
        r, g, b = srgb_to_linear(hexstr)
        return self.node("MaterialExpressionConstant3Vector", constant=(r, g, b, 1.0))

    def vec3(self, x, y, z):
        return self.node("MaterialExpressionConstant3Vector", constant=(float(x), float(y), float(z), 1.0))

    def scalar(self, name, default):
        return self.node("MaterialExpressionScalarParameter", parameter_name=name, default_value=float(default))

    def vector(self, name, hexstr):
        r, g, b = srgb_to_linear(hexstr)
        return self.node("MaterialExpressionVectorParameter", parameter_name=name, default_value=(r, g, b, 1.0))

    def custom(self, index):
        return self.node("MaterialExpressionPerInstanceCustomData", data_index=int(index))

    def _bin(self, cls, a, b):
        e = self.node(cls)
        self.link(a, e, "A")
        self.link(b, e, "B")
        return e

    def add(self, a, b): return self._bin("MaterialExpressionAdd", a, b)
    def sub(self, a, b): return self._bin("MaterialExpressionSubtract", a, b)
    def mul(self, a, b): return self._bin("MaterialExpressionMultiply", a, b)
    def div(self, a, b): return self._bin("MaterialExpressionDivide", a, b)
    def max(self, a, b): return self._bin("MaterialExpressionMax", a, b)
    def dot(self, a, b): return self._bin("MaterialExpressionDotProduct", a, b)
    def append(self, a, b): return self._bin("MaterialExpressionAppendVector", a, b)

    def lerp(self, a, b, t):
        e = self.node("MaterialExpressionLinearInterpolate")
        self.link(a, e, "A")
        self.link(b, e, "B")
        self.link(t, e, "Alpha")
        return e

    def _un(self, cls, x):
        e = self.node(cls)
        self.link(x, e, "")
        return e

    def sat(self, x): return self._un("MaterialExpressionSaturate", x)
    def one_minus(self, x): return self._un("MaterialExpressionOneMinus", x)
    def abs(self, x): return self._un("MaterialExpressionAbs", x)

    def ramp(self, x, lo, hi):
        """saturate((x - lo) / (hi - lo))."""
        return self.sat(self.mul(self.sub(x, float(lo)), 1.0 / (hi - lo)))

    def gate(self, src, W, w0, w1, t_new, t_old, sharp):
        """A mask that grows with Wear: src above a threshold sliding t_new -> t_old as W goes w0 -> w1."""
        thr = self.lerp(float(t_new), float(t_old), self.ramp(W, w0, w1))
        return self.sat(self.mul(self.sub(src, thr), float(sharp)))

    def mask(self, x, ch):
        e = self.node("MaterialExpressionComponentMask", r=ch == "r", g=ch == "g", b=ch == "b", a=False)
        self.link(x, e, "")
        return e

    def lum(self, c):
        return self.dot(c, self.vec3(0.2126, 0.7152, 0.0722))

    def noise(self, pos, scale):
        e = self.node("MaterialExpressionNoise", scale=float(scale), output_min=0.0, output_max=1.0, levels=3)
        self.link(pos, e, "Position")
        return e

    def mpc(self, name):
        try:
            return self.node("MaterialExpressionCollectionParameter", collection=MPC_PATH, parameter_name=name)
        except Exception as ex:  # noqa: BLE001
            log(f"WARNING MPC_ITH_World.{name} unavailable ({ex}); weather term skipped")
            return None

    def weights(self, sel, n):
        """Soft one-hot of a scalar selector: w_i = saturate(1 - |sel - i|) (World's LayerIndex rule)."""
        return [self.sat(self.sub(1.0, self.abs(self.sub(sel, float(i))))) for i in range(n)]

    # ---- textures on UV0 ------------------------------------------------------
    def uv(self, tile_cm):
        key = float(tile_cm)
        if key not in self._uv:
            self._uv[key] = self.mul(self.uv_cm, 1.0 / key)
        return self._uv[key]

    def has(self, role, mp=None):
        maps = self.avail.get(role)
        return bool(maps) and (mp is None or mp in maps)

    def tex(self, role, mp):
        """Pin of one map of a role, or None if World's project lacks it."""
        src = (self.avail.get(role) or {}).get(mp)
        if src is None:
            return None
        ch = src.get("channel")
        key = src["path"]
        if key not in self._tex:
            name = "Veh_" + "".join(p.capitalize() for p in role.split("_")) + "_" + (mp if ch is None else "Packed")
            e = self.node("MaterialExpressionTextureSampleParameter2D", parameter_name=name,
                          texture=src["path"], sampler_source=SHARED_SAMPLER)
            self.link(self.uv(ROLES[role]), e, "UVs")
            self._tex[key] = e
        e = self._tex[key]
        if mp in ("BaseColor", "Normal"):
            return (e, "RGB")
        return (e, ch.upper() if ch else "R")


# ---------------------------------------------------------------------------
# The graph
# ---------------------------------------------------------------------------
def _try(fn, fallback, what):
    try:
        return fn()
    except Exception as ex:  # noqa: BLE001
        log(f"WARNING {what} unavailable ({ex}); using a fallback")
        return fallback()


def graph(g):
    """Builds M_ITH_Vehicle's nodes; returns the output pins."""
    # ---- inputs ---------------------------------------------------------------
    W = g.sat(g.add(g.scalar("Wear", 0.0), g.custom(0)))          # World's slot rule
    paint_cd = g.append(g.append(g.custom(1), g.custom(2)), g.custom(3))
    # no custom data (a plain mesh, the material editor preview): the BodyColor parameter
    has_paint = g.sat(g.mul(g.dot(paint_cd, g.vec3(1, 1, 1)), 1000.0))
    paint = g.lerp(g.vector("BodyColor", "#8A2A22"), paint_cd, has_paint)
    dirt = g.sat(g.add(g.custom(4), g.scalar("Dirt", 0.0)))
    head = g.custom(5)
    brake = g.custom(6)
    part = g.scalar("Part", 0.0)
    wB, wT, wG, wY, wL = g.weights(part, len(PARTS))
    tag = g.scalar(TAG, GRAPH_VERSION)

    uv0 = g.node("MaterialExpressionTextureCoordinate", coordinate_index=0)
    g.uv_cm = g.mul(uv0, g.mul(g.scalar("UVScale", 1.0), 100.0))     # kit: 1 UV = 100 cm
    npos = g.append(g.uv_cm, 0.0)                                     # noise in UV space: moves with the car
    big = g.noise(npos, 0.012)
    mid = g.noise(npos, 0.04)
    fine = g.noise(npos, 0.25)

    N = g.node("MaterialExpressionVertexNormalWS")
    nz = g.mask(N, "b")
    up = g.ramp(nz, 0.3, 0.9)
    down = g.sat(g.mul(nz, -1.0))

    # height above the mesh pivot (kit cars pivot on the ground; the placeholder cube at its centre)
    def _relz():
        wpos = g.node("MaterialExpressionWorldPosition")
        opos = g.node("MaterialExpressionObjectPositionWS")
        return g.mask(g.sub(wpos, opos), "b")
    relz = _try(_relz, lambda: g.const(40.0), "ObjectPositionWS")
    low = g.one_minus(g.ramp(g.add(relz, g.scalar("PivotHeightCm", 0.0)), 8.0, 75.0))

    # ---- Megascans (or fallbacks) ---------------------------------------------
    rust_bc = g.tex("metal_rust", "BaseColor") or g.mul(g.col(RUST), g.lerp(0.7, 1.2, fine))
    rust_n = g.tex("metal_rust", "Normal") or g.vec3(0, 0, 1)
    rust_r = g.tex("metal_rust", "Roughness") or g.const(0.85)
    rust_var = g.sat(g.mul(g.lum(rust_bc), 3.0)) if g.has("metal_rust", "BaseColor") else fine
    dirt_bc = g.tex("grime_dirt", "BaseColor") or g.col(GRIME)
    dirt_r = g.tex("grime_dirt", "Roughness") or g.const(0.9)
    dirt_h = g.tex("grime_dirt", "Height") or mid
    streak = g.tex("rain_streak_mask", "Opacity")
    if streak is None and g.has("rain_streak_mask", "BaseColor"):
        streak = g.one_minus(g.lum(g.tex("rain_streak_mask", "BaseColor")))
    if streak is None:
        streak = g.ramp(g.noise(g.mul(npos, g.vec3(1.0, 0.08, 1.0)), 0.05), 0.45, 0.8)   # stretched along V (down)

    # rust grows from sills and wheel arches (low), cavities of the scan and noise
    rust_src = g.add(g.add(g.mul(rust_var, 0.3), g.mul(mid, 0.35)), g.add(g.mul(low, 0.35), g.mul(big, 0.15)))

    # ---- Body (paint) ---------------------------------------------------------
    lum_p = g.lum(paint)
    grey = g.mul(g.vec3(1, 1, 1), lum_p)
    bleached = g.lerp(g.mul(grey, 1.25), g.col(BLEACH), 0.35)
    fade = g.mul(g.ramp(W, 0.12, 0.85), g.add(0.55, g.mul(up, 0.45)))       # sun side fades first
    body = g.lerp(paint, bleached, g.mul(fade, 0.85))
    body = g.lerp(body, g.mul(g.col(DULL), g.add(0.6, g.mul(lum_p, 0.8))), g.mul(g.ramp(W, 0.6, 0.9), 0.55))
    chips = g.gate(fine, W, 0.2, 0.7, 1.02, 0.72, 12.0)                       # stone chips, primer shows
    body = g.lerp(body, g.col(PRIMER), chips)
    body_r = g.add(g.lerp(0.14, 0.72, g.ramp(W, 0.03, 0.75)), g.mul(chips, 0.2))
    rust_b = g.gate(rust_src, W, 0.38, 0.92, 1.2, 0.3, 6.0)                  # shabby on
    body = g.lerp(body, rust_bc, rust_b)
    body_r = g.lerp(body_r, rust_r, rust_b)
    body_n = g.lerp(g.vec3(0, 0, 1), rust_n, rust_b)

    # ---- Trim (chrome, bumpers) -----------------------------------------------
    trim_c = g.vector("TrimColor", CHROME)
    trim = g.lerp(trim_c, g.mul(trim_c, 0.6), g.ramp(W, 0.2, 0.8))            # pitting dulls it
    rust_t = g.gate(rust_src, W, 0.25, 0.85, 1.15, 0.2, 6.0)                  # chrome rusts first
    trim = g.lerp(trim, rust_bc, rust_t)
    trim_r = g.lerp(g.lerp(0.18, 0.55, g.ramp(W, 0.05, 0.8)), rust_r, rust_t)
    trim_m = g.mul(g.scalar("TrimMetallic", 1.0), g.one_minus(rust_t))
    trim_n = g.lerp(g.vec3(0, 0, 1), rust_n, rust_t)

    # ---- Glass ----------------------------------------------------------------
    film = g.sat(g.add(g.mul(g.ramp(W, 0.05, 0.9), 0.75), g.mul(dirt, 0.5)))
    film = g.mul(film, g.add(0.6, g.mul(dirt_h, 0.6)))
    glass = g.lerp(g.col(GLASS), g.mul(dirt_bc, 0.55), g.mul(film, 0.85))
    glass_r = g.lerp(0.04, 0.7, film)

    # ---- Tyre -----------------------------------------------------------------
    tyre = g.lerp(g.col(RUBBER), g.col(RUBBER_OLD), g.ramp(W, 0.1, 0.9))
    tyre_r = g.lerp(0.72, 0.93, g.ramp(W, 0.0, 0.8))

    # ---- Lights ---------------------------------------------------------------
    tail_c = g.vector("TailColor", TAIL)
    head_c = g.vector("HeadColor", HEAD)
    cloudy = g.ramp(W, 0.15, 0.9)                                             # lenses yellow and cloud
    lamp = g.lerp(g.mul(tail_c, 0.45), g.mul(g.col(BLEACH), 0.35), g.mul(cloudy, 0.6))
    lamp_r = g.lerp(0.08, 0.55, cloudy)
    dim = g.one_minus(g.mul(cloudy, 0.6))
    tail_em = g.mul(tail_c, g.mul(g.add(g.mul(head, g.scalar("TailGlow", 2.0)),
                                        g.mul(brake, g.scalar("BrakeGlow", 12.0))), dim))
    head_em = g.mul(head_c, g.mul(g.mul(head, g.scalar("HeadGlow", 20.0)), dim))

    # front lamps (local normal +X, nose along +X) glow white from [5]; rear ones red
    def _front():
        t = g.node("MaterialExpressionTransform",
                   transform_source_type="TRANSFORMSOURCE_WORLD", transform_type="TRANSFORM_LOCAL")
        if not g.link(N, t, ""):
            raise RuntimeError("could not connect its input")
        return g.sat(g.mul(g.mask(t, "r"), 4.0))
    front = _try(_front, lambda: g.const(0.0), "MaterialExpressionTransform (front lamps)")
    lamp = g.lerp(lamp, g.mul(head_c, 0.5), front)
    lamp_em = g.lerp(tail_em, head_em, front)

    # ---- blend the parts ------------------------------------------------------
    def blend(vals):
        acc = g.mul(vals[0], wB)
        for v, w in zip(vals[1:], (wT, wG, wY, wL)):
            acc = g.add(acc, g.mul(v, w))
        return acc

    base = blend([body, trim, glass, tyre, lamp])
    rough = blend([body_r, trim_r, glass_r, tyre_r, lamp_r])
    normal = g.add(g.add(g.mul(body_n, wB), g.mul(trim_n, wT)),
                   g.mul(g.vec3(0, 0, 1), g.add(g.add(wG, wY), wL)))
    metallic = g.mul(trim_m, wT)
    emissive = g.mul(lamp_em, wL)

    # ---- dirt [4]: grime rises from the ground, sits under sills; streaks with wear ----
    grime = g.add(g.mul(dirt, g.add(g.add(0.25, g.mul(low, 0.9)), g.mul(down, 0.4))),
                  g.mul(g.ramp(W, 0.05, 0.6), g.mul(low, 0.3)))
    grime = g.add(grime, g.mul(g.mul(streak, g.ramp(W, 0.3, 0.9)), g.mul(wB, 0.5)))
    grime = g.sat(g.mul(grime, g.add(0.5, g.mul(dirt_h, 0.9))))
    grime = g.mul(grime, g.one_minus(g.mul(wG, 0.5)))      # glass has its own film above
    base = g.lerp(base, g.mul(dirt_bc, 0.85), g.mul(grime, 0.85))
    rough = g.lerp(rough, dirt_r, grime)
    metallic = g.mul(metallic, g.one_minus(grime))
    base = g.mul(base, g.one_minus(g.mul(W, 0.12)))

    # ---- weather (MPC_ITH_World) ----------------------------------------------
    wet = g.mpc("Wet")
    if wet is not None:
        base = g.lerp(base, g.mul(base, 0.6), g.mul(wet, 0.7))
        rough = g.lerp(rough, 0.08, g.mul(wet, 0.8))
    snow = g.mpc("Snow")
    if snow is not None:
        s = g.mul(snow, g.ramp(nz, 0.55, 0.85))
        base = g.lerp(base, g.col(SNOW), s)
        rough = g.lerp(rough, 0.6, s)
        normal = g.lerp(normal, g.vec3(0, 0, 1), s)
        metallic = g.mul(metallic, g.one_minus(s))

    # keep the tag reachable (0 contribution), like World's masters
    rough = g.add(rough, g.mul(tag, 0.0))
    return {"base": base, "rough": rough, "normal": normal, "metallic": metallic, "emissive": emissive}


# ---------------------------------------------------------------------------
# Megascans lookup (read-only use of World art's resolver)
# ---------------------------------------------------------------------------
def find_textures():
    """{role: {map: {"path", "channel"}}} for ROLES found in the project. Never imports or copies."""
    if WORLD_EDITOR not in sys.path:
        sys.path.append(WORLD_EDITOR)
    try:
        import ith_import_megascans as IM  # World art's; only its read-only helpers are used
        surfaces = IM.load_surfaces()
        found = IM.plan_project(IM.project_textures(surfaces["search_roots"]), surfaces)
        resolved = IM.resolve_roles(surfaces, found)
        avail = {r: resolved[r]["maps"] for r in ROLES if r in resolved}
    except Exception as ex:  # noqa: BLE001
        log(f"WARNING World's Megascans resolver failed ({ex}); probing the documented paths")
        avail = _probe_documented()
    for r in ROLES:
        log(f"Megascans {r}: {sorted(avail[r]) if r in avail else 'missing (noise fallback)'}")
    return avail


def _probe_documented():
    slugs = {"metal_rust": ("RustyCorrugatedMetal", ("BaseColor", "Normal", "Roughness")),
             "grime_dirt": ("Dirt", ("BaseColor", "Roughness", "Height")),
             "rain_streak_mask": ("TileableLeakage", ("Opacity", "BaseColor"))}
    out = {}
    for role, (slug, maps) in slugs.items():
        for mp in maps:
            p = f"/Game/ItsHistory/World/Textures/Megascans/{slug}/T_ITH_{slug}_{mp}"
            if unreal.EditorAssetLibrary.does_asset_exist(p):
                out.setdefault(role, {})[mp] = {"path": p, "channel": None}
    return out


# ---------------------------------------------------------------------------
# Editor
# ---------------------------------------------------------------------------
def _param_names(mat):
    mel = unreal.MaterialEditingLibrary
    vec = {str(n) for n in (mel.get_vector_parameter_names(mat) or [])}
    sca = {str(n) for n in (mel.get_scalar_parameter_names(mat) or [])}
    return vec, sca


def _ok(mat):
    _, sca = _param_names(mat)
    return all(p in sca for p in REQUIRED_PARAMS)


def _pin(v):
    return (v[0], v[1]) if isinstance(v, tuple) else (v, "")


def _prop(v, prop):
    e, o = _pin(v)
    return unreal.MaterialEditingLibrary.connect_material_property(e, o, prop)


def _expr(v, dst, pin):
    e, o = _pin(v)
    return unreal.MaterialEditingLibrary.connect_material_expressions(e, o, dst, pin)


def _wire_legacy(out):
    MP = unreal.MaterialProperty
    return [_prop(out["base"], MP.MP_BASE_COLOR), _prop(out["rough"], MP.MP_ROUGHNESS),
            _prop(out["normal"], MP.MP_NORMAL), _prop(out["metallic"], MP.MP_METALLIC),
            _prop(out["emissive"], MP.MP_EMISSIVE_COLOR)]


def _wire_substrate(g, mat, out):
    """Substrate projects read Front Material (World's proven fallback, plus emissive)."""
    slab = unreal.MaterialEditingLibrary.create_material_expression(mat, unreal.MaterialExpressionSubstrateSlabBSDF, 200, 0)
    albedo = g.mul(out["base"], g.one_minus(out["metallic"]))
    f0 = g.lerp(g.vec3(0.04, 0.04, 0.04), out["base"], out["metallic"])
    ok = [_expr(albedo, slab, "Diffuse Albedo"), _expr(out["rough"], slab, "Roughness"),
          _expr(out["normal"], slab, "Normal"), _expr(f0, slab, "F0"),
          _expr(out["emissive"], slab, "Emissive Color"),
          _prop(slab, unreal.MaterialProperty.MP_FRONT_MATERIAL)]
    return ok


def _fresh_master():
    """M_ITH_Vehicle with an empty graph, or None if a hand-authored one must be kept."""
    path = f"{DEST}/{MASTER}"
    mel = unreal.MaterialEditingLibrary
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.EditorAssetLibrary.load_asset(path)
        if mat is not None:
            vec, sca = _param_names(mat)
            ours = TAG in sca or not (vec | sca)
            if not ours and os.environ.get("ITH_VEH_REBUILD") != "1":
                log(f"{MASTER} looks hand-authored (params {sorted(vec | sca)}): kept; ITH_VEH_REBUILD=1 replaces it")
                return None
            mel.delete_all_material_expressions(mat)   # keep the asset so instances stay parented
            return mat
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(MASTER, DEST, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        raise RuntimeError(f"could not create {path}")
    return mat


def build_master(avail):
    """Returns (material, built). built is False when a hand-authored master was kept."""
    mat = _fresh_master()
    if mat is None:
        return unreal.EditorAssetLibrary.load_asset(f"{DEST}/{MASTER}"), False
    mel = unreal.MaterialEditingLibrary
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", False)
    for prop in ("used_with_instanced_static_meshes", "used_with_nanite"):
        try:
            mat.set_editor_property(prop, True)
        except Exception as ex:  # noqa: BLE001
            log(f"WARNING {MASTER}.{prop}: {ex}")
    g = G(UEBackend(mat), avail)
    out = graph(g)
    wired = _wire_legacy(out)
    mel.recompile_material(mat)
    log(f"{MASTER}: legacy pins {wired}")
    if not _ok(mat) and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        wired = _wire_substrate(g, mat, out)
        mel.recompile_material(mat)
        log(f"{MASTER}: Substrate slab {wired}")
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    vec, sca = _param_names(mat)
    if not _ok(mat):
        log(f"WARNING {MASTER}: {REQUIRED_PARAMS} not all exposed after compile (vectors {sorted(vec)}, scalars {sorted(sca)})")
    else:
        log(f"{MASTER} built ({g.b.n} nodes); params {sorted(vec)} {sorted(sca)}")
    return mat, True


def build_instances(parent):
    mel = unreal.MaterialEditingLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    _, sca = _param_names(parent)
    made = []
    for name, scalars in INSTANCES.items():
        path = f"{DEST}/{name}"
        mi = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        if mi is None:
            mi = tools.create_asset(name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if mi is None:
            log(f"WARNING could not create {name}")
            continue
        mel.set_material_instance_parent(mi, parent)
        for pname, val in sorted(scalars.items()):
            if pname in sca:
                mel.set_material_instance_scalar_parameter_value(mi, pname, float(val))
            else:
                log(f"WARNING {name}: {MASTER} exposes no scalar '{pname}'")
        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
        made.append(name)
    log(f"instances {made}")
    return made


def write_report(count):
    out = os.environ.get("ITH_RUNNER_OUT")
    if not out:
        return
    folder = os.path.join(out, "Vehicles")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "veh_materials.txt"), "w", encoding="utf-8") as f:
        f.write(f"ITH_VEH_MATERIALS={count}\n")
        f.write("\n".join(REPORT) + "\n")


def main():
    del REPORT[:]
    count = 0
    try:
        if not unreal.EditorAssetLibrary.does_directory_exist(DEST):
            unreal.EditorAssetLibrary.make_directory(DEST)
        avail = find_textures()
        mat, built = build_master(avail)
        if built:
            count += 1
        if mat is not None:
            count += len(build_instances(mat))
    except Exception as ex:  # noqa: BLE001 -- always print the result line
        log(f"FAILED: {ex}")
    write_report(count)
    print(f"ITH_VEH_MATERIALS={count}")
    return count


def dry_run():
    """Outside Unreal: build the node plan with and without textures (catches graph bugs)."""
    for label, avail in (("no textures", {}),
                         ("all textures", {r: {m: {"path": f"/Game/T/{r}_{m}", "channel": None}
                                               for m in ("BaseColor", "Normal", "Roughness", "Height", "Opacity")}
                                           for r in ROLES})):
        b = PlanBackend()
        g = G(b, avail)
        out = graph(g)
        print(f"{label}: {len(b.nodes)} nodes, {len(b.links)} links, outputs {sorted(out)}, params {b.params()}")


if __name__ == "__main__":
    if unreal is None:
        dry_run()
    else:
        main()
