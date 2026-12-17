"""ith_world_house -- build the World art house for the Wear proof (A game by Apoth/TP).

Proven on Tony's PC (UE 5.8) through the Unreal runner, runs 4-6 on 16 Dec 2026.
Every change after the last runner pass needs a new run before it counts as proven.

What it does, in order (safe to re-run; it only replaces its own assets):
  1. Makes sure numpy is importable (UE's Python may not ship it; installs it
     into <Project>/Saved/PythonDeps with the engine's own pip if missing).
  2. Generates the placeholder kit meshes from Data/World/kit.json
     (SourceArt/World/Tools/kitgen.py -> SourceArt/World/Generated/Meshes).
  3. Creates placeholder master materials in /Game/ItsHistory/World/Materials/Masters
     (BaseColor, Wear 0..1, LayerIndex, Survivor, BuildingHeight) with a staged
     Wear response, plus MPC_ITH_World. M_ITH_Foliage (WLD-09) is seasonal instead:
     masked two-sided leaves coloured and dropped by MPC_ITH_World.Season. A master is rebuilt in place only when it
     carries an older Placeholder* tag parameter (or ITH_REBUILD_MASTERS=1 is set);
     any other existing master, such as a hand-authored one from
     SourceArt/World/Docs/Materials.md, is never touched.
  3b. WLD-06: when the Megascans of Data/World/surfaces.json are in the project
     (Fab plugin) or in $ITH_MEGASCANS_DIR as zips, imports them
     (Editor/ith_import_megascans.py) and builds scanned M_ITH_Building /
     M_ITH_Roof / M_ITH_Ground (Editor/ith_scanned_masters.py, tag Scanned1)
     instead of their placeholders. ITH_SCANNED=0 skips this. A master whose
     surfaces are missing stays placeholder.
  4. Makes the palette material instances (Editor/ith_make_materials.py) and
     imports the kit into /Game/ItsHistory/World/Kit (Editor/ith_import_kit.py).
  5. Builds BP_ITH_House_A, a subclass of AIHBuildingActor with
     bUsePlaceholder = false, assembled from kit modules inside the 900 x 900
     house lot (pivot at ground centre, front door facing -Y).

Prints, last:  ITH_WORLD_HOUSE_CLASS=/Game/ItsHistory/World/Buildings/BP_ITH_House_A.BP_ITH_House_A_C

Stages without Blueprint graphs: the placeholder masters are Masked and do the
stage changes themselves from Wear: peeling from ~0.4, boarded windows at 0.6,
roof holes from 0.6, upper storeys break away 0.8-0.95, everything but the
survivor parts (plinth, mailbox) is gone at 0.99. Lit windows read MPC_ITH_World.Night.

Run: runner run_script step, or the Output Log: py "<repo>/Game/Scripts/ith_world_house.py"
"""
from __future__ import annotations

import importlib
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
os.environ.setdefault("ITH_REPO_ROOT", REPO)
for p in (os.path.join(REPO, "SourceArt", "World", "Tools"), os.path.join(REPO, "SourceArt", "World", "Editor")):
    if p not in sys.path:
        sys.path.insert(0, p)

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

BUILDINGS_PATH = "/Game/ItsHistory/World/Buildings"
HOUSE_BP = "BP_ITH_House_A"
PARENT_CLASS = "/Script/ItsHistorySim.IHBuildingActor"

# Which palette instance each slot uses on this house (names from ith_make_materials.plan_instances).
HOUSE_MATERIALS = {
    "Wall": "MI_ITH_Wall_Siding_Sage",
    "Trim": "MI_ITH_Trim_Trim_White",
    "Roof": "MI_ITH_Roof_Roof_Shingle",
    "Glass": "MI_ITH_Glass_Glass_Day",
    "Metal": "MI_ITH_Metal_Accent80s_Chrome",
    "Sign": "MI_ITH_Sign_Accent80s_AwningRed",
    "Ground": "MI_ITH_Ground_Ground_Grass",
}
# Per-part overrides of the slot map.
PART_MATERIALS = {
    "Plinth": {"Wall": "MI_ITH_Wall_Masonry_Brick"},
    "Chimney": {"Wall": "MI_ITH_Wall_Masonry_Brick"},
    "Lawn": {"Wall": "MI_ITH_Ground_Ground_Grass"},
}

