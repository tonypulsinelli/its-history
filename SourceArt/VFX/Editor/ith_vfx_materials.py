"""Builds the VFX studio's materials in /Game/ItsHistory/VFX/Materials (It's History,
a game by Apoth/TP). Run through the PC runner: Game/Scripts/ith_vfx_build.py.

  M_ITH_VfxLit       leaves, petals: masked, two-sided, lit by the scene.
  M_ITH_VfxSoft      rain, snow, dust, fluff, fireflies, fog wisps, embers, chimney
                     smoke: translucent, unlit, soft round falloff.
  M_ITH_VfxRainbow   the Falls' rainbow: one translucent unlit quad, a soft
                     spectrum ring, upper half only (parameter RainbowAlpha set by C++).
  M_ITH_VfxRing      puddle ripples: translucent, unlit, a thin ring that the
                     director grows by scale (same per-instance data as Soft).
  M_ITH_EchoOverlay  the Echo amber rim on past-life people and houses (overlay
                     material: translucent, unlit, fresnel rim, breathing set by C++).

Particle materials read per-instance custom data written by AIHVfxDirector:
  0 r, 1 g, 2 b (sRGB->linear colour), 3 alpha, 4 emissive.
Echo overlay parameters: EchoIntensity, EchoRim (scalars), EchoColour (vector).

Everything is built from engine expressions only: no textures, no third-party
assets, so there is nothing to license (SourceArt/VFX/LICENSES.md).
Rebuilds a material from scratch if it already exists, so re-running is safe.

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os

import unreal

DEST = "/Game/ItsHistory/VFX/Materials"
REPORT = []


def log(msg):
    unreal.log("[ITH VFX] " + msg)
    REPORT.append(msg)


class Graph:
    """Small graph builder over MaterialEditingLibrary (same shape as World art's)."""

    def __init__(self, mat):
        self.mat, self.mel, self.n = mat, unreal.MaterialEditingLibrary, 0

    def node(self, cls, **props):
        self.n += 1
        e = self.mel.create_material_expression(self.mat, cls, -1400 + 240 * (self.n % 6), -600 + 140 * (self.n // 6))
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, src, dst, pin, out=""):
        if isinstance(src, (int, float)):
            src = self.const(src)
        self.mel.connect_material_expressions(src, out, dst, pin)

    def const(self, v):
        return self.node(unreal.MaterialExpressionConstant, r=float(v))

    def custom(self, index):
        return self.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=index)

    def scalar(self, name, default):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=float(default))

    def vector(self, name, colour):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=colour)

    def _bin(self, cls, a, b):
        e = self.node(cls)
        self.link(a, e, "A")
        self.link(b, e, "B")
        return e

    def add(self, a, b): return self._bin(unreal.MaterialExpressionAdd, a, b)
    def sub(self, a, b): return self._bin(unreal.MaterialExpressionSubtract, a, b)
    def mul(self, a, b): return self._bin(unreal.MaterialExpressionMultiply, a, b)

    def one(self, cls, x):
        e = self.node(cls)
        self.link(x, e, "")
        return e

    def sat(self, x): return self.one(unreal.MaterialExpressionSaturate, x)
    def one_minus(self, x): return self.one(unreal.MaterialExpressionOneMinus, x)

    def append3(self, r, g, b):
        rg = self.node(unreal.MaterialExpressionAppendVector)
        self.link(r, rg, "A")
        self.link(g, rg, "B")
        rgb = self.node(unreal.MaterialExpressionAppendVector)
        self.link(rg, rgb, "A")
        self.link(b, rgb, "B")
        return rgb

    def radial(self, power):
        """1 at the quad centre, 0 at the edge circle, raised to `power` (soft disc)."""
        uv = self.node(unreal.MaterialExpressionTextureCoordinate)
        centre = self.node(unreal.MaterialExpressionConstant2Vector, r=0.5, g=0.5)
        d = self.node(unreal.MaterialExpressionDistance)
        self.link(uv, d, "A")
        self.link(centre, d, "B")
        disc = self.sat(self.one_minus(self.mul(d, 2.0)))
        p = self.node(unreal.MaterialExpressionPower, const_exponent=float(power))
        self.link(disc, p, "Base")
        return p

    def out(self, src, prop):
        return self.mel.connect_material_property(src, "", prop)


def fresh_material(name):
    """The material with an empty graph: reuses an existing asset (deleting a
    loaded material can fail, and reuse keeps references valid)."""
    path = DEST + "/" + name
    mel = unreal.MaterialEditingLibrary
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.EditorAssetLibrary.load_asset(path)
        if mat:
            mel.delete_all_material_expressions(mat)
            return mat
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("could not create " + path)
    return mat


def substrate_on():
    """Substrate projects read the Front Material pin, not the legacy ones."""
    try:
        return unreal.SystemLibrary.get_console_variable_int_value("r.Substrate") > 0
    except Exception:
        return False


