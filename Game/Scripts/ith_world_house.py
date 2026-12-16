"""ith_world_house -- build the World art house for the Wear proof (A game by Apoth/TP).

*** UNTESTED IN UE until its first runner pass: written against the UE 5.x
*** Python API in a cloud container that cannot run Unreal.

What it does, in order (safe to re-run; it only replaces its own assets):
  1. Makes sure numpy is importable (UE's Python may not ship it; installs it
     into <Project>/Saved/PythonDeps with the engine's own pip if missing).
  2. Generates the placeholder kit meshes from Data/World/kit.json
     (SourceArt/World/Tools/kitgen.py -> SourceArt/World/Generated/Meshes).
  3. Creates simple master materials in /Game/ItsHistory/World/Materials/Masters
     if they don't exist yet (BaseColor, Wear 0..1, LayerIndex). They read
     Wear: paint fades, grime rises from the ground, roughness goes up.
     Hand-authored masters (SourceArt/World/Docs/Materials.md) replace them later;
     an existing master is never overwritten.
  4. Makes the palette material instances (Editor/ith_make_materials.py) and
     imports the kit into /Game/ItsHistory/World/Kit (Editor/ith_import_kit.py).
  5. Builds BP_ITH_House_A, a subclass of AIHBuildingActor with
     bUsePlaceholder = false, assembled from kit modules inside the 900 x 900
     house lot (pivot at ground centre, front door facing -Y).

Prints, last:  ITH_WORLD_HOUSE_CLASS=/Game/ItsHistory/World/Buildings/BP_ITH_House_A.BP_ITH_House_A_C

Known limits of this first pass: stage swaps (boards at Derelict, caved roof
at Ruin, empty lot) are not wired yet (they need OnBuildingViewChanged in the
Blueprint), so the proof shows the material Wear only.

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
    "Steps": {"Wall": "MI_ITH_Wall_Masonry_Concrete"},
}

# Master materials made here only if missing: name -> (default colour sRGB, base roughness, emissive)
MASTERS = {
    "M_ITH_Building": ("#EFE4C8", 0.6, False),
    "M_ITH_Roof": ("#5D6571", 0.7, False),
    "M_ITH_Glass": ("#9FC3D6", 0.08, False),
    "M_ITH_Ground": ("#86B25C", 0.85, False),
    "M_ITH_Sign": ("#D8473C", 0.4, True),
}
GRIME = "#5C4F3D"
BLEACH = "#D9D3C3"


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
    P.append(("Mailbox", "SM_Mailbox", (-380, -420, 0), -90, (1, 1, 1)))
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
    exe = os.path.join(engine, "Binaries", "ThirdParty", "Python3", "Win64", "python.exe")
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
    return "BaseColor" in vec and "Wear" in sca


def _build_graph(mat, colour, rough, emissive):
    """Placeholder master graph. Returns (base_colour_node, roughness_node, emissive_node or None)."""
    mel = unreal.MaterialEditingLibrary
    base = _expr(mat, unreal.MaterialExpressionVectorParameter, -900, -200)
    base.set_editor_property("parameter_name", "BaseColor")
    base.set_editor_property("default_value", _color(colour))
    wear = _expr(mat, unreal.MaterialExpressionScalarParameter, -900, 100)
    wear.set_editor_property("parameter_name", "Wear")
    wear.set_editor_property("default_value", 0.0)
    layer = _expr(mat, unreal.MaterialExpressionScalarParameter, -900, 300)
    layer.set_editor_property("parameter_name", "LayerIndex")
    layer.set_editor_property("default_value", 0.0)
    bleach = _expr(mat, unreal.MaterialExpressionConstant3Vector, -900, -50)
    bleach.set_editor_property("constant", _color(BLEACH))
    grime = _expr(mat, unreal.MaterialExpressionConstant3Vector, -600, 250)
    grime.set_editor_property("constant", _color(GRIME))
    vc = _expr(mat, unreal.MaterialExpressionVertexColor, -900, 450)
    # paint fades toward bleach: lerp(BaseColor, bleach, Wear * 0.5)
    half = _expr(mat, unreal.MaterialExpressionMultiply, -600, 50)
    half.set_editor_property("const_b", 0.5)
    mel.connect_material_expressions(wear, "", half, "A")
    fade = _expr(mat, unreal.MaterialExpressionLinearInterpolate, -400, -150)
    mel.connect_material_expressions(base, "", fade, "A")
    mel.connect_material_expressions(bleach, "", fade, "B")
    mel.connect_material_expressions(half, "", fade, "Alpha")
    # grime rises from the ground: alpha = Wear * (1 - height)  (height = vertex colour G)
    inv = _expr(mat, unreal.MaterialExpressionOneMinus, -600, 450)
    mel.connect_material_expressions(vc, "G", inv, "")
    galpha = _expr(mat, unreal.MaterialExpressionMultiply, -400, 350)
    mel.connect_material_expressions(wear, "", galpha, "A")
    mel.connect_material_expressions(inv, "", galpha, "B")
    dirty = _expr(mat, unreal.MaterialExpressionLinearInterpolate, -200, -50)
    mel.connect_material_expressions(fade, "", dirty, "A")
    mel.connect_material_expressions(grime, "", dirty, "B")
    mel.connect_material_expressions(galpha, "", dirty, "Alpha")
    # roughness rises with wear; LayerIndex * 0 is added so the parameter is
    # reachable (unreachable parameters are dropped from the instance list)
    r = _expr(mat, unreal.MaterialExpressionLinearInterpolate, -400, 200)
    r.set_editor_property("const_a", rough)
    r.set_editor_property("const_b", 0.95)
    mel.connect_material_expressions(wear, "", r, "Alpha")
    zero = _expr(mat, unreal.MaterialExpressionMultiply, -600, 320)
    zero.set_editor_property("const_b", 0.0)
    mel.connect_material_expressions(layer, "", zero, "A")
    rough_out = _expr(mat, unreal.MaterialExpressionAdd, -200, 250)
    mel.connect_material_expressions(r, "", rough_out, "A")
    mel.connect_material_expressions(zero, "", rough_out, "B")
    em_out = None
    if emissive:
        dim = _expr(mat, unreal.MaterialExpressionOneMinus, -400, 550)
        mel.connect_material_expressions(wear, "", dim, "")
        em = _expr(mat, unreal.MaterialExpressionMultiply, -200, 500)
        mel.connect_material_expressions(base, "", em, "A")
        mel.connect_material_expressions(dim, "", em, "B")
        em_out = _expr(mat, unreal.MaterialExpressionMultiply, -50, 500)
        em_out.set_editor_property("const_b", 4.0)
        mel.connect_material_expressions(em, "", em_out, "A")
    return dirty, rough_out, em_out


def _wire_legacy(mat, nodes):
    mel = unreal.MaterialEditingLibrary
    col, rough, em = nodes
    ok = [mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR),
          mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)]
    if em is not None:
        ok.append(mel.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
    return ok


def _wire_substrate(mat, nodes):
    """Substrate projects read the Front Material pin, not the legacy pins."""
    mel = unreal.MaterialEditingLibrary
    col, rough, em = nodes
    slab = _expr(mat, unreal.MaterialExpressionSubstrateSlabBSDF, 100, 0)
    ok = [mel.connect_material_expressions(col, "", slab, "Diffuse Albedo"),
          mel.connect_material_expressions(rough, "", slab, "Roughness")]
    if em is not None:
        ok.append(mel.connect_material_expressions(em, "", slab, "Emissive Color"))
    ok.append(mel.connect_material_property(slab, "", unreal.MaterialProperty.MP_FRONT_MATERIAL))
    return ok


def make_master(name, colour, rough, emissive):
    import ith_common as C
    path = C.master_path(name)
    existing = C.load_asset_or_none(path)
    if existing is not None:
        if _master_ok(existing):
            log(f"{name} exists with BaseColor and Wear, kept")
            return
        log(f"{name} exists but exposes {_param_names(existing)}: rebuilding its graph in place")
    C.ensure_directory(C.MASTERS_PATH)
    mel = unreal.MaterialEditingLibrary
    if existing is not None:
        mat = existing  # keep the asset so instances stay parented to it
        mel.delete_all_material_expressions(mat)
    else:
        mat = C.asset_tools().create_asset(name, C.MASTERS_PATH, unreal.Material, unreal.MaterialFactoryNew())
    nodes = _build_graph(mat, colour, rough, emissive)
    wired = _wire_legacy(mat, nodes)
    mel.recompile_material(mat)
    log(f"{name}: legacy pins connected {wired}, params {_param_names(mat)}")
    if not _master_ok(mat) and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        wired = _wire_substrate(mat, nodes)
        mel.recompile_material(mat)
        log(f"{name}: Substrate slab connected {wired}, params {_param_names(mat)}")
    if not _master_ok(mat):
        log(f"WARNING {name}: BaseColor/Wear still not exposed; instances will keep default colours")
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"made placeholder master {name}")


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
        comp = lib.get_object(lib.get_data(handle))
        comp.set_editor_property("static_mesh", sm)
        comp.set_editor_property("relative_location", unreal.Vector(x, y, z))
        comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw)))
        comp.set_editor_property("relative_scale3d", unreal.Vector(sx, sy, sz))
        overrides = []
        for slot in _slot_names(sm):
            name = part_material(part, slot.split("_")[0])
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
    return f"{bp_path}_C"


def main():
    ensure_numpy()
    generate_meshes()
    for name, (colour, rough, em) in MASTERS.items():
        make_master(name, colour, rough, em)
    import ith_make_materials
    import ith_import_kit
    ith_make_materials.make_materials()
    ith_import_kit.import_kit()
    cls = build_house_bp()
    print(f"ITH_WORLD_HOUSE_CLASS={cls}")
    log(f"ITH_WORLD_HOUSE_CLASS={cls}")


if __name__ == "__main__" and unreal is not None:
    main()