MASTERS = {
    # name: (default colour sRGB, base roughness, kind)
    "M_ITH_Building": ("#EFE4C8", 0.6, "building"),
    "M_ITH_Roof": ("#5D6571", 0.7, "roof"),
    "M_ITH_Glass": ("#9FC3D6", 0.08, "glass"),
    "M_ITH_Ground": ("#86B25C", 0.85, "ground"),
    "M_ITH_Sign": ("#D8473C", 0.4, "sign"),
    # WLD-09: leaves (masked, two-sided); colour and leaf drop from MPC_ITH_World.Season, never scanned
    "M_ITH_Foliage": ("#5E9A48", 0.8, "foliage"),
}
# Bump when the placeholder graph changes: masters without this parameter are rebuilt in place.
PLACEHOLDER_TAG = "Placeholder6"   # 5: Wear + PerInstanceCustomData[0] (instanced kit, Build #162); 6: window glow custom data 3..7
MPC_PATH = "/Game/ItsHistory/World/Materials/MPC_ITH_World"
MPC_SCALARS = ["Night", "Snow", "Wet", "Season", "Upkeep", "EchoActive"]
# Survivor parts never vanish (Survivor = 1 on their own instances): the thread between lives.
# The chimney sits on the roof here, so it can't survive alone; front steps are inside the porch
# mesh. Both become survivors when the final kit has them as free-standing parts.
SURVIVOR_PARTS = {"Plinth", "Mailbox"}
GRIME = "#5C4F3D"
BLEACH = "#D9D3C3"
OLD_WOOD = "#9A9384"
MOSS = "#6E8C48"
DIRTY_GLASS = "#7C7F6E"
BOARDS = "#A88B62"
LIT_WINDOW = "#FFD58A"
DRY_GRASS = "#C4B46C"
SOIL = "#7A5C42"
# foliage (art_tokens palette.foliage / ground.snow)
SPRING_LEAF = "#9CCB63"
AUTUMN_YELLOW = "#E7C04A"
AUTUMN_ORANGE = "#E0893A"
AUTUMN_RED = "#C4452F"
DEAD_LEAF = "#8A6B45"
WINTER_NEEDLE = "#3E4A3C"
SNOW_WHITE = "#F3F1EC"


# ---------------------------------------------------------------------------
# Layout (pure, unit-tested). Actor space: cm, pivot at ground centre of the
# 900 x 900 lot, front door faces -Y. Module space: X out of the facade, Y along
# it, Z up, pivot bottom-left-back. yaw -90 puts a facade toward -Y.
#   body 600 x 600 at x [-300, 300], y [-200, 400]; porch y [-400, -200];
#   50 cm yard front and back.
# ---------------------------------------------------------------------------
PLINTH = 40
STOREY = 300


def house_layout():
    """List of (part_name, mesh_name, (x, y, z), yaw, (sx, sy, sz))."""
    P = []
    z1, z2 = PLINTH, PLINTH + STOREY
    roof_z = PLINTH + 2 * STOREY
    # lawn: plinth module scaled to the whole lot, sunk so its top sits at +2 cm
    P.append(("Lawn", "SM_Plinth_1x1", (-450, -450, -38), 0, (3, 3, 1)))
    # foundation under the body (two rows of two)
    for i, px in enumerate((-300, 0)):
        for j, py in enumerate((100, 400)):
            P.append((f"Plinth_{i}{j}", "SM_Plinth_1x1", (px, py, 0), -90, (1, 1, 1)))
    # front facade (faces -Y), outer face at y = -200, left to right along +X
    front = [["SM_Wall_Window_1x1", "SM_Wall_Door_1x1"], ["SM_Wall_Window_1x1", "SM_Wall_Window_1x1"]]
    for s, row in enumerate(front):
        for c, mesh in enumerate(row):
            P.append((f"Front_{s}{c}", mesh, (-300 + 300 * c, -180, (z1, z2)[s]), -90, (1, 1, 1)))
    # back facade (faces +Y), outer face at y = 400; module +Y runs toward -X
    for s, z in enumerate((z1, z2)):
        for c, px in enumerate((300, 0)):
            mesh = "SM_Wall_Window_1x1" if (s, c) != (0, 1) else "SM_Wall_Door_1x1"
            P.append((f"Back_{s}{c}", mesh, (px, 380, z), 90, (1, 1, 1)))
    # left side (faces -X), outer face at x = -300; module +Y runs toward -Y
    for s, z in enumerate((z1, z2)):
        for c, py in enumerate((100, 400)):
            P.append((f"Left_{s}{c}", "SM_Wall_Window_1x1" if c == 1 else "SM_Wall_Solid_1x1", (-280, py, z), 180, (1, 1, 1)))
    # right side (faces +X), outer face at x = 300; module +Y runs toward +Y
    for s, z in enumerate((z1, z2)):
        for c, py in enumerate((-200, 100)):
            P.append((f"Right_{s}{c}", "SM_Wall_Window_1x1" if c == 0 else "SM_Wall_Solid_1x1", (280, py, z), 0, (1, 1, 1)))
    # gable roof: two sections along X, stretched over the 600 cm depth (kit gap: no slope module yet)
    for c, px in enumerate((-300, 0)):
        P.append((f"Roof_{c}", "SM_Roof_Gable_1x1", (px, 400, roof_z), -90, (2, 1, 1)))
    P.append(("GableEnd_L", "SM_Roof_GableEnd_1x1", (-280, 400, roof_z), 180, (1, 2, 1)))
    P.append(("GableEnd_R", "SM_Roof_GableEnd_1x1", (280, -200, roof_z), 0, (1, 2, 1)))
    # porch in front of the door cell (x 0..300), deck from the ground
    P.append(("Porch", "SM_Porch_1x1", (0, -200, 0), -90, (1, 1, 1)))
    P.append(("Chimney", "SM_Chimney", (180, 260, roof_z - 20), 0, (1, 1, 1)))
    P.append(("Mailbox", "SM_Mailbox", (-380, -400, 0), -90, (1, 1, 1)))
    P.append(("Fence_L", "SM_Fence_Picket_1x1", (-450, -430, 0), -90, (1, 1, 1)))
    P.append(("Fence_R", "SM_Fence_Picket_1x1", (300, -430, 0), -90, (1, 0.5, 1)))
    return P