def wire_substrate(g, emissive, base=None, rough=None):
    """Also feed Front Material when Substrate is on (World art's house script does the same)."""
    if not substrate_on():
        return True
    MP = unreal.MaterialProperty
    if base is not None and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        slab = g.node(unreal.MaterialExpressionSubstrateSlabBSDF)
        ok = [g.mel.connect_material_expressions(base, "", slab, "Diffuse Albedo"),
              g.mel.connect_material_expressions(rough, "", slab, "Roughness"),
              g.mel.connect_material_expressions(emissive, "", slab, "Emissive Color")]
    elif hasattr(unreal, "MaterialExpressionSubstrateUnlitBSDF"):
        slab = g.node(unreal.MaterialExpressionSubstrateUnlitBSDF)
        ok = [g.mel.connect_material_expressions(emissive, "", slab, "Emissive Color")]
    else:
        log("Substrate is on but no Substrate BSDF class in Python")
        return False
    ok.append(g.out(slab, MP.MP_FRONT_MATERIAL))
    log("  Substrate front material wired %s" % ok)
    return all(ok)


def instance_colour(g):
    return g.append3(g.custom(0), g.custom(1), g.custom(2))


def build_lit():
    mat = fresh_material("M_ITH_VfxLit")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.33)
    g = Graph(mat)
    MP = unreal.MaterialProperty
    colour = instance_colour(g)
    rough = g.const(0.75)
    emissive = g.mul(colour, g.custom(4))
    ok = [
        g.out(colour, MP.MP_BASE_COLOR),
        g.out(rough, MP.MP_ROUGHNESS),
        # Leaf/petal outline: a soft disc squashed by the quad scale reads as an oval.
        g.out(g.mul(g.radial(0.6), g.custom(3)), MP.MP_OPACITY_MASK),
        g.out(emissive, MP.MP_EMISSIVE_COLOR),
    ]
    ok.append(wire_substrate(g, emissive, colour, rough))
    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("M_ITH_VfxLit built, links ok=%s" % all(ok))
    return all(ok)


def build_soft():
    mat = fresh_material("M_ITH_VfxSoft")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    g = Graph(mat)
    MP = unreal.MaterialProperty
    colour = instance_colour(g)
    # Unlit: a little of the colour always shows, emissive pushes it past 1 for glows.
    glow = g.mul(colour, g.add(0.85, g.custom(4)))
    # Soft particles: fade where the quad meets opaque geometry, so smoke and fog
    # never show a hard line against walls and the ground.
    depth_fade = g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=60.0)
    opacity = g.mul(g.mul(g.radial(1.6), g.custom(3)), 1.0)
    g.link(opacity, depth_fade, "Opacity")
    ok = [g.out(glow, MP.MP_EMISSIVE_COLOR), g.out(depth_fade, MP.MP_OPACITY)]
    ok.append(wire_substrate(g, glow))
    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("M_ITH_VfxSoft built, links ok=%s" % all(ok))
    return all(ok)


def build_echo():
    mat = fresh_material("M_ITH_EchoOverlay")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("used_with_static_lighting", False)
    g = Graph(mat)
    MP = unreal.MaterialProperty
    intensity = g.scalar("EchoIntensity", 0.0)
    rim = g.scalar("EchoRim", 0.22)
    amber = g.vector("EchoColour", unreal.LinearColor(0.807, 0.366, 0.046, 1.0))  # #E8A33D linear
    # Fresnel rim: exponent shrinks as the rim widens (rim 0.1 -> 8, 0.4 -> 2).
    fres = g.node(unreal.MaterialExpressionFresnel, base_reflect_fraction=0.0)
    expo = g.node(unreal.MaterialExpressionDivide)
    g.link(0.8, expo, "A")
    g.link(rim, expo, "B")
    g.link(expo, fres, "ExponentIn")
    edge = g.mul(fres, intensity)
    glow = g.mul(amber, g.mul(edge, 4.0))
    ok = [
        g.out(glow, MP.MP_EMISSIVE_COLOR),
        g.out(g.sat(g.mul(edge, 0.9)), MP.MP_OPACITY),
    ]
    ok.append(wire_substrate(g, glow))
    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    vec = {str(n) for n in (unreal.MaterialEditingLibrary.get_scalar_parameter_names(mat) or [])}
    if "EchoIntensity" not in vec:
        log("WARNING M_ITH_EchoOverlay: EchoIntensity not exposed after compile")
        ok.append(False)
    log("M_ITH_EchoOverlay built, links ok=%s" % all(ok))
    return all(ok)


