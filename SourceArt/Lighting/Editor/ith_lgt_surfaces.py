"""ith_lgt_surfaces -- LGT-04: snow and wet on every surface in town, without
touching World art's materials (It's History, a game by Apoth/TP).

Builds two deferred-decal materials in /Game/ItsHistory/Lighting/Materials/:

  M_ITH_LGT_SnowDecal  DBuffer colour+normal+roughness. Covers up-facing
                       surfaces (roofs, lawns, pavements, sills) as
                       MPC_ITH_World.Snow rises: light snow only on flat
                       ground, deep snow creeps onto steeper roofs.
  M_ITH_LGT_WetDecal   DBuffer colour+roughness. Darkens and glosses up-facing
                       surfaces by MPC_ITH_World.Wet (rain, melt, dew).

Built from plain material nodes (no Custom HLSL: in UE 5.8 that version shaded
everything olive, batch 9).

AIHLightingAtmosphere projects both straight down over the whole valley with
two huge decal components. The surface's facing comes from the screen-space
derivatives (DDX/DDY) of its position (no GBuffer read).

*** UNTESTED IN UE until the PC runner logs a pass. Run through the runner:
    run_script ith_lgt_surfaces   (or run_script_editor)
"""
from __future__ import annotations

import unreal  # type: ignore

MPC_PATH = "/Game/ItsHistory/World/Materials/MPC_ITH_World"
FOLDER = "/Game/ItsHistory/Lighting/Materials"
MEL = unreal.MaterialEditingLibrary

def log(msg):
    unreal.log("[ITH LGT] " + msg)


def _material(name):
    path = f"{FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)  # rebuilt every run: the script is the source
    if not unreal.EditorAssetLibrary.does_directory_exist(FOLDER):
        unreal.EditorAssetLibrary.make_directory(FOLDER)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    return tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def _collection(mat, mpc, name, x, y):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, x, y)
    node.set_editor_property("collection", mpc)
    node.set_editor_property("parameter_name", name)
    return node


def _const3(mat, rgb, x, y):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return node


def _const(mat, v, x, y):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property("r", v)
    return node


def _node(mat, cls, x, y, **props):
    node = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        node.set_editor_property(k, v)
    return node


def _link(src, dst, pin=""):
    if not MEL.connect_material_expressions(src, "", dst, pin):
        unreal.log_warning(f"[ITH LGT] could not connect {src.get_name()} -> {dst.get_name()}.{pin}")


def _facing_up(mat):
    """abs(normal.z) of the surface under the decal, from screen-space derivatives of its
    camera-relative position (plain nodes; batch 9's Custom node shaded everything olive)."""
    pos = _node(mat, unreal.MaterialExpressionWorldPosition, -1400, 0)
    try:
        pos.set_editor_property("world_position_shader_offset",
                                unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE)
    except Exception as ex:  # noqa: BLE001
        log(f"camera-relative position not available ({ex.__class__.__name__}); using absolute")
    dx = _node(mat, unreal.MaterialExpressionDDX, -1200, -60)
    dy = _node(mat, unreal.MaterialExpressionDDY, -1200, 60)
    _link(pos, dx)
    _link(pos, dy)
    cross = _node(mat, unreal.MaterialExpressionCrossProduct, -1050, 0)
    _link(dx, cross, "A")
    _link(dy, cross, "B")
    norm = _node(mat, unreal.MaterialExpressionNormalize, -900, 0)
    _link(cross, norm)
    z = _node(mat, unreal.MaterialExpressionComponentMask, -750, 0, r=False, g=False, b=True, a=False)
    _link(norm, z)
    up = _node(mat, unreal.MaterialExpressionAbs, -620, 0)
    _link(z, up)
    return up