def part_material(part: str, slot: str) -> str:
    base = part.split("_")[0]
    return PART_MATERIALS.get(base, {}).get(slot) or HOUSE_MATERIALS.get(slot, f"MI_ITH_{slot}")


# ---------------------------------------------------------------------------
# Editor steps
# ---------------------------------------------------------------------------
def log(msg):
    (unreal.log if unreal else print)(f"[ith_world_house] {msg}")


def ensure_numpy():
    try:
        import numpy  # noqa: F401
        return
    except ImportError:
        pass
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    target = os.path.join(saved, "PythonDeps")
    os.makedirs(target, exist_ok=True)  # a path added before it exists gets a cached None finder
    if target not in sys.path:
        sys.path.insert(0, target)
    try:
        import numpy  # noqa: F401
        return
    except ImportError:
        pass
    engine = unreal.Paths.convert_relative_path_to_full(unreal.Paths.engine_dir())
    plat = {"win32": ("Win64", "python.exe"), "darwin": ("Mac", "bin/python3")}.get(sys.platform, ("Linux", "bin/python3"))
    exe = os.path.join(engine, "Binaries", "ThirdParty", "Python3", plat[0], plat[1])
    if not os.path.exists(exe):
        raise RuntimeError(f"numpy is missing and the engine's Python was not found at {exe}")
    log(f"numpy missing: installing into {target} with {exe}")
    subprocess.run([exe, "-m", "pip", "install", "--disable-pip-version-check", "--target", target, "numpy"], check=True)
    importlib.invalidate_caches()
    import numpy  # noqa: F401,F811


def generate_meshes():
    import ith_common as C
    import kitgen
    os.makedirs(C.MESH_DIR, exist_ok=True)
    kitgen.generate(os.path.join(C.DATA_DIR, "kit.json"), os.path.join(C.DATA_DIR, "art_tokens.json"), C.MESH_DIR, verbose=False)
    log(f"meshes generated in {C.MESH_DIR}")


def _color(hexstr):
    import ith_common as C
    return C.linear_color(hexstr)


def _expr(mat, cls, x, y):
    return unreal.MaterialEditingLibrary.create_material_expression(mat, cls, x, y)


def _param_names(mat):
    mel = unreal.MaterialEditingLibrary
    vec = {str(n) for n in (mel.get_vector_parameter_names(mat) or [])}
    sca = {str(n) for n in (mel.get_scalar_parameter_names(mat) or [])}
    return vec, sca


def _master_ok(mat):
    vec, sca = _param_names(mat)
    return "BaseColor" in vec and "Wear" in sca and PLACEHOLDER_TAG in sca


class _G:
    """Tiny material-graph builder over MaterialEditingLibrary."""

    def __init__(self, mat):
        self.mat, self.mel, self.n = mat, unreal.MaterialEditingLibrary, 0

    def node(self, cls, **props):
        self.n += 1
        e = self.mel.create_material_expression(self.mat, cls, -1600 + 220 * (self.n % 8), -800 + 120 * (self.n // 8))
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, src, dst, pin, out=""):
        if isinstance(src, (int, float)):
            src = self.const(src)
        self.mel.connect_material_expressions(src, out, dst, pin)

    def const(self, v):
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def col(self, hexstr):
        return self.node(unreal.MaterialExpressionConstant3Vector, constant=_color(hexstr))

    def scalar(self, name, default):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=float(default))

    def vector(self, name, hexstr):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=_color(hexstr))

    def _bin(self, cls, a, b):
        e = self.node(cls)
        self.link(a, e, "A")
        self.link(b, e, "B")
        return e

    def add(self, a, b): return self._bin(unreal.MaterialExpressionAdd, a, b)
    def sub(self, a, b): return self._bin(unreal.MaterialExpressionSubtract, a, b)
    def mul(self, a, b): return self._bin(unreal.MaterialExpressionMultiply, a, b)
    def div(self, a, b): return self._bin(unreal.MaterialExpressionDivide, a, b)
    def max(self, a, b): return self._bin(unreal.MaterialExpressionMax, a, b)
    def min(self, a, b): return self._bin(unreal.MaterialExpressionMin, a, b)

    def lerp(self, a, b, t):
        e = self.node(unreal.MaterialExpressionLinearInterpolate)
        self.link(a, e, "A")
        self.link(b, e, "B")
        self.link(t, e, "Alpha")
        return e

    def sat(self, x):
        e = self.node(unreal.MaterialExpressionSaturate)
        self.link(x, e, "")
        return e

    def ramp(self, x, lo, hi):
        """saturate((x - lo) / (hi - lo)): a linear smoothstep stand-in."""
        return self.sat(self.mul(self.sub(x, lo), 1.0 / (hi - lo)))

    def one_minus(self, x):
        e = self.node(unreal.MaterialExpressionOneMinus)
        self.link(x, e, "")
        return e

    def frac(self, x):
        e = self.node(unreal.MaterialExpressionFrac)
        self.link(x, e, "")
        return e

    def mask(self, x, ch):
        e = self.node(unreal.MaterialExpressionComponentMask, r=ch == "r", g=ch == "g", b=ch == "b", a=False)
        self.link(x, e, "")
        return e

    def noise(self, pos, scale):
        e = self.node(unreal.MaterialExpressionNoise, scale=float(scale), output_min=0.0, output_max=1.0, levels=3)
        self.link(pos, e, "Position")
        return e

    def expr(self, cls_name, **props):
        """Any expression by class name (unreal.MaterialExpression<...>)."""
        return self.node(getattr(unreal, cls_name), **props)

    def mpc(self, name):
        try:
            coll = unreal.EditorAssetLibrary.load_asset(MPC_PATH)
            if coll is None:
                return None
            return self.node(unreal.MaterialExpressionCollectionParameter, collection=coll, parameter_name=name)
        except Exception as ex:  # noqa: BLE001
            log(f"WARNING collection parameter {name}: {ex}")
            return None


