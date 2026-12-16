"""ith_lgt_surfaces -- LGT-04: snow and wet on every surface in town, without
touching World art's materials (It's History, a game by Apoth/TP).

Builds two deferred-decal materials in /Game/ItsHistory/Lighting/Materials/:

  M_ITH_LGT_SnowDecal  DBuffer colour+normal+roughness. Covers up-facing
                       surfaces (roofs, lawns, pavements, sills) as
                       MPC_ITH_World.Snow rises: light snow only on flat
                       ground, deep snow creeps onto steeper roofs.
  M_ITH_LGT_WetDecal   DBuffer colour+roughness. Darkens and glosses up-facing
                       surfaces by MPC_ITH_World.Wet (rain, melt, dew).

AIHLightingAtmosphere projects both straight down over the whole valley with
two huge decal components. The surface's facing comes from the screen-space
derivative of world position (works in any decal pixel shader, no GBuffer read).

*** UNTESTED IN UE until the PC runner logs a pass. Run through the runner:
    run_script ith_lgt_surfaces   (or run_script_editor)
"""
from __future__ import annotations

import unreal  # type: ignore

MPC_PATH = "/Game/ItsHistory/World/Materials/MPC_ITH_World"
FOLDER = "/Game/ItsHistory/Lighting/Materials"
MEL = unreal.MaterialEditingLibrary

# Facing from position derivatives; 1 = faces straight up (or down: undersides are rarely seen from above).
FACING = "float3 n = normalize(cross(ddx(P), ddy(P)));\nfloat up = abs(n.z);\n"
SNOW_CODE = FACING + (
    "// Gentle breakup so edges aren't ruler-straight (stable in world space).\n"
    "float b = frac(sin(dot(floor(P.xy / 37.0), float2(12.9898, 78.233))) * 43758.5453);\n"
    "float th = lerp(0.97, 0.45, saturate(S)) - b * 0.06;\n"
    "return saturate((up - th) * 8.0) * saturate(S * 2.5);"
)
WET_CODE = FACING + "return saturate((up - 0.55) * 4.0) * saturate(W) * 0.6;"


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


def _custom(mat, code, inputs, x, y):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    pins = []
    for n in inputs:  # UE 5.8: struct constructors take no keyword arguments
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", n)
        pins.append(pin)
    node.set_editor_property("inputs", pins)
    return node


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


def build(name, blend, param, code, colour, rough):
    mpc = unreal.load_asset(MPC_PATH)
    if mpc is None:
        unreal.log_error(f"[ITH LGT] {MPC_PATH} missing: run World art's ith_world_house first")
        return False
    mat = _material(name)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    try:  # UE 5.8 makes this protected: the DBuffer outputs follow from which pins are wired
        mat.set_editor_property("decal_blend_mode", blend)
    except Exception as ex:  # noqa: BLE001
        log(f"{name}: decal blend comes from the wired outputs ({ex.__class__.__name__})")
    pos = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -700, 0)
    amt = _collection(mat, mpc, param, -700, 140)
    mask = _custom(mat, code, ["P", param[0]], -400, 40)
    MEL.connect_material_expressions(pos, "", mask, "P")
    MEL.connect_material_expressions(amt, "", mask, param[0])
    MEL.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(_const3(mat, colour, -400, -160), "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(_const(mat, rough, -400, 220), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"built {FOLDER}/{name}")
    return True


def main():
    ok = build("M_ITH_LGT_SnowDecal", unreal.DecalBlendMode.DBM_D_BUFFER_COLOR_NORMAL_ROUGHNESS, "Snow",
               SNOW_CODE, (0.86, 0.89, 0.93), 0.6)
    ok = build("M_ITH_LGT_WetDecal", unreal.DecalBlendMode.DBM_D_BUFFER_COLOR_ROUGHNESS, "Wet",
               WET_CODE, (0.02, 0.02, 0.025), 0.08) and ok
    log("IH_LGT_SURFACES " + ("ok" if ok else "FAILED"))


if __name__ == "__main__":
    main()