def _ramp(mat, value, threshold_node_or_const, gain, x, y):
    """saturate((value - threshold) * gain)"""
    sub = _node(mat, unreal.MaterialExpressionSubtract, x, y)
    _link(value, sub, "A")
    if isinstance(threshold_node_or_const, float):
        sub.set_editor_property("const_b", threshold_node_or_const)
    else:
        _link(threshold_node_or_const, sub, "B")
    mul = _node(mat, unreal.MaterialExpressionMultiply, x + 130, y, const_b=gain)
    _link(sub, mul, "A")
    sat = _node(mat, unreal.MaterialExpressionSaturate, x + 260, y)
    _link(mul, sat)
    return sat


def _times(mat, a, b, x, y, const_b=None):
    mul = _node(mat, unreal.MaterialExpressionMultiply, x, y)
    _link(a, mul, "A")
    if const_b is None:
        _link(b, mul, "B")
    else:
        mul.set_editor_property("const_b", const_b)
    return mul


def _snow_mask(mat, amount):
    up = _facing_up(mat)
    # Light snow settles on flat ground only; deep snow creeps onto steeper roofs.
    th = _node(mat, unreal.MaterialExpressionLinearInterpolate, -620, 160, const_a=0.97, const_b=0.45)
    _link(amount, th, "Alpha")
    lay = _ramp(mat, up, th, 8.0, -480, 0)
    depth = _node(mat, unreal.MaterialExpressionSaturate, -350, 160)
    _link(_times(mat, amount, None, -480, 160, const_b=2.5), depth)
    return _times(mat, lay, depth, -150, 40)


def _wet_mask(mat, amount):
    lay = _ramp(mat, _facing_up(mat), 0.55, 4.0, -480, 0)
    return _times(mat, _times(mat, lay, amount, -300, 40), None, -150, 40, const_b=0.6)


def build(name, blend, param, mask_fn, colour, rough):
    mpc = unreal.load_asset(MPC_PATH)
    if mpc is None:
        unreal.log_error(f"[ITH LGT] {MPC_PATH} missing: run World art's ith_world_house first")
        return False
    mat = _material(name)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    # UE 5.8 only compiles DeferredDecal materials with Translucent, AlphaComposite or
    # Modulate. Opaque (the default) fails and the engine draws its grey default decal.
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    try:  # UE 5.8 makes this protected: the DBuffer outputs follow from which pins are wired
        mat.set_editor_property("decal_blend_mode", blend)
    except Exception as ex:  # noqa: BLE001
        log(f"{name}: decal blend comes from the wired outputs ({ex.__class__.__name__})")
    amt = _collection(mat, mpc, param, -900, 220)
    mask = mask_fn(mat, amt)
    MEL.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(_const3(mat, colour, -150, -160), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(_const(mat, rough, -150, 220), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    for prop in ("material_domain", "blend_mode", "decal_blend_mode"):
        try:
            log(f"{name}: {prop} = {mat.get_editor_property(prop)}")
        except Exception as ex:  # noqa: BLE001
            log(f"{name}: {prop} unreadable ({ex.__class__.__name__})")
    try:
        st = MEL.get_statistics(mat)
        log(f"{name}: {st.get_editor_property('num_pixel_shader_instructions')} pixel instructions")
    except Exception as ex:  # noqa: BLE001
        log(f"{name}: no statistics ({ex.__class__.__name__})")
    log(f"built {FOLDER}/{name}")
    return True


def main():
    ok = build("M_ITH_LGT_SnowDecal", unreal.DecalBlendMode.DBM_D_BUFFER_COLOR_NORMAL_ROUGHNESS, "Snow",
               _snow_mask, (0.86, 0.89, 0.93), 0.6)
    ok = build("M_ITH_LGT_WetDecal", unreal.DecalBlendMode.DBM_D_BUFFER_COLOR_ROUGHNESS, "Wet",
               _wet_mask, (0.02, 0.02, 0.025), 0.08) and ok
    log("IH_LGT_SURFACES " + ("ok" if ok else "FAILED"))


if __name__ == "__main__":
    main()