def ensure_mpc():
    """MPC_ITH_World: Slice's atmosphere writes it every frame if it exists."""
    import ith_common as C
    if unreal.EditorAssetLibrary.does_asset_exist(MPC_PATH):
        return
    folder, name = MPC_PATH.rsplit("/", 1)
    C.ensure_directory(folder)
    mpc = C.asset_tools().create_asset(name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    params = []
    for n in MPC_SCALARS:
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", n)
        p.set_editor_property("default_value", 0.0)
        params.append(p)
    mpc.set_editor_property("scalar_parameters", params)
    unreal.EditorAssetLibrary.save_loaded_asset(mpc)
    log(f"made {MPC_PATH} with {MPC_SCALARS}")


def _instance_wear(g):
    """PerInstanceCustomData[0]: wear added on top of the Wear parameter for instanced meshes
    (dressgen's wear bias, Build's per-piece wear). 0 on a plain static mesh component."""
    try:
        return g.expr("MaterialExpressionPerInstanceCustomData", data_index=0)
    except Exception as ex:  # noqa: BLE001
        log(f"WARNING per-instance custom data unavailable ({ex}); instanced wear ignored")
        return g.const(0.0)


def _custom_data(g, index, default):
    """PerInstanceCustomData[index]; `default` where the mesh has no such float (plain static
    mesh component, or an instancer with fewer floats)."""
    try:
        return g.expr("MaterialExpressionPerInstanceCustomData", data_index=index, const_default_value=float(default))
    except Exception as ex:  # noqa: BLE001
        log(f"WARNING per-instance custom data {index} unavailable ({ex}); using {default}")
        return g.const(default)


WINDOW_GLOW_DATA = 3   # custom data 3 = driven flag, 4 = glow, 5..7 = RGB (0..2 are wear/tint/fails_below)


def _window_glow(g, night):
    """Glass emissive (Docs/Materials.md "Window glow"): returns (strength, colour).
    Custom data 3 = driven flag (1 = this window is driven), 4 = glow 0..1+ (Interiors'
    FIHInteriorWindow.GlassEmissive), 5..7 = linear RGB (GlassColor). Undriven (flag 0, the value on
    every instancer that doesn't write it, incl. street dressing's 3 floats) keeps the old look:
    lit by MPC Night in LIT_WINDOW. A driven glow still dims by day (15%)."""
    i = WINDOW_GLOW_DATA
    driven = g.sat(_custom_data(g, i, 0.0))
    glow = g.max(_custom_data(g, i + 1, 0.0), 0.0)
    day_dim = g.lerp(0.15, 1.0, night) if night is not None else g.const(1.0)
    fallback = night if night is not None else g.const(0.0)
    strength = g.lerp(fallback, g.mul(glow, day_dim), driven)
    r, gr, b = (g.max(_custom_data(g, i + k, 0.0), 0.0) for k in (2, 3, 4))
    rgb = g.add(g.add(g.mul(r, g.col("#FF0000")), g.mul(gr, g.col("#00FF00"))), g.mul(b, g.col("#0000FF")))
    colour = g.lerp(g.col(LIT_WINDOW), rgb, driven)
    return strength, colour


def _build_graph(mat, colour, rough, kind):
    """Placeholder master with a strong, staged Wear response (Docs/Materials.md, simplified).
    Returns dict of output pins -> nodes."""
    if kind == "foliage":
        return _build_foliage_graph(_G(mat), colour, rough)
    g = _G(mat)
    W = g.sat(g.add(g.scalar("Wear", 0.0), _instance_wear(g)))
    base = g.vector("BaseColor", colour)
    layer = g.scalar("LayerIndex", 0.0)
    tag = g.scalar(PLACEHOLDER_TAG, 1.0)
    height_cm = g.scalar("BuildingHeight", 820.0)
    survivor = g.scalar("Survivor", 0.0)
    wpos = g.node(unreal.MaterialExpressionWorldPosition)
    apos = g.node(unreal.MaterialExpressionActorPositionWS)
    relz = g.mask(g.sub(wpos, apos), "b")
    hgt = g.sat(g.div(relz, height_cm))                    # 0 at the ground .. 1 at the ridge
    big = g.noise(wpos, 0.004)                              # blotches ~ 2-3 m (layout only)
    mid = g.noise(wpos, 0.015)                              # patches ~ 60 cm
    small = g.noise(wpos, 0.06)                             # speckle ~ 15 cm
    streak_pos = g.mul(wpos, g.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(1.0, 1.0, 0.12, 1.0)))
    streaks = g.noise(streak_pos, 0.03)                     # vertical rain streaks
    breakup = g.add(g.mul(mid, 0.55), g.mul(small, 0.45))   # multi-scale mask, no camouflage blobs
    up = g.mask(g.node(unreal.MaterialExpressionVertexNormalWS), "b")
    # what stays standing: everything below 'top' (in building heights)
    #   Wear < 0.80: all; 0.95: lower half; 1.0: nothing (empty lot)
    #   walls top out at ~0.78 of BuildingHeight, roof above: 0.80 -> 1.3 (all), 0.84 -> roof gone,
    #   0.95 -> ~0.35 (ground floor stubs), 0.99 -> nothing
    top = g.sub(g.sub(1.3, g.mul(g.ramp(W, 0.80, 0.95), 0.95)), g.mul(g.ramp(W, 0.95, 0.99), 0.6))
    top = g.add(top, g.mul(g.sub(mid, 0.5), 0.12))          # ragged broken wall line (coarse, not confetti)
    standing = g.max(g.sat(g.mul(g.sub(top, hgt), 40.0)), survivor)
    out = {}
    keep_params = g.mul(g.add(g.add(layer, tag), height_cm), 0.0)   # keeps them reachable (0 contribution)

    if kind in ("building", "sign", "roof"):
        c = g.lerp(base, g.col(BLEACH), g.mul(g.ramp(W, 0.05, 0.70), 0.7))         # sun-faded paint
        if kind == "building":
            peel = g.sat(g.mul(g.sub(g.add(breakup, g.mul(W, 1.3)), 1.25), 14.0))  # from ~0.4, small flakes
            c = g.lerp(c, g.col(OLD_WOOD), peel)
        if kind == "roof":
            c = g.lerp(c, g.mul(c, 0.6), g.sat(g.mul(g.mul(breakup, W), 1.6)))   # mottled tiles
        grime = g.sat(g.add(g.mul(g.mul(W, 1.4), g.mul(g.one_minus(hgt), g.one_minus(hgt))),
                            g.mul(g.ramp(W, 0.2, 0.9), g.mul(g.ramp(streaks, 0.45, 0.8), 0.7))))
        c = g.lerp(c, g.col(GRIME), g.mul(grime, 0.85))
        moss = g.mul(g.ramp(up, 0.3 if kind == "roof" else 0.6, 0.9), g.ramp(W, 0.35, 0.8))
        c = g.lerp(c, g.col(MOSS), g.mul(moss, 0.85))
        out["base"] = g.mul(c, g.one_minus(g.mul(W, 0.25)))
        out["rough"] = g.add(g.lerp(rough, 0.95, W), keep_params)
        if kind == "roof":
            holes = g.sat(g.mul(g.sub(g.add(g.add(g.mul(big, 0.5), g.mul(mid, 0.5)), g.mul(W, 1.5)), 1.6), 12.0))  # from ~0.65, tile-sized
            out["mask"] = g.min(g.one_minus(holes), standing)
        else:
            out["mask"] = standing
        if kind == "sign":
            out["emissive"] = g.mul(g.mul(base, g.one_minus(g.ramp(W, 0.4, 0.6))), 4.0)
    elif kind == "glass":
        dirty = g.lerp(base, g.col(DIRTY_GLASS), g.ramp(W, 0.15, 0.6))
        boarded = g.mul(g.ramp(W, 0.59, 0.61), g.sat(g.mul(g.sub(0.85, big), 20.0)))   # ~85% of panes
        planks = g.add(0.8, g.mul(g.frac(g.div(relz, 18.0)), 0.25))
        out["base"] = g.lerp(dirty, g.mul(g.col(BOARDS), planks), boarded)
        out["rough"] = g.add(g.lerp(rough, 0.9, g.max(boarded, g.mul(W, 0.6))), keep_params)
        strength, glow_colour = _window_glow(g, g.mpc("Night"))
        lit = g.mul(g.mul(g.one_minus(boarded), g.one_minus(g.ramp(W, 0.55, 0.6))), strength)
        out["emissive"] = g.mul(g.mul(glow_colour, lit), 3.0)
        out["mask"] = standing
    else:  # ground
        c = g.lerp(base, g.col(DRY_GRASS), g.mul(g.ramp(W, 0.08, 0.45), g.add(0.6, g.mul(mid, 0.4))))
        c = g.lerp(c, g.col(SOIL), g.mul(g.ramp(W, 0.3, 0.75), g.sat(g.mul(g.sub(breakup, 0.45), 4.0))))
        out["base"] = c
        out["rough"] = g.add(rough, keep_params)
    return out


