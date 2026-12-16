"""ith_town_water -- the Marrow and the Falls: a water material driven by Lighting's water
model (TWN-13). A game by Apoth/TP. Not yet proven on the PC: the first runner pass is the proof.

What it does (safe to re-run; it rebuilds only its own assets):
  1. MPC_ITH_Water (/Game/ItsHistory/Town/Materials): the knobs Lighting's water model
     (Libs/Lighting Water.h, ihl::evaluateWater -> WaterState) sets every frame:
        RiverLevel  0 low water .. 1 bank-full (raises the calm water up to LEVEL_RANGE_M)
        RiverSpeed  0 still .. 1 torrent (how fast the surface pattern runs downstream)
        Turbidity   0 clear .. 1 brown (colour toward MUD)
        Ripple      0 glassy .. 1 rain/wind-roughened
        RiverIce    0 .. 1 ice creeping in from the banks
        FallsFlow   0 .. 1 how hard the Falls pour (streak speed and whiteness)
        FallsIce    0 .. 1 ice on the Falls' face
        Icicles     0 .. 1 icicle curtain on the lip (read by the icicle mesh, when it exists)
        Tint        water colour (vector, sRGB of WaterState.tint as linear RGB)
     Defaults are an ordinary summer day, so the water looks right before anything writes it.
  2. M_ITH_Town_River (slot Water: the river, the plunge pool, the quarry lake) and
     M_ITH_Town_Falls (slot Falls: the curtain), plain material nodes (no Custom HLSL),
     wired to the legacy pins, with a Substrate slab fallback (same pattern as World's
     ith_scanned_masters).
  3. Sets them on /Game/ItsHistory/Town/Meshes/SM_ITH_Town_Water/StaticMeshes/SM_ITH_Town_Water
     by slot name and saves. ith_town_streets calls apply_to() again after every re-import.

The water mesh's UVs (townmesh.Builder.build_river / build_lakes): V = metres in from the
mesh's edge everywhere (river, plunge pool, quarry lake), and the edge runs about 2 m under
the banks, so ice grows from V = 2 m outward. U = metres downstream on the river and Falls
(world X on the lake). The lake's V 0 ring sits only ~4% of its radius past the shore, so
its ice reaches 1-2 m short of the river's (fine for now).

Prints, last:  ITH_TOWN_WATER=<materials set on the mesh>
Run: Game/Scripts/ith_town_water.py (runner run_script or run_script_editor).
"""
from __future__ import annotations

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

FOLDER = "/Game/ItsHistory/Town/Materials"
MPC_PATH = FOLDER + "/MPC_ITH_Water"
RIVER = "M_ITH_Town_River"
FALLS = "M_ITH_Town_Falls"
WATER_MESH = "/Game/ItsHistory/Town/Meshes/SM_ITH_Town_Water/StaticMeshes/SM_ITH_Town_Water"
SLOTS = {"Water": RIVER, "Falls": FALLS}

# name -> default (an ordinary summer afternoon, from Data/Lighting/water.json's summer)
SCALARS = {
    "RiverLevel": 0.5,
    "RiverSpeed": 0.35,
    "Turbidity": 0.1,
    "Ripple": 0.15,
    "RiverIce": 0.0,
    "FallsFlow": 0.4,
    "FallsIce": 0.0,
    "Icicles": 0.0,
}
VECTORS = {"Tint": (0.05, 0.11, 0.10)}  # linear RGB: green-brown river water

LEVEL_RANGE_M = 0.6      # RiverLevel 0 -> mesh - 0.6 m, 0.5 -> as built, 1 -> + 0.6 m
BANK_UNDER_M = 2.0       # the mesh runs this far under each bank (townmesh: hw = width/2 + 2)
ICE_REACH_M = 6.0        # full RiverIce reaches this far out from the bank
MUD = (0.16, 0.10, 0.05)
ICE = (0.70, 0.78, 0.82)
FOAM = (0.85, 0.88, 0.88)
FLOW_DIR_SPEED_CM = 250.0   # surface pattern speed at RiverSpeed 1 (cm/s, drifting south)
FALLS_SPEED_CM = 600.0      # streak speed at FallsFlow 1


