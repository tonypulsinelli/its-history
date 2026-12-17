"""ith_scanned_masters -- the scanned master materials (WLD-06; A game by Apoth/TP).

*** UNTESTED IN UE: written in a cloud container that cannot run Unreal. The
*** node calls mirror the ones proven by Game/Scripts/ith_world_house.py on
*** UE 5.8 (create_material_expression, connect_material_expressions,
*** connect_material_property, the Substrate slab fallback). Read the log.

Replaces the placeholder graphs of M_ITH_Building, M_ITH_Roof and M_ITH_Ground
(M_ITH_Glass and M_ITH_Sign stay placeholder) with graphs that sample the
Megascans surfaces of Data/World/surfaces.json, found or imported by
ith_import_megascans.py. Design and formulas: SourceArt/World/Docs/Materials.md
("Scanned masters (WLD-06)").

Every parameter the placeholder exposed is kept (Wear, BaseColor, LayerIndex,
Survivor, BuildingHeight) plus UVScale and WorldAligned, so the palette
instances, the survivor instances, BP_ITH_House_A, ith_set_wear.py and
AIHBuildingActor::ApplyWear keep working. Each master carries the tag scalar
"Scanned1" and "ScannedSig" (a hash of its texture set): it is rebuilt in place
(instances stay parented) when it is a placeholder, an older or different
scanned build, or ITH_REBUILD_MASTERS=1; a hand-authored master is never touched.
A master whose required roles are missing is not built: the caller keeps the
placeholder for it.

The graph code runs on two backends: UE (MaterialEditingLibrary) and a plan
recorder, so the node plan is unit-tested without Unreal (plan_master()).
"""
from __future__ import annotations

import hashlib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ith_common as C  # noqa: E402
import ith_import_megascans as IM  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:
    unreal = None

SCANNED_TAG = "Scanned1"
SIG_PARAM = "ScannedSig"
GRAPH_VERSION = "g2"   # bump on any graph change so built masters rebuild (g2: per-instance wear)
MPC_PATH = "/Game/ItsHistory/World/Materials/MPC_ITH_World"
# The interface instances, BP and engine rely on. Never rename.
REQUIRED_PARAMS = ("Wear", "BaseColor", "LayerIndex", "Survivor", "BuildingHeight", "UVScale")
SCANNED_MASTERS = {
    # name: (default colour sRGB, base roughness, kind) -- same defaults as ith_world_house.MASTERS
    "M_ITH_Building": ("#EFE4C8", 0.6, "building"),
    "M_ITH_Roof": ("#5D6571", 0.7, "roof"),
    "M_ITH_Ground": ("#86B25C", 0.85, "ground"),
}
BLEACH = "#D9D3C3"       # decay.bleach_target
OLD_WOOD = "#9A9384"     # wood.weathered
DRY_GRASS = "#C4B46C"    # ground.grass_dry
MOSS = "#6E8C48"
GRIME = "#5C4F3D"        # decay.grime
RUST = "#9B5B2F"         # decay.rust
SNOW = "#F3F1EC"         # ground.snow
SHARED_SAMPLER = "SSM_WRAP_WORLD_GROUP_SETTINGS"   # shared samplers: past the 16-sampler limit


def pascal(s):
    return "".join(p[:1].upper() + p[1:] for p in s.split("_") if p)


def log(msg):
    C.log("[scanned] " + msg)


# ---------------------------------------------------------------------------
# Backends
# ---------------------------------------------------------------------------
class PlanNode:
    """A recorded expression (not a number, so _G.link can tell nodes from constants)."""

    def __init__(self, id_, cls, props, meta):
        self.id, self.cls, self.props, self.meta = id_, cls, dict(props), dict(meta or {})

    def __repr__(self):
        return f"<{self.cls}#{self.id}>"


class PlanBackend:
    """Records the node plan (tests, dry runs)."""

    def __init__(self):
        self.nodes, self.links = [], []

    def create(self, cls, props, meta):
        node = PlanNode(len(self.nodes), cls, props, meta)
        self.nodes.append({"id": node.id, "cls": cls, "props": dict(props), "meta": dict(meta or {})})
        return node

    def connect(self, src, out, dst, pin):
        self.links.append((src.id, out, dst.id, pin))
        return True

    # helpers for tests
    def params(self):
        return {n["props"]["parameter_name"] for n in self.nodes if "parameter_name" in n["props"]}

    def reachable(self, outputs):
        """Node ids that feed any of the output pins (what a compiled material would keep)."""
        feeds = {}
        for src, _, dst, _ in self.links:
            feeds.setdefault(dst, []).append(src)
        todo = [(o[0] if isinstance(o, tuple) else o).id for o in outputs.values()]
        seen = set()
        while todo:
            i = todo.pop()
            if i not in seen:
                seen.add(i)
                todo += feeds.get(i, [])
        return seen

    def reachable_params(self, outputs):
        ids = self.reachable(outputs)
        return {n["props"]["parameter_name"] for n in self.nodes if n["id"] in ids and "parameter_name" in n["props"]}

    def reachable_roles(self, outputs):
        ids = self.reachable(outputs)
        return {n["meta"]["role"] for n in self.nodes if n["id"] in ids and "role" in n["meta"]}

    def roles(self):
        return {n["meta"]["role"] for n in self.nodes if "role" in n["meta"]}