def _build_foliage_graph(g, colour, rough):
    """M_ITH_Foliage (WLD-09, Docs/Materials.md): leaves that follow the season.

    MPC_ITH_World.Season s = 0..4 (whole part 0 Spring, 1 Summer, 2 Autumn, 3 Winter; the fraction is
    the overnight blend into the next season). Per-clump random r = vertex colour B (kitgen writes one
    stable value in 0.02..0.98 per leaf clump); a clump shows while r > drop.
      s 0    spring  : SPRING_LEAF, all clumps                     (drop 0)
      s 0-1          : -> BaseColor (summer green)
      s 1-2          : crown tops first, -> autumn gradient per clump (yellow/orange/red by LeafHue)
      s 2    autumn  : autumn colours, ~15 % of clumps already down (drop 0.15 +- 0.08 per tree)
      s 2-3          : leaves brown and drop clump by clump        (drop -> 1.1)
      s 3    winter  : bare -- only the Wood-slot limbs remain
      s 3-4          : buds back in SPRING_LEAF, clumps return     (drop 1.1 -> 0)
    Evergreen = 1 ignores the seasonal drop: BaseColor all year, fresh tint in spring, darker and greyer
    in winter. Wear (+ per-instance custom data 0 = dressgen wear bias) browns the leaves from 0.2 and
    thins them from 0.3 (85 % gone at 1, evergreens too). MPC Snow whitens up-facing leaves.
    Per-tree variety: PerInstanceRandom (HISM) + object-position noise shift hue and drop timing.
    Returns dict of output pins -> nodes (base, rough, mask)."""
    W0 = g.scalar("Wear", 0.0)
    base = g.vector("BaseColor", colour)
    ever = g.scalar("Evergreen", 0.0)
    hue = g.scalar("LeafHue", 0.5)
    huev = g.scalar("LeafHueVariation", 0.6)
    tag = g.scalar(PLACEHOLDER_TAG, 1.0)
    season = g.mpc("Season")
    if season is None:   # no MPC yet: look-dev value (summer)
        season = g.scalar("SeasonPreview", 1.0)
    vc = g.expr("MaterialExpressionVertexColor")
    clump = g.mask(vc, "b")                      # per-clump random (drop order)
    vh = g.mask(vc, "g")                         # height in the mesh 0..1
    hue2 = g.frac(g.mul(clump, 7.31))            # second per-clump random (colour), decorrelated
    tree = g.frac(g.add(g.expr("MaterialExpressionPerInstanceRandom"),
                        g.noise(g.expr("MaterialExpressionObjectPositionWS"), 0.0013)))
    bias = _instance_wear(g)
    # street_dressing.json upkeep contract: dressed props wear with the town, sat((1 - Upkeep) * 0.9 + bias);
    # trees on a building's lot also follow the building's Wear, so take the larger of the two
    upkeep = g.mpc("Upkeep")
    town = g.mul(g.one_minus(upkeep), 0.9) if upkeep is not None else g.const(0.0)
    W = g.sat(g.add(g.max(W0, town), bias))
    w_sum = g.ramp(season, 0.0, 1.0)             # spring -> summer
    w_aut = g.ramp(season, 1.0, 2.0)             # summer -> autumn
    w_win = g.ramp(season, 2.0, 3.0)             # autumn -> winter
    w_spr = g.ramp(season, 3.0, 4.0)             # winter -> spring
    winter = g.sub(w_win, w_spr)                 # 1 in winter only
    spring = g.col(SPRING_LEAF)
    # deciduous colour
    green = g.lerp(spring, base, w_sum)
    h = g.sat(g.add(g.add(hue, g.mul(g.sub(hue2, 0.5), huev)), g.mul(g.sub(tree, 0.5), 0.3)))
    aut = g.lerp(g.lerp(g.col(AUTUMN_YELLOW), g.col(AUTUMN_ORANGE), g.sat(g.mul(h, 2.0))),
                 g.col(AUTUMN_RED), g.sat(g.sub(g.mul(h, 2.0), 1.0)))
    turn = g.sat(g.sub(g.mul(w_aut, 1.3), g.mul(g.one_minus(vh), 0.3)))   # crown tops turn first
    c = g.lerp(green, aut, turn)
    c = g.lerp(c, g.col(DEAD_LEAF), g.mul(w_win, 0.6))                     # what is left browns as it drops
    c = g.lerp(c, spring, g.ramp(season, 3.0, 3.02))                       # buds come back spring green
    # evergreen colour
    ev = g.lerp(base, spring, g.mul(g.add(g.one_minus(w_sum), w_spr), 0.18))
    ev = g.lerp(ev, g.col(WINTER_NEEDLE), g.mul(winter, 0.45))
    c = g.lerp(c, ev, ever)
    c = g.mul(c, g.add(0.85, g.mul(hue2, 0.3)))                           # clump-to-clump brightness
    c = g.lerp(c, g.col(DEAD_LEAF), g.mul(g.ramp(W, 0.2, 0.8), 0.85))     # Wear: browns
    snow = g.mpc("Snow")
    if snow is not None:
        up = g.mask(g.expr("MaterialExpressionVertexNormalWS"), "b")
        c = g.lerp(c, g.col(SNOW_WHITE), g.mul(g.mul(snow, g.ramp(up, 0.2, 0.8)), 0.9))
    # leaf drop threshold
    seasonal = g.sub(g.add(g.mul(w_aut, 0.15), g.mul(w_win, 0.95)), g.mul(w_spr, 1.1))
    seasonal = g.add(seasonal, g.mul(g.mul(g.sub(tree, 0.5), 0.16), g.sub(w_aut, w_spr)))
    drop = g.add(g.mul(seasonal, g.one_minus(ever)), g.mul(g.ramp(W, 0.3, 1.0), 0.85))
    keep = g.sat(g.mul(g.sub(clump, drop), 1000.0))
    return {"base": c, "rough": g.add(rough, g.mul(tag, 0.0)), "mask": keep}