def log(msg):
    (unreal.log if unreal else print)("[ith_town_water] " + msg)


class Graph:
    """A small node builder over MaterialEditingLibrary (the unreal calls live here only)."""

    def __init__(self, mat):
        self.mat = mat
        self.mel = unreal.MaterialEditingLibrary
        self.x = -1600

    def node(self, cls, **props):
        e = self.mel.create_material_expression(self.mat, getattr(unreal, cls), self.x, 0)
        self.x += 40
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, src, dst, pin=""):
        if isinstance(src, (int, float)):
            src = self.const(src)
        if not self.mel.connect_material_expressions(src, "", dst, pin):
            log("WARNING could not connect %s -> %s.%s" % (src.get_name(), dst.get_name(), pin))

    def const(self, v):
        return self.node("MaterialExpressionConstant", r=float(v))

    def vec3(self, rgb):
        return self.node("MaterialExpressionConstant3Vector", constant=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def mpc(self, name):
        coll = unreal.EditorAssetLibrary.load_asset(MPC_PATH)
        return self.node("MaterialExpressionCollectionParameter", collection=coll, parameter_name=name)

    def tint(self):
        """The MPC's Tint as float3 (a vector collection parameter is float4, and float4 lerped
        with a float3 constant doesn't compile)."""
        return self.mask(self.mpc("Tint"), "rgb")

    def op(self, cls, a, b):
        e = self.node(cls)
        self.link(a, e, "A")
        self.link(b, e, "B")
        return e

    def add(self, a, b):
        return self.op("MaterialExpressionAdd", a, b)

    def sub(self, a, b):
        return self.op("MaterialExpressionSubtract", a, b)

    def mul(self, a, b):
        return self.op("MaterialExpressionMultiply", a, b)

    def lerp(self, a, b, t):
        e = self.node("MaterialExpressionLinearInterpolate")
        self.link(a, e, "A")
        self.link(b, e, "B")
        self.link(t, e, "Alpha")
        return e

    def sat(self, x):
        e = self.node("MaterialExpressionSaturate")
        self.link(x, e)
        return e

    def mask(self, x, ch):
        """ch: the channels to keep, e.g. "g" or "rgb"."""
        e = self.node("MaterialExpressionComponentMask", r="r" in ch, g="g" in ch, b="b" in ch, a="a" in ch)
        self.link(x, e)
        return e

    def append(self, a, b):
        return self.op("MaterialExpressionAppendVector", a, b)

    def noise(self, pos, scale, levels=2):
        e = self.node("MaterialExpressionNoise", scale=float(scale), output_min=0.0, output_max=1.0, levels=levels)
        self.link(pos, e, "Position")
        return e

    def ramp(self, x, lo, hi):
        """saturate((x - lo) / (hi - lo))"""
        return self.sat(self.mul(self.sub(x, lo), 1.0 / (hi - lo)))


def ice_mask(g, v, ice_amt):
    """1 at the visible bank, falling to 0 at RiverIce * ICE_REACH_M out (0 everywhere at no ice)."""
    reach = g.add(0.05, g.mul(ice_amt, ICE_REACH_M))
    out_m = g.sub(v, BANK_UNDER_M)  # metres out from the visible bank
    frac = g.op("MaterialExpressionDivide", out_m, reach)
    return g.mul(g.sat(g.sub(1.0, frac)), g.ramp(ice_amt, 0.0, 0.05))


def river_graph(g):
    """Calm water: Tint muddied by Turbidity, a slow drifting pattern by RiverSpeed,
    roughness by Ripple, ice in from the banks by RiverIce, height by RiverLevel."""
    v = g.mask(g.node("MaterialExpressionTextureCoordinate"), "g")
    drift = g.mul(g.mul(g.node("MaterialExpressionTime"), g.mpc("RiverSpeed")), FLOW_DIR_SPEED_CM)
    # noise sampled at p + (0, d, 0) shows a feature at q where p = q - shift: the pattern
    # drifts south (-Y), the way the Marrow runs (world space, not along U's bends)
    shift = g.append(g.append(0.0, drift), 0.0)
    swirl = g.noise(g.add(g.node("MaterialExpressionWorldPosition"), shift), 0.004)
    water = g.lerp(g.tint(), g.vec3(MUD), g.mpc("Turbidity"))
    water = g.mul(water, g.add(0.85, g.mul(swirl, 0.3)))
    ice = ice_mask(g, v, g.mpc("RiverIce"))
    base = g.lerp(water, g.vec3(ICE), ice)
    rough = g.lerp(g.add(0.04, g.mul(g.mpc("Ripple"), 0.3)), 0.45, ice)
    spec = g.lerp(0.5, 0.3, ice)
    lift_cm = g.mul(g.sub(g.mpc("RiverLevel"), 0.5), 2.0 * LEVEL_RANGE_M * 100.0)
    wpo = g.append(g.append(0.0, 0.0), lift_cm)
    return {"base": base, "rough": rough, "spec": spec, "wpo": wpo}


def falls_graph(g):
    """The curtain: white streaks running down (U runs downstream) at FallsFlow, more white
    the harder it pours, glazing to ice with FallsIce."""
    uv = g.node("MaterialExpressionTextureCoordinate")
    u, v = g.mask(uv, "r"), g.mask(uv, "g")
    flow = g.mpc("FallsFlow")
    run = g.sub(g.mul(u, 100.0), g.mul(g.mul(g.node("MaterialExpressionTime"), flow), FALLS_SPEED_CM))
    pos = g.append(g.append(g.mul(v, 400.0), run), 0.0)  # streaks: stretched along the fall
    streak = g.noise(pos, 0.006, 3)
    white = g.sat(g.add(g.mul(flow, 0.8), g.mul(streak, 0.5)))
    water = g.lerp(g.tint(), g.vec3(MUD), g.mpc("Turbidity"))
    base = g.lerp(water, g.vec3(FOAM), white)
    ice = g.ramp(g.mpc("FallsIce"), 0.0, 1.0)
    base = g.lerp(base, g.vec3(ICE), ice)
    rough = g.lerp(g.add(0.15, g.mul(white, 0.4)), 0.35, ice)
    return {"base": base, "rough": rough, "spec": 0.5}


GRAPHS = {RIVER: river_graph, FALLS: falls_graph}


# --------------------------------------------------------------------------- assets
def ensure_folder():
    if not unreal.EditorAssetLibrary.does_directory_exist(FOLDER):
        unreal.EditorAssetLibrary.make_directory(FOLDER)


def build_mpc():
    """MPC_ITH_Water with SCALARS and VECTORS at their defaults. Rebuilt in place (the asset is
    kept, so materials and Lighting's actor keep their reference)."""
    ensure_folder()
    mpc = unreal.EditorAssetLibrary.load_asset(MPC_PATH) if unreal.EditorAssetLibrary.does_asset_exist(MPC_PATH) else None
    if mpc is None:
        folder, name = MPC_PATH.rsplit("/", 1)
        mpc = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    # Keep existing entries (each carries the GUID that material nodes look it up by): only
    # reset their defaults and add the names that are missing.
    def merged(prop, cls, wanted, value):
        have = list(mpc.get_editor_property(prop))
        names = [str(p.get_editor_property("parameter_name")) for p in have]
        for n, d in wanted.items():
            if n in names:
                p = have[names.index(n)]
            else:
                p = cls()
                p.set_editor_property("parameter_name", n)
                have.append(p)
            p.set_editor_property("default_value", value(d))
        return have
    scalars = merged("scalar_parameters", unreal.CollectionScalarParameter, SCALARS, float)
    vectors = merged("vector_parameters", unreal.CollectionVectorParameter, VECTORS,
                     lambda c: unreal.LinearColor(c[0], c[1], c[2], 1.0))
    mpc.set_editor_property("scalar_parameters", scalars)
    mpc.set_editor_property("vector_parameters", vectors)
    unreal.EditorAssetLibrary.save_loaded_asset(mpc)
    log("MPC %s: %s + %s" % (MPC_PATH, list(SCALARS), list(VECTORS)))
    return mpc


def _wire(g, mat, out):
    mel, MP = unreal.MaterialEditingLibrary, unreal.MaterialProperty
    ok = [mel.connect_material_property(out["base"], "", MP.MP_BASE_COLOR),
          mel.connect_material_property(out["rough"] if not isinstance(out["rough"], float) else g.const(out["rough"]),
                                        "", MP.MP_ROUGHNESS),
          mel.connect_material_property(g.const(out["spec"]) if isinstance(out["spec"], float) else out["spec"],
                                        "", MP.MP_SPECULAR)]
    if "wpo" in out:
        ok.append(mel.connect_material_property(out["wpo"], "", MP.MP_WORLD_POSITION_OFFSET))
    return ok


def _wire_substrate(g, mat, out):
    mel = unreal.MaterialEditingLibrary
    slab = mel.create_material_expression(mat, unreal.MaterialExpressionSubstrateSlabBSDF, 200, 0)
    ok = [mel.connect_material_expressions(out["base"], "", slab, "Diffuse Albedo"),
          mel.connect_material_expressions(out["rough"], "", slab, "Roughness"),
          mel.connect_material_property(slab, "", unreal.MaterialProperty.MP_FRONT_MATERIAL)]
    if "wpo" in out:
        ok.append(mel.connect_material_property(out["wpo"], "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET))
    return ok


def build_material(name):
    """Rebuilt in place every run (the script is the source)."""
    ensure_folder()
    path = FOLDER + "/" + name
    mel = unreal.MaterialEditingLibrary
    mat = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if mat is None:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material,
                                                                       unreal.MaterialFactoryNew())
    else:
        mel.delete_all_material_expressions(mat)
    g = Graph(mat)
    out = GRAPHS[name](g)
    wired = _wire(g, mat, out)
    mel.recompile_material(mat)
    log("%s: legacy pins %s" % (name, wired))
    if not all(wired) and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        wired = _wire_substrate(g, mat, out)
        mel.recompile_material(mat)
        log("%s: Substrate slab %s" % (name, wired))
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def apply_to(mesh=None):
    """Set the water materials on SM_ITH_Town_Water by slot name (after any re-import).
    Returns how many slots were set; 0 if the materials or the mesh don't exist yet."""
    if mesh is None:
        if not unreal.EditorAssetLibrary.does_asset_exist(WATER_MESH):
            log("no %s yet (run ith_town_streets first)" % WATER_MESH)
            return 0
        mesh = unreal.EditorAssetLibrary.load_asset(WATER_MESH)
    n = 0
    slots = list(mesh.get_editor_property("static_materials"))
    for i, sm in enumerate(slots):
        want = SLOTS.get(str(sm.get_editor_property("material_slot_name")))
        path = FOLDER + "/" + want if want else None
        if path and unreal.EditorAssetLibrary.does_asset_exist(path):
            mesh.set_material(i, unreal.EditorAssetLibrary.load_asset(path))
            n += 1
    if n:
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    log("set %d water slot(s) on %s" % (n, mesh.get_path_name()))
    return n


def main():
    build_mpc()
    for name in GRAPHS:
        build_material(name)
    n = apply_to()
    print("ITH_TOWN_WATER=%d" % n)


if __name__ == "__main__" and unreal:
    main()