def _enum_name(v):
    n = getattr(v, "name", None)
    if isinstance(n, str):
        return n
    m = re.search(r"TC_[A-Z0-9_]+", str(v))
    return m.group(0) if m else str(v)


class UEBackend:
    def __init__(self, mat):
        self.mat, self.mel, self.n = mat, unreal.MaterialEditingLibrary, 0

    def create(self, cls, props, meta):
        self.n += 1
        e = self.mel.create_material_expression(self.mat, getattr(unreal, cls),
                                                -2400 + 240 * (self.n % 10), -1200 + 130 * (self.n // 10))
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
            st = IM.sampler_type_name(_enum_name(t.get_editor_property("compression_settings")),
                                      bool(t.get_editor_property("srgb")), virtual)
            e.set_editor_property("sampler_type", getattr(unreal.MaterialSamplerType, st))
        return e

    def connect(self, src, out, dst, pin):
        return self.mel.connect_material_expressions(src, out, dst, pin)


# ---------------------------------------------------------------------------
# Graph helper (port of ith_world_house._G, backend-agnostic, with texture roles)
# ---------------------------------------------------------------------------
class _G:
    def __init__(self, backend, surfaces, avail):
        self.b, self.surfaces, self.avail = backend, surfaces, avail
        self._uv, self._tex, self.uv_cm, self.uvscale = {}, {}, None, None

    def node(self, cls, _meta=None, **props):
        return self.b.create(cls, props, _meta)

    def link(self, src, dst, pin):
        if isinstance(src, (int, float)) and not isinstance(src, bool):
            src = self.const(src)
        out = ""
        if isinstance(src, tuple):
            src, out = src
        self.b.connect(src, out, dst, pin)

    def const(self, v):
        return self.node("MaterialExpressionConstant", r=float(v))

    def col(self, hexstr):
        r, g, b = C.srgb_hex_to_linear(hexstr)
        return self.node("MaterialExpressionConstant3Vector", constant=(r, g, b, 1.0))

    def vec3(self, x, y, z):
        return self.node("MaterialExpressionConstant3Vector", constant=(float(x), float(y), float(z), 1.0))

    def scalar(self, name, default):
        return self.node("MaterialExpressionScalarParameter", parameter_name=name, default_value=float(default))

    def vector(self, name, hexstr):
        r, g, b = C.srgb_hex_to_linear(hexstr)
        return self.node("MaterialExpressionVectorParameter", parameter_name=name, default_value=(r, g, b, 1.0))

    def _bin(self, cls, a, b, pa="A", pb="B"):
        e = self.node(cls)
        self.link(a, e, pa)
        self.link(b, e, pb)
        return e

    def add(self, a, b): return self._bin("MaterialExpressionAdd", a, b)
    def sub(self, a, b): return self._bin("MaterialExpressionSubtract", a, b)
    def mul(self, a, b): return self._bin("MaterialExpressionMultiply", a, b)
    def div(self, a, b): return self._bin("MaterialExpressionDivide", a, b)
    def max(self, a, b): return self._bin("MaterialExpressionMax", a, b)
    def min(self, a, b): return self._bin("MaterialExpressionMin", a, b)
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
        """A mask that grows with Wear: src above a threshold that slides t_new -> t_old as W goes w0 -> w1."""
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
            log(f"WARNING collection parameter {name}: {ex}")
            return None

    # ---- textures -------------------------------------------------------------
    def uv(self, tile_cm, stretch_v=1.0):
        key = (float(tile_cm), float(stretch_v))
        if key not in self._uv:
            u = self.mul(self.uv_cm, self.div(self.uvscale, float(tile_cm)))
            if stretch_v != 1.0:
                u = self.mul(u, self.node("MaterialExpressionConstant2Vector", r=1.0, g=float(stretch_v)))
            self._uv[key] = u
        return self._uv[key]

    def tile(self, role):
        return float(self.surfaces["roles"][role].get("tile_cm") or 200)

    def has(self, role, mp=None):
        maps = self.avail.get(role)
        return bool(maps) and (mp is None or mp in maps)

    def tex(self, role, mp, tile=None, stretch_v=1.0):
        """Pin of one map of a role, or None if the role has no such map."""
        src = (self.avail.get(role) or {}).get(mp)
        if src is None:
            return None
        tile = tile or self.tile(role)
        ch = src.get("channel")
        key = (src["path"], float(tile), float(stretch_v))
        if key not in self._tex:
            name = f"{pascal(role)}_{mp if ch is None else 'Packed'}"
            if tile != self.tile(role):
                name += "_Macro"
            e = self.node("MaterialExpressionTextureSampleParameter2D", _meta={"role": role, "map": mp},
                          parameter_name=name, texture=src["path"], sampler_source=SHARED_SAMPLER)
            self.link(self.uv(tile, stretch_v), e, "UVs")
            self._tex[key] = e
        e = self._tex[key]
        if mp in ("BaseColor", "Normal"):
            return (e, "RGB")
        return (e, ch.upper() if ch else "R")

    def surface(self, role, colour="#808080", rough=0.7):
        """Lazy bc, n, r, ao, h, cav pins for a role (made on first use), constants where a map is missing."""
        lz = _Lazy()
        lz.makers = {
            "bc": lambda: self.tex(role, "BaseColor") or self.col(colour),
            "n": lambda: self.tex(role, "Normal") or self.vec3(0, 0, 1),
            "r": lambda: self.tex(role, "Roughness") or self.const(rough),
            "ao": lambda: self.tex(role, "AO") or self.const(1.0),
            "h": lambda: self.tex(role, "Height") or self.const(0.5),
            "cav": lambda: self.tex(role, "Cavity") or lz["ao"],
        }
        return lz


class _Lazy(dict):
    makers = {}

    def __missing__(self, k):
        v = self[k] = self.makers[k]()
        return v


# ---------------------------------------------------------------------------
# Graphs
# ---------------------------------------------------------------------------
def _common(g, colour, kind):
    P = {}
    # Wear + PerInstanceCustomData[0] (instanced kit: dressgen bias, Build per-piece wear; 0 otherwise)
    P["W"] = g.sat(g.add(g.scalar("Wear", 0.0), g.node("MaterialExpressionPerInstanceCustomData", data_index=0)))
    P["base"] = g.vector("BaseColor", colour)
    P["layer"] = g.scalar("LayerIndex", 0.0)
    P["tag"] = g.scalar(SCANNED_TAG, 1.0)
    P["height_cm"] = g.scalar("BuildingHeight", 820.0)
    P["survivor"] = g.scalar("Survivor", 0.0)
    g.uvscale = P["uvscale"] = g.scalar("UVScale", 1.0)
    P["aligned"] = g.scalar("WorldAligned", 1.0)
    wpos = P["wpos"] = g.node("MaterialExpressionWorldPosition")
    apos = g.node("MaterialExpressionActorPositionWS")
    relz = g.mask(g.sub(wpos, apos), "b")
    P["hgt"] = g.sat(g.div(relz, P["height_cm"]))
    P["big"] = g.noise(wpos, 0.004)
    P["mid"] = g.noise(wpos, 0.015)
    N = g.node("MaterialExpressionVertexNormalWS")
    nx, ny, nz = g.abs(g.mask(N, "r")), g.abs(g.mask(N, "g")), g.mask(N, "b")
    P["up"] = nz
    # world-aligned planar UVs in cm, matching kitgen's box projection: X faces (U=Y, V=-Z),
    # Y faces (U=X, V=-Z), up/down faces (U=X, V=Y)
    xface = g.sat(g.mul(g.sub(nx, ny), 100.0))
    zface = g.sat(g.mul(g.sub(g.abs(nz), g.max(nx, ny)), 100.0))
    px, py, pz = g.mask(wpos, "r"), g.mask(wpos, "g"), g.mask(wpos, "b")
    U = g.lerp(g.lerp(px, py, xface), px, zface)
    V = g.lerp(g.mul(pz, -1.0), py, zface)
    mesh_cm = g.mul(g.node("MaterialExpressionTextureCoordinate", coordinate_index=0), 100.0)  # kit: 1 UV = 100 cm
    g.uv_cm = g.lerp(mesh_cm, g.append(U, V), P["aligned"])
    vc = g.node("MaterialExpressionVertexColor")
    P["edge"], P["vheight"] = (vc, "R"), (vc, "G")
    # what stays standing (same as the placeholder: walls break away 0.80-0.99, survivors never)
    W = P["W"]
    top = g.sub(g.sub(1.3, g.mul(g.ramp(W, 0.80, 0.95), 0.95)), g.mul(g.ramp(W, 0.95, 0.99), 0.6))
    top = g.add(top, g.mul(g.sub(P["mid"], 0.5), 0.12))
    P["standing"] = g.max(g.sat(g.mul(g.sub(top, P["hgt"]), 40.0)), P["survivor"])
    keep = g.add(g.add(g.add(P["tag"], P["height_cm"]), P["survivor"]), g.add(P["layer"], g.mask(P["base"], "r")))
    P["keep"] = g.mul(keep, 0.0)   # keeps the instance/engine params reachable (0 contribution)
    return P


def _tint(g, c, colour, gain):
    """Scan albedo, desaturated and coloured by the palette (scans average ~0.45 luminance)."""
    return g.mul(g.mul(g.lum(c), colour), gain)


def _blend(g, vals, ws):
    acc = g.mul(vals[0], ws[0])
    for v, w in zip(vals[1:], ws[1:]):
        acc = g.add(acc, g.mul(v, w))
    return acc


def _weather(g, P, out, porous):
    """MPC Wet darkens + glosses, Snow settles on up-faces. Skipped if the MPC is missing."""
    wet = g.mpc("Wet")
    if wet is not None:
        out["base"] = g.lerp(out["base"], g.mul(out["base"], 0.55), g.mul(wet, porous))
        out["rough"] = g.lerp(out["rough"], 0.18, g.mul(wet, 0.75))
    snow = g.mpc("Snow")
    if snow is not None:
        s = g.mul(snow, g.ramp(P["up"], 0.5, 0.8))
        out["base"] = g.lerp(out["base"], g.col(SNOW), s)
        out["rough"] = g.lerp(out["rough"], 0.6, s)
        out["normal"] = g.lerp(out["normal"], g.vec3(0, 0, 1), s)


def _macro(g, P):
    """Large-scale brightness variation from noise + the Dirt scan at 7x its tile: breaks tiling."""
    m = P["big"]
    if g.has("grime_dirt", "BaseColor"):
        d = g.tex("grime_dirt", "BaseColor", tile=g.tile("grime_dirt") * 7.0)
        m = g.add(g.mul(m, 0.6), g.mul(g.sat(g.mul(g.lum(d), 2.5)), 0.4))
    return g.lerp(0.86, 1.08, m)


def graph_building(g, colour, rough):
    P = _common(g, colour, "building")
    W, base, layer = P["W"], P["base"], P["layer"]
    w = [g.sat(g.sub(1.0, g.abs(g.sub(layer, float(i))))) for i in range(6)]  # siding brick stone stucco paint metal
    gain = g.scalar("PaintTintGain", 2.2)
    siding = g.surface("wall_paint_new")
    trim = g.surface("trim_paint")
    plaster = g.surface("wall_plaster_old")
    bn = g.surface("brick_new", "#8E4B37")
    bw = g.surface("brick_worn", "#7D4A3A")
    cn = g.surface("concrete", "#9C9A94")
    cd = g.surface("concrete_damaged", "#8E8B84")
    wood = g.surface("wood_bare", OLD_WOOD, 0.8)
    rust = g.surface("metal_rust", RUST, 0.85)
    # brick: mortar and low bricks turn worn first (low height of the worn scan)
    bt = g.gate(g.one_minus(bw["h"]), W, 0.2, 0.75, 1.1, 0.35, 4.0)
    brick = {k: g.lerp(bn[k], bw[k], bt) for k in ("bc", "n", "r", "ao", "cav")}
    brick["bc"] = g.lerp(brick["bc"], _tint(g, brick["bc"], base, 2.0), g.scalar("BrickTint", 0.25))
    st = g.gate(g.one_minus(cd["h"]), W, 0.4, 0.9, 1.1, 0.3, 4.0)
    stone = {k: g.lerp(cn[k], cd[k], st) for k in ("bc", "n", "r", "ao", "cav")}
    stone["bc"] = g.lerp(stone["bc"], _tint(g, stone["bc"], base, 2.0), 0.5)
    metal = {"bc": base, "n": g.vec3(0, 0, 1), "r": g.const(0.3), "ao": g.const(1.0), "cav": rust["cav"]}
    layers = [{"bc": _tint(g, siding["bc"], base, gain), **{k: siding[k] for k in ("n", "r", "ao", "cav")}},
              brick, stone,
              {"bc": _tint(g, plaster["bc"], base, gain), **{k: plaster[k] for k in ("n", "r", "ao", "cav")}},
              {"bc": _tint(g, trim["bc"], base, gain), **{k: trim[k] for k in ("n", "r", "ao", "cav")}},
              metal]
    L = {k: _blend(g, [ly[k] for ly in layers], w) for k in ("bc", "n", "r", "ao", "cav")}
    painted = g.add(g.add(w[0], w[3]), w[4])
    bc, n, r, cav = L["bc"], L["n"], L["r"], L["cav"]
    # Fade: paint bleaches toward decay.bleach_target
    bleached = g.mul(g.col(BLEACH), g.sat(g.mul(g.lum(bc), 2.0)))
    bc = g.lerp(bc, bleached, g.mul(g.mul(g.ramp(W, 0.05, 0.70), 0.6), painted))
    # Peel: the Flaked Paint Wall's height lifts where it is low as Wear rises
    ph = g.tex("wall_paint_peel", "Height") or g.const(0.5)
    pn = g.tex("wall_paint_peel", "Normal") or g.vec3(0, 0, 1)
    peel_src = g.add(g.mul(g.one_minus(ph), 0.75), g.mul(P["mid"], 0.25))
    peel = g.mul(g.gate(peel_src, W, 0.35, 0.85, 1.05, 0.3, 12.0), painted)
    peel_soft = g.mul(g.gate(peel_src, W, 0.3, 0.85, 0.95, 0.2, 3.0), painted)
    reveal_bc = g.lerp(g.mul(g.mul(g.lum(wood["bc"]), g.col(OLD_WOOD)), 2.2), bw["bc"], w[3])  # stucco shows brick
    bc = g.lerp(bc, reveal_bc, peel)
    n = g.lerp(g.lerp(n, pn, peel_soft), g.lerp(wood["n"], bw["n"], w[3]), peel)
    r = g.lerp(r, g.lerp(wood["r"], bw["r"], w[3]), peel)
    # Edge wear: kit chamfers (vertex colour R) + exposed scan high points (cavity), chipped as Wear rises
    edge_src = g.add(g.add(g.mul(P["edge"], 0.8), g.mul(cav, 0.2)), g.mul(g.one_minus(ph), 0.2))
    edge = g.gate(edge_src, W, 0.05, 0.55, 1.15, 0.55, 8.0)
    bc = g.lerp(bc, g.lerp(g.sat(g.mul(bc, 1.3)), reveal_bc, painted), edge)
    # Rust on the metal layer: cavities and edges first
    rust_src = g.add(g.add(g.mul(g.one_minus(cav), 0.5), g.mul(P["edge"], 0.3)), g.mul(P["mid"], 0.4))
    rusty = g.mul(g.gate(rust_src, W, 0.25, 0.8, 1.1, 0.25, 6.0), w[5])
    bc = g.lerp(bc, rust["bc"], rusty)
    r = g.lerp(r, rust["r"], rusty)
    n = g.lerp(n, rust["n"], rusty)
    metallic = g.mul(w[5], g.one_minus(rusty))
    # Grime: rises from the ground, sits in AO/cavity, runs under the rain-streak mask (leaks)
    dirt = g.surface("grime_dirt", GRIME, 0.9)
    streak = (g.tex("rain_streak_mask", "Opacity", stretch_v=0.5)
              or (g.one_minus(g.lum(g.tex("rain_streak_mask", "BaseColor", stretch_v=0.5)))
                  if g.has("rain_streak_mask", "BaseColor") else None))
    columns = g.ramp(g.noise(g.mul(P["wpos"], g.vec3(1.0, 1.0, 0.05)), 0.02), 0.4, 0.75)   # where leaks start
    if streak is None:  # no scan: the placeholder's stretched-noise streaks
        streak = g.ramp(g.noise(g.mul(P["wpos"], g.vec3(1.0, 1.0, 0.12)), 0.03), 0.45, 0.8)
    leaks = g.mul(g.mul(streak, columns), g.ramp(W, 0.2, 0.9))
    lowband = g.mul(g.one_minus(P["hgt"]), g.one_minus(P["hgt"]))
    grime = g.add(g.mul(g.ramp(W, 0.1, 0.8), g.add(g.mul(lowband, 0.9), g.mul(g.one_minus(cav), 1.2))),
                  g.mul(leaks, 0.9))
    grime = g.sat(g.mul(grime, g.add(0.55, g.mul(dirt["h"], 0.9))))
    bc = g.lerp(bc, g.mul(dirt["bc"], 0.9), g.mul(grime, 0.8))
    r = g.lerp(r, dirt["r"], grime)
    ao = g.mul(L["ao"], g.one_minus(g.mul(grime, 0.25)))
    # Moss: on up-faces from worn, creeping up from the ground (world Z vs BuildingHeight) at derelict+
    moss = g.surface("moss_soil", MOSS, 0.9)
    up_moss = g.mul(g.ramp(P["up"], 0.6, 0.9),
                    g.gate(g.add(g.mul(moss["h"], 0.6), g.mul(g.one_minus(cav), 0.4)), W, 0.35, 0.85, 1.0, 0.35, 5.0))
    creep_src = g.add(g.add(g.mul(g.one_minus(P["hgt"]), 0.9), g.mul(moss["h"], 0.25)), g.mul(g.one_minus(cav), 0.15))
    creep = g.gate(creep_src, W, 0.6, 1.0, 1.35, 0.75, 6.0)
    mossy = g.max(up_moss, creep)
    bc = g.lerp(bc, moss["bc"], mossy)
    n = g.lerp(n, moss["n"], mossy)
    r = g.lerp(r, moss["r"], mossy)
    metallic = g.mul(metallic, g.one_minus(mossy))
    bc = g.mul(g.mul(bc, _macro(g, P)), g.one_minus(g.mul(W, 0.15)))
    out = {"base": bc, "rough": g.add(r, P["keep"]), "normal": n, "ao": ao, "metallic": metallic,
           "mask": P["standing"]}
    _weather(g, P, out, g.add(0.5, g.mul(grime, 0.5)))
    return out


def graph_roof(g, colour, rough):
    P = _common(g, colour, "roof")
    W, base = P["W"], P["base"]
    s = g.surface("roof_shingle", "#7B5B49", rough)
    bc = g.lerp(s["bc"], _tint(g, s["bc"], base, 2.2), g.scalar("RoofTint", 0.6))
    bc = g.lerp(bc, g.mul(g.col(BLEACH), g.sat(g.mul(g.lum(bc), 2.0))), g.mul(g.ramp(W, 0.05, 0.7), 0.4))
    r, n = s["r"], s["n"]
    # mottling: whole shingles darken, chosen by noise and the shingle scan's height
    mott = g.gate(g.add(g.mul(P["mid"], 0.6), g.mul(g.one_minus(s["h"]), 0.4)), W, 0.2, 0.8, 1.0, 0.35, 6.0)
    bc = g.lerp(bc, g.mul(bc, 0.55), g.mul(mott, 0.8))
    grime = g.mul(g.ramp(W, 0.1, 0.8), g.one_minus(s["cav"]))
    if g.has("grime_dirt"):
        dirt = g.surface("grime_dirt", GRIME, 0.9)
        bc = g.lerp(bc, g.mul(dirt["bc"], 0.9), g.mul(grime, 0.8))
        r = g.lerp(r, dirt["r"], grime)
    moss = g.surface("moss_soil", MOSS, 0.9)
    mossy = g.mul(g.ramp(P["up"], 0.3, 0.9),
                  g.gate(g.add(g.mul(moss["h"], 0.5), g.mul(g.one_minus(s["cav"]), 0.5)), W, 0.3, 0.9, 1.0, 0.3, 5.0))
    bc = g.lerp(bc, moss["bc"], mossy)
    n = g.lerp(n, moss["n"], mossy)
    r = g.lerp(r, moss["r"], mossy)
    # missing tiles (ruin): the placeholder's hole rule, edges quantised by the shingle height
    src = g.add(g.add(g.mul(P["big"], 0.45), g.mul(P["mid"], 0.35)), g.mul(g.one_minus(s["h"]), 0.2))
    lifted = g.add(src, g.mul(W, 1.5))
    holes = g.sat(g.mul(g.sub(lifted, 1.6), 12.0))
    bc = g.lerp(bc, g.mul(bc, 0.4), g.sat(g.mul(g.sub(lifted, 1.5), 6.0)))   # dark, rotten ring around holes
    bc = g.mul(g.mul(bc, _macro(g, P)), g.one_minus(g.mul(W, 0.2)))
    out = {"base": bc, "rough": g.add(r, P["keep"]), "normal": n, "ao": s["ao"],
           "mask": g.min(g.one_minus(holes), P["standing"])}
    _weather(g, P, out, 0.8)
    return out


def graph_ground(g, colour, rough):
    P = _common(g, colour, "ground")
    W, layer = P["W"], P["layer"]
    lk = g.surface("lawn_kept", colour, rough)
    lawn = lk
    if g.has("lawn_kept_alt"):
        la = g.surface("lawn_kept_alt", colour, rough)
        t = g.ramp(P["big"], 0.35, 0.65)
        lawn = {k: g.lerp(lk[k], la[k], t) for k in ("bc", "n", "r")}
    bc = g.mul(lawn["bc"], g.lerp(0.85, 1.1, P["mid"]))
    # instances recolour the scan (lawn greens, dead grass, foliage, bark) like the other masters do
    bc = g.lerp(bc, _tint(g, bc, P["base"], 2.0), g.scalar("GroundTint", 0.8))
    n, r = lawn["n"], lawn["r"]
    # kept -> dry -> soil
    dry = g.mul(g.mul(g.lum(bc), g.col(DRY_GRASS)), 2.4)
    bc = g.lerp(bc, dry, g.mul(g.ramp(W, 0.08, 0.45), g.add(0.6, g.mul(P["mid"], 0.4))))
    soil = g.surface("soil", "#7A5C42", 0.9)
    bare = g.gate(g.add(g.mul(P["mid"], 0.6), g.mul(soil["h"], 0.4)), W, 0.3, 0.8, 1.1, 0.35, 6.0)
    bc = g.lerp(bc, soil["bc"], bare)
    n = g.lerp(n, soil["n"], bare)
    r = g.lerp(r, soil["r"], bare)
    if g.has("moss_soil"):
        moss = g.surface("moss_soil", MOSS, 0.9)
        m = g.gate(g.add(g.mul(g.one_minus(P["big"]), 0.6), g.mul(moss["h"], 0.4)), W, 0.6, 1.0, 1.2, 0.6, 5.0)
        bc = g.lerp(bc, moss["bc"], m)
        n = g.lerp(n, moss["n"], m)
        r = g.lerp(r, moss["r"], m)
    # streets (LayerIndex 1) and sidewalks (2) when their scans are in
    if g.has("asphalt"):
        a = g.surface("asphalt", "#4B4E55", 0.8)
        aw = g.surface("asphalt_worn", "#4B4E55", 0.85)
        t = g.gate(g.one_minus(aw["h"]), W, 0.2, 0.8, 1.0, 0.3, 4.0)
        wa = g.sat(g.sub(1.0, g.abs(g.sub(layer, 1.0))))
        bc = g.lerp(bc, g.lerp(a["bc"], aw["bc"], t), wa)
        n = g.lerp(n, g.lerp(a["n"], aw["n"], t), wa)
        r = g.lerp(r, g.lerp(a["r"], aw["r"], t), wa)
    if g.has("sidewalk"):
        sw = g.surface("sidewalk", "#CBC5B6", 0.8)
        ws = g.sat(g.sub(1.0, g.abs(g.sub(layer, 2.0))))
        bc = g.lerp(bc, sw["bc"], ws)
        n = g.lerp(n, sw["n"], ws)
        r = g.lerp(r, sw["r"], ws)
    bc = g.mul(bc, _macro(g, P))
    out = {"base": bc, "rough": g.add(r, P["keep"]), "normal": n, "ao": lk["ao"]}
    _weather(g, P, out, 0.7)
    return out


GRAPHS = {"building": graph_building, "roof": graph_roof, "ground": graph_ground}


def plan_master(name, avail, surfaces=None):
    """Node plan of one scanned master without Unreal: returns the PlanBackend (nodes, links, params(), roles())."""
    surfaces = surfaces or IM.load_surfaces()
    colour, rough, kind = SCANNED_MASTERS[name]
    b = PlanBackend()
    g = _G(b, surfaces, avail)
    out = GRAPHS[kind](g, colour, rough)
    b.outputs = out
    return b


def missing_required(name, avail, surfaces):
    return [r for r in surfaces["masters"][name]["required"] if not avail.get(r)]


def signature(name, avail, surfaces):
    """Small integer (exact in a float32) from the master's texture set and this tag."""
    spec = surfaces["masters"][name]
    items = [SCANNED_TAG, GRAPH_VERSION]
    for r in spec["required"] + spec["optional"]:
        for mp, src in sorted((avail.get(r) or {}).items()):
            items.append(f"{r}:{mp}:{src['path']}:{src.get('channel')}")
    return int(hashlib.sha1("|".join(items).encode()).hexdigest(), 16) % 1000003


# ---------------------------------------------------------------------------
# Editor
# ---------------------------------------------------------------------------
def _param_names(mat):
    mel = unreal.MaterialEditingLibrary
    vec = {str(n) for n in (mel.get_vector_parameter_names(mat) or [])}
    sca = {str(n) for n in (mel.get_scalar_parameter_names(mat) or [])}
    return vec, sca


def _ok(mat):
    vec, sca = _param_names(mat)
    return "BaseColor" in vec and "Wear" in sca and SCANNED_TAG in sca


def _pin(v):
    """(expression, output name) for a graph value: a bare expression or an (expression, "R"/"RGB") tuple."""
    if isinstance(v, tuple):
        return v[0], v[1]
    return v, ""


def _prop_link(v, prop):
    e, o = _pin(v)
    return unreal.MaterialEditingLibrary.connect_material_property(e, o, prop)


def _expr_link(v, dst, pin):
    e, o = _pin(v)
    return unreal.MaterialEditingLibrary.connect_material_expressions(e, o, dst, pin)


def _wire_legacy(out):
    MP = unreal.MaterialProperty
    ok = [_prop_link(out["base"], MP.MP_BASE_COLOR),
          _prop_link(out["rough"], MP.MP_ROUGHNESS),
          _prop_link(out["normal"], MP.MP_NORMAL),
          _prop_link(out["ao"], MP.MP_AMBIENT_OCCLUSION)]
    if "metallic" in out:
        ok.append(_prop_link(out["metallic"], MP.MP_METALLIC))
    if "mask" in out:
        ok.append(_prop_link(out["mask"], MP.MP_OPACITY_MASK))
    return ok


def _wire_substrate(g, mat, out):
    """Substrate projects read the Front Material pin: albedo/F0 from metallic, normal, roughness."""
    mel = unreal.MaterialEditingLibrary
    slab = mel.create_material_expression(mat, unreal.MaterialExpressionSubstrateSlabBSDF, 200, 0)
    albedo, f0 = out["base"], None
    if "metallic" in out:
        albedo = g.mul(out["base"], g.one_minus(out["metallic"]))
        f0 = g.lerp(g.vec3(0.04, 0.04, 0.04), out["base"], out["metallic"])
    ok = [_expr_link(albedo, slab, "Diffuse Albedo"),
          _expr_link(out["rough"], slab, "Roughness"),
          _expr_link(out["normal"], slab, "Normal")]
    if f0 is not None:
        ok.append(_expr_link(f0, slab, "F0"))
    ok.append(_prop_link(slab, unreal.MaterialProperty.MP_FRONT_MATERIAL))
    if "mask" in out:
        ok.append(_prop_link(out["mask"], unreal.MaterialProperty.MP_OPACITY_MASK))
    return ok


def build_master(name, avail, surfaces):
    """Build (or keep) one scanned master. Returns True if the master is scanned after the call."""
    miss = missing_required(name, avail, surfaces)
    if miss:
        log(f"{name}: required surfaces missing {miss}: placeholder master kept")
        return False
    colour, rough, kind = SCANNED_MASTERS[name]
    sig = signature(name, avail, surfaces)
    path = C.master_path(name)
    mat = C.load_asset_or_none(path)
    mel = unreal.MaterialEditingLibrary
    if mat is not None:
        vec, sca = _param_names(mat)
        ours = any(n.startswith(("Placeholder", "Scanned")) for n in sca) or not (vec | sca)
        if not ours and os.environ.get("ITH_REBUILD_MASTERS") != "1":
            log(f"{name} looks hand-authored (params {sorted(vec | sca)}): kept")
            return False
        if _ok(mat) and os.environ.get("ITH_REBUILD_MASTERS") != "1":
            try:
                cur = mel.get_material_default_scalar_parameter_value(mat, SIG_PARAM)
            except Exception:  # noqa: BLE001
                cur = None
            if cur is not None and int(round(cur)) == sig:
                log(f"{name} is current ({SCANNED_TAG}, sig {sig}), kept")
                return True
        mel.delete_all_material_expressions(mat)   # keep the asset so instances stay parented
    else:
        C.ensure_directory(C.MASTERS_PATH)
        mat = C.asset_tools().create_asset(name, C.MASTERS_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if kind != "ground":
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("two_sided", True)
    g = _G(UEBackend(mat), surfaces, avail)
    out = GRAPHS[kind](g, colour, rough)
    out["rough"] = g.add(out["rough"], g.mul(g.scalar(SIG_PARAM, float(sig)), 0.0))
    wired = _wire_legacy(out)
    mel.recompile_material(mat)
    log(f"{name}: legacy pins {wired}")
    if not _ok(mat) and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        wired = _wire_substrate(g, mat, out)
        mel.recompile_material(mat)
        log(f"{name}: Substrate slab {wired}")
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    if not _ok(mat):
        log(f"WARNING {name}: scanned graph does not expose BaseColor/Wear; placeholder will be rebuilt")
        return False
    used = sorted({r for r in surfaces["masters"][name]["required"] + surfaces["masters"][name]["optional"] if avail.get(r)})
    log(f"made scanned master {name} ({kind}, sig {sig}) from {used}; params {_param_names(mat)}")
    return True


def build_all(avail=None):
    """Import/find the surfaces (unless given) and build every scanned master that can be. Returns names built."""
    surfaces = IM.load_surfaces()
    if avail is None:
        avail = IM.run()
    done = set()
    LAST_FAILED.clear()
    for name in SCANNED_MASTERS:
        try:
            if build_master(name, avail, surfaces):
                done.add(name)
        except Exception as ex:  # noqa: BLE001
            # its graph may be half rebuilt: callers must rebuild the placeholder, not trust old params
            LAST_FAILED.add(name)
            log(f"WARNING {name}: scanned build failed ({ex}); placeholder will be used")
    return done


LAST_FAILED = set()   # masters whose scanned build threw during the last build_all()


if __name__ == "__main__":
    if unreal is None:
        s = IM.load_surfaces()
        fake = {r: {m: {"path": f"/Game/Test/{r}/{m}", "channel": None} for m in spec["maps"]}
                for r, spec in s["roles"].items()}
        for m in SCANNED_MASTERS:
            p = plan_master(m, fake, s)
            print(m, len(p.nodes), "nodes", sorted(p.roles()))
    else:
        build_all()