def _wire_legacy(mat, out):
    mel = unreal.MaterialEditingLibrary
    MP = unreal.MaterialProperty
    ok = [mel.connect_material_property(out["base"], "", MP.MP_BASE_COLOR),
          mel.connect_material_property(out["rough"], "", MP.MP_ROUGHNESS)]
    if "emissive" in out:
        ok.append(mel.connect_material_property(out["emissive"], "", MP.MP_EMISSIVE_COLOR))
    if "mask" in out:
        ok.append(mel.connect_material_property(out["mask"], "", MP.MP_OPACITY_MASK))
    return ok


def _wire_substrate(mat, out):
    """Substrate projects read the Front Material pin, not the legacy pins."""
    mel = unreal.MaterialEditingLibrary
    slab = mel.create_material_expression(mat, unreal.MaterialExpressionSubstrateSlabBSDF, 200, 0)
    ok = [mel.connect_material_expressions(out["base"], "", slab, "Diffuse Albedo"),
          mel.connect_material_expressions(out["rough"], "", slab, "Roughness")]
    if "emissive" in out:
        ok.append(mel.connect_material_expressions(out["emissive"], "", slab, "Emissive Color"))
    ok.append(mel.connect_material_property(slab, "", unreal.MaterialProperty.MP_FRONT_MATERIAL))
    if "mask" in out:
        ok.append(mel.connect_material_property(out["mask"], "", unreal.MaterialProperty.MP_OPACITY_MASK))
    return ok