def build_rainbow():
    mat = fresh_material("M_ITH_VfxRainbow")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    g = Graph(mat)
    MP = unreal.MaterialProperty
    alpha = g.scalar("RainbowAlpha", 0.0)
    # A ring around the quad centre (t runs 0 inner, violet .. 1 outer, red); only
    # the half above the centre shows, judged in world space so the quad's UV
    # orientation doesn't matter.
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    centre = g.node(unreal.MaterialExpressionConstant2Vector, r=0.5, g=0.5)
    d = g.node(unreal.MaterialExpressionDistance)
    g.link(uv, d, "A")
    g.link(centre, d, "B")
    t = g.mul(g.sub(d, 0.36), 10.0)

    def hue(at):
        a = g.node(unreal.MaterialExpressionAbs)
        g.link(g.sub(t, at), a, "")
        return g.sat(g.sub(1.5, g.mul(a, 3.0)))

    colour = g.append3(hue(1.0), hue(0.5), hue(0.0))
    band = g.node(unreal.MaterialExpressionAbs)
    g.link(g.sub(g.mul(t, 2.0), 1.0), band, "")
    mask = g.sat(g.one_minus(band))
    # Fade the feet of the bow into the mist: 0 at the centre's height, 1 at 2.5 m above.
    wz = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(g.node(unreal.MaterialExpressionWorldPosition), wz, "")
    oz = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(g.node(unreal.MaterialExpressionObjectPositionWS), oz, "")
    feet = g.sat(g.mul(g.sub(wz, oz), 1.0 / 250.0))
    opacity = g.mul(g.mul(mask, feet), g.mul(alpha, 0.8))
    glow = g.mul(colour, 1.2)
    ok = [g.out(glow, MP.MP_EMISSIVE_COLOR), g.out(opacity, MP.MP_OPACITY)]
    ok.append(wire_substrate(g, glow))
    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("M_ITH_VfxRainbow built, links ok=%s" % all(ok))
    return all(ok)


QUAD_DEST = "/Game/ItsHistory/VFX/Meshes/SM_ITH_VfxQuad"
ENGINE_PLANE = "/Engine/BasicShapes/Plane"


def build_quad():
    """Copy the engine plane under /Game/ItsHistory so the packaged cook always
    carries it (DirectoriesToAlwaysCook covers /Game/ItsHistory; the director
    is spawned at runtime, so nothing in a map references /Engine/BasicShapes)."""
    if unreal.EditorAssetLibrary.does_asset_exist(QUAD_DEST):
        log("SM_ITH_VfxQuad present")
        return True
    unreal.EditorAssetLibrary.make_directory("/Game/ItsHistory/VFX/Meshes")
    dup = unreal.EditorAssetLibrary.duplicate_asset(ENGINE_PLANE, QUAD_DEST)
    if not dup:
        log("SM_ITH_VfxQuad copy FAILED")
        return False
    unreal.EditorAssetLibrary.save_loaded_asset(dup)
    log("SM_ITH_VfxQuad copied from %s" % ENGINE_PLANE)
    return True


def build_ring():
    mat = fresh_material("M_ITH_VfxRing")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    g = Graph(mat)
    MP = unreal.MaterialProperty
    colour = instance_colour(g)
    glow = g.mul(colour, g.add(0.85, g.custom(4)))
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    centre = g.node(unreal.MaterialExpressionConstant2Vector, r=0.5, g=0.5)
    d = g.node(unreal.MaterialExpressionDistance)
    g.link(uv, d, "A")
    g.link(centre, d, "B")
    # A thin soft ring at radius 0.4 of the quad (the quad grows, the ring thins out).
    off = g.node(unreal.MaterialExpressionAbs)
    g.link(g.sub(d, 0.4), off, "")
    ring = g.sat(g.one_minus(g.mul(off, 22.0)))
    opacity = g.mul(g.mul(ring, ring), g.custom(3))
    ok = [g.out(glow, MP.MP_EMISSIVE_COLOR), g.out(opacity, MP.MP_OPACITY)]
    ok.append(wire_substrate(g, glow))
    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log("M_ITH_VfxRing built, links ok=%s" % all(ok))
    return all(ok)


def write_report(ok):
    out = os.environ.get("ITH_RUNNER_OUT")
    if not out:
        return
    folder = os.path.join(out, "VFX")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "vfx_build.txt"), "w", encoding="utf-8") as f:
        f.write("VFX materials %s\n" % ("OK" if ok else "FAILED"))
        f.write("\n".join(REPORT) + "\n")


def main():
    del REPORT[:]
    unreal.EditorAssetLibrary.make_directory(DEST)
    results = []
    for step in (build_quad, build_lit, build_soft, build_echo, build_rainbow, build_ring):
        try:
            results.append(step())
        except Exception as e:  # report every step, keep going
            log("%s FAILED: %s" % (step.__name__, e))
            results.append(False)
    ok = all(results)
    log("VFX build %s" % ("OK" if ok else "FAILED"))
    write_report(ok)