def make_master(name, colour, rough, kind, force=False):
    import ith_common as C
    path = C.master_path(name)
    existing = C.load_asset_or_none(path)
    if existing is not None:
        if _master_ok(existing) and not force:
            log(f"{name} is current ({PLACEHOLDER_TAG}), kept")
            return
        vec, sca = _param_names(existing)
        ours = (any(n.startswith(("Placeholder", "Scanned")) for n in sca) or not (vec | sca)
                or os.environ.get("ITH_REBUILD_MASTERS") == "1")
        if not ours:
            log(f"{name} looks hand-authored (params {sorted(vec | sca)}): kept")
            return
        log(f"{name}: older placeholder, rebuilding its graph in place")
    C.ensure_directory(C.MASTERS_PATH)
    mel = unreal.MaterialEditingLibrary
    if existing is not None:
        mat = existing  # keep the asset so instances stay parented to it
        mel.delete_all_material_expressions(mat)
    else:
        mat = C.asset_tools().create_asset(name, C.MASTERS_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if kind != "ground":
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("two_sided", True)   # see inside once walls break
    out = _build_graph(mat, colour, rough, kind)
    wired = _wire_legacy(mat, out)
    mel.recompile_material(mat)
    log(f"{name}: legacy pins connected {wired}, params {_param_names(mat)}")
    if not _master_ok(mat) and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        wired = _wire_substrate(mat, out)
        mel.recompile_material(mat)
        log(f"{name}: Substrate slab connected {wired}, params {_param_names(mat)}")
    if not _master_ok(mat):
        log(f"WARNING {name}: BaseColor/Wear still not exposed; instances will keep default colours")
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"made placeholder master {name} ({kind})")


def build_scanned_masters():
    """WLD-06: scanned masters where the Megascans surfaces are found. Returns the master names now scanned."""
    if os.environ.get("ITH_SCANNED", "1") == "0":
        log("ITH_SCANNED=0: scanned masters skipped, placeholders used")
        return set()
    try:
        import ith_scanned_masters
        done = ith_scanned_masters.build_all()
    except Exception as ex:  # noqa: BLE001 -- never lose the house over the scans
        log(f"WARNING scanned masters failed ({ex}); placeholders used")
        return set()
    log(f"scanned masters: {sorted(done) or 'none (surfaces missing, see Saved/ITH/megascans_report.json)'}")
    return done


def _scanned_failed():
    mod = sys.modules.get("ith_scanned_masters")
    return set(getattr(mod, "LAST_FAILED", ())) if mod is not None else set()


def base_kit_ids():
    """Module ids from kit.json itself (not its module_files): what BP_ITH_House_A is built from."""
    import json
    import ith_common as C
    with open(os.path.join(C.DATA_DIR, "kit.json"), "r", encoding="utf-8") as f:
        return [m["id"] for m in json.load(f)["modules"]]


def make_survivor_instances():
    """MI_ITH_Survivor_<parent> children with Survivor = 1 for parts that never vanish."""
    import ith_common as C
    mel = unreal.MaterialEditingLibrary
    made = {}
    parents = {part_material(p, slot) for p in SURVIVOR_PARTS for slot in ("Wall", "Trim", "Metal")}
    for parent_name in sorted(parents):
        parent = C.load_asset_or_none(C.asset_path(C.MATERIALS_PATH, parent_name))
        if parent is None:
            continue
        name = parent_name.replace("MI_ITH_", "MI_ITH_Survivor_")
        mi = C.load_asset_or_none(C.asset_path(C.MATERIALS_PATH, name))
        if mi is None:
            mi = C.asset_tools().create_asset(name, C.MATERIALS_PATH, unreal.MaterialInstanceConstant,
                                              unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, parent)
        mel.set_material_instance_scalar_parameter_value(mi, "Survivor", 1.0)
        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
        made[parent_name] = name
    log(f"survivor instances: {sorted(made.values())}")
    return made


def _slot_names(sm):
    return [str(m.get_editor_property("material_slot_name")) for m in sm.get_editor_property("static_materials")]


def build_house_bp():
    import ith_common as C
    parent = unreal.load_class(None, PARENT_CLASS)
    if parent is None:
        raise RuntimeError(f"{PARENT_CLASS} not found: build the ItsHistorySim module first")
    C.ensure_directory(BUILDINGS_PATH)
    bp_path = C.asset_path(BUILDINGS_PATH, HOUSE_BP)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    bp = C.load_asset_or_none(bp_path)
    if bp is None:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        bp = C.asset_tools().create_asset(HOUSE_BP, BUILDINGS_PATH, None, factory)
        if bp is None:
            raise RuntimeError(f"could not create {bp_path}")
        handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    else:
        # Reuse the asset (deleting a loaded Blueprint fails unattended) and drop
        # the components a previous run added; inherited (C++) components stay.
        handles = sds.k2_gather_subobject_data_for_blueprint(bp)
        ours = [h for h in handles[1:] if not lib.is_inherited_component(lib.get_data(h))]
        if ours:
            removed = sds.delete_subobjects(handles[0], ours, bp)
            log(f"{HOUSE_BP} exists: removed {removed} old parts")
        handles = sds.k2_gather_subobject_data_for_blueprint(bp)
    if not handles:
        raise RuntimeError(f"no subobject data for {bp_path}")
    root = handles[0]
    meshes, mis, placed = {}, {}, 0
    for part, mesh, (x, y, z), yaw, (sx, sy, sz) in house_layout():
        if mesh not in meshes:
            meshes[mesh] = C.load_asset_or_none(C.asset_path(C.KIT_PATH, mesh))
        sm = meshes[mesh]
        if sm is None:
            log(f"WARNING {mesh} not in {C.KIT_PATH}; {part} skipped")
            continue
        handle, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(
            parent_handle=root, new_class=unreal.StaticMeshComponent, blueprint_context=bp))
        if not lib.is_handle_valid(handle):
            log(f"WARNING could not add {part}: {fail}")
            continue
        sds.rename_subobject(handle, unreal.Text(part))
        data = lib.get_data(handle)
        comp = lib.get_associated_object(data) if hasattr(lib, "get_associated_object") else lib.get_object(data)
        comp.set_editor_property("static_mesh", sm)
        comp.set_editor_property("relative_location", unreal.Vector(x, y, z))
        comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)))
        comp.set_editor_property("relative_scale3d", unreal.Vector(sx, sy, sz))
        overrides = []
        for slot in _slot_names(sm):
            name = part_material(part, slot.split("_")[0])
            if part.split("_")[0] in SURVIVOR_PARTS:
                name = name.replace("MI_ITH_", "MI_ITH_Survivor_")
            if name not in mis:
                mis[name] = C.load_asset_or_none(C.asset_path(C.MATERIALS_PATH, name))
            overrides.append(mis[name])
        if all(m is not None for m in overrides):
            comp.set_editor_property("override_materials", overrides)
        else:
            log(f"WARNING {part}: missing material instance, mesh defaults kept")
        placed += 1
    cdo = unreal.get_default_object(bp.generated_class())
    for prop in ("use_placeholder", "b_use_placeholder"):
        try:
            cdo.set_editor_property(prop, False)
            break
        except Exception:
            continue
    else:
        log("WARNING could not set bUsePlaceholder = false on the class defaults")
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp)
    log(f"{HOUSE_BP}: {placed} parts")
    # full class path: /Game/.../BP_ITH_House_A.BP_ITH_House_A_C
    return f"{bp_path}.{HOUSE_BP}_C"


def main():
    ensure_numpy()
    generate_meshes()
    ensure_mpc()
    scanned = build_scanned_masters()
    failed = _scanned_failed()
    for name, (colour, rough, kind) in MASTERS.items():
        if name not in scanned:
            make_master(name, colour, rough, kind, force=name in failed)
    import ith_make_materials
    import ith_import_kit
    ith_make_materials.make_materials()
    make_survivor_instances()
    # the house needs only the building kit; build/street/interior families import on demand
    # (ITH_KIT_ALL=1 imports every family)
    ith_import_kit.import_kit(None if os.environ.get("ITH_KIT_ALL") == "1" else base_kit_ids())
    cls = build_house_bp()
    print(f"ITH_WORLD_HOUSE_CLASS={cls}")
    log(f"ITH_WORLD_HOUSE_CLASS={cls}")


if __name__ == "__main__" and unreal is not None:
    main()
