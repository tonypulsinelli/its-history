"""ith_int_import_props -- INT-02: import propgen's furniture and clutter meshes into Unreal
(It's History, a game by Apoth/TP). Owner: Interiors (INT).

*** NOT YET RUN IN UNREAL: written in a cloud container against the UE 5.8 Python API,
*** mirroring what World art's SourceArt/World/Editor/ith_import_kit.py proved on the PC
*** (16 Dec: Interchange glTF import, scene-import adoption). Read the log the first time;
*** every step it can't do is a WARNING, never a crash.

Prerequisite: python3 SourceArt/Interiors/Tools/propgen.py (writes SourceArt/Interiors/
Generated/Meshes/SM_INT_<propId>.glb and props_manifest.json). Game/Scripts/ith_int_props.py
runs both, then rebuilds the blockout level.

What it does (safe to re-run: replaces only its own assets):
  1. Master material /Game/ItsHistory/Interiors/Materials/M_INT_Prop (opaque, Nanite-safe):
       BaseColor (vector), Roughness, Metallic, EmissiveStrength (scalars, per instance)
       PrimDust / Echo / Sheet  = Custom Primitive Data 0 / 1 / 2 (StaticMeshActor, the blockout)
                                  max'ed with PerInstanceCustomData 0 / 1 / 2 (the runtime's ISMs,
                                  IHInteriorActor: 0 Dust, 1 Echo, 2 Sheet)
       Fade, Grime (house-wide scalars; IHInteriorActor sets params.csv values by name)
     The per-placement dust is called PrimDust, not Dust, so the house-wide "Dust" the runtime
     sets on every material can never shadow the per-instance value.
  2. One instance per slot (MI_INT_<Slot>) and one per slot colour a prop asks for
     (MI_INT_<Slot>_<RRGGBB>, from the manifest), all under .../Interiors/Materials.
  3. Imports every .glb to /Game/ItsHistory/Interiors/Props/SM_INT_<propId> (Interchange makes
     a scene import: the mesh lands in Props/SM_INT_<id>/StaticMeshes/, so it is moved up and
     the leftover folder deleted once every slot has our instance), assigns the instances by
     slot name, optionally enables Nanite (ITH_INT_NANITE=0 turns it off; default on, as the kit).
  4. Checks each mesh's bounds against props.csv (pivot footprint centre, base z 0, front +X,
     w along Y, d along X); a mesh off by more than 2 cm is a WARNING naming the axis.

Run: Game/Scripts/ith_int_props.py (runner run_script_editor), or the Output Log:
    py "<repo>/SourceArt/Interiors/Editor/ith_int_import_props.py" [propId ...]
Prints last: ITH_INT_PROPS_IMPORTED <n>/<total>
"""
from __future__ import annotations

import json
import os
import sys

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.environ.get("ITH_REPO_ROOT") or os.path.join(HERE, "..", "..", ".."))
MESH_DIR = os.path.join(REPO, "SourceArt", "Interiors", "Generated", "Meshes")
MANIFEST = os.path.join(MESH_DIR, "props_manifest.json")

CONTENT = "/Game/ItsHistory/Interiors"
PROPS_PATH = CONTENT + "/Props"
MATERIALS_PATH = CONTENT + "/Materials"
MASTER = "M_INT_Prop"
MASTER_TAG = "PropMaster1"       # bump to rebuild the master in place
SLOTS = ("Wood", "Fabric", "Metal", "Ceramic", "Glass", "Paper", "Plastic", "Leaf", "Screen", "Emissive")
# slot -> (roughness, metallic, emissive strength); colours come from the manifest
SLOT_SURFACE = {
    "Wood": (0.6, 0.0, 0.0), "Fabric": (0.95, 0.0, 0.0), "Metal": (0.35, 1.0, 0.0),
    "Ceramic": (0.25, 0.0, 0.0), "Glass": (0.05, 0.0, 0.0), "Paper": (0.9, 0.0, 0.0),
    "Plastic": (0.5, 0.0, 0.0), "Leaf": (0.7, 0.0, 0.0), "Screen": (0.15, 0.0, 0.0),
    "Emissive": (0.8, 0.0, 3.0),
}
SLOT_DEFAULT = {"Wood": "#8A6440", "Fabric": "#9A8470", "Metal": "#A9AAA6", "Ceramic": "#EEEAE0",
                "Glass": "#BCD0D2", "Paper": "#E9E2D0", "Plastic": "#C8C0B0", "Leaf": "#4F7A3A",
                "Screen": "#2A3230", "Emissive": "#FFE7B0"}
# Custom data the runtime and the blockout write (IHInteriorActor.h)
CPD_DUST, CPD_ECHO, CPD_SHEET = 0, 1, 2
ENABLE_NANITE = os.environ.get("ITH_INT_NANITE", "1") != "0"
BOUNDS_TOL_CM = 2.0


# ---------------------------------------------------------------------------
# Pure helpers (unit-tested without Unreal)
# ---------------------------------------------------------------------------
def mesh_name(prop_id):
    return f"SM_INT_{prop_id}"


def mesh_path(prop_id):
    return f"{PROPS_PATH}/{mesh_name(prop_id)}"


def slot_base(slot_name):
    """Importers may suffix slot names (Wood_0); our slot names have no '_'."""
    return str(slot_name).split("_")[0]


def mi_name(slot, colour=None):
    if colour is None or colour.upper() == SLOT_DEFAULT.get(slot, "").upper():
        return f"MI_INT_{slot}"
    return f"MI_INT_{slot}_{colour.lstrip('#').upper()}"


def srgb_to_linear(hexstr):
    h = hexstr.lstrip("#")
    out = []
    for i in range(3):
        c = int(h[2 * i:2 * i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return tuple(out)


def read_manifest(path=MANIFEST):
    if not os.path.exists(path):
        raise RuntimeError(f"{path} missing -- run python3 SourceArt/Interiors/Tools/propgen.py first")
    with open(path, encoding="utf-8") as f:
        return json.load(f)["props"]


def instances_wanted(entries):
    """Sorted [(mi name, slot, colour)] every manifest entry needs, defaults first."""
    want = {mi_name(s): (s, SLOT_DEFAULT[s]) for s in SLOTS}
    for e in entries:
        for slot, colour in e.get("colours", {}).items():
            want.setdefault(mi_name(slot, colour), (slot, colour))
    return sorted((name, s, c) for name, (s, c) in want.items())


def bounds_error(entry, lo, hi):
    """[(axis, wanted, got)] where UE bounds (cm) differ from the props.csv box by > tolerance."""
    w, d, h = entry["size"]
    want_lo = (-d / 2.0, -w / 2.0, 0.0)
    want_hi = (d / 2.0, w / 2.0, h)
    bad = []
    for i, axis in enumerate("XYZ"):
        if abs(lo[i] - want_lo[i]) > BOUNDS_TOL_CM or abs(hi[i] - want_hi[i]) > BOUNDS_TOL_CM:
            bad.append((axis, (want_lo[i], want_hi[i]), (round(lo[i], 1), round(hi[i], 1))))
    return bad


# ---------------------------------------------------------------------------
# Editor steps
# ---------------------------------------------------------------------------
def log(msg):
    if unreal is not None:
        unreal.log("[ITH INT] " + msg)
    print("[ITH INT] " + msg)


def warn(msg):
    if unreal is not None:
        unreal.log_warning("[ITH INT] " + msg)
    print("[ITH INT] WARNING " + msg)


def ensure_dir(path):
    if not unreal.EditorAssetLibrary.does_directory_exist(path):
        unreal.EditorAssetLibrary.make_directory(path)


def load_or_none(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    return None


def _master_ok(mat):
    mel = unreal.MaterialEditingLibrary
    try:
        sca = {str(n) for n in (mel.get_scalar_parameter_names(mat) or [])}
    except Exception:  # noqa: BLE001
        return False
    return MASTER_TAG in sca and "PrimDust" in sca


def make_master(force=False):
    """M_INT_Prop: BaseColor and surface per instance, dust/echo/sheet per primitive or instance."""
    path = f"{MATERIALS_PATH}/{MASTER}"
    mel = unreal.MaterialEditingLibrary
    mat = load_or_none(path)
    if mat is not None and _master_ok(mat) and not force:
        return mat
    if mat is not None:
        mel.delete_all_material_expressions(mat)
    else:
        ensure_dir(MATERIALS_PATH)
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mat = tools.create_asset(MASTER, MATERIALS_PATH, unreal.Material, unreal.MaterialFactoryNew())
    n = [0]

    def node(cls, **props):
        n[0] += 1
        e = mel.create_material_expression(mat, cls, -1100 + 240 * (n[0] % 5), -500 + 150 * (n[0] // 5))
        for k, v in props.items():
            try:
                e.set_editor_property(k, v)
            except Exception as ex:  # noqa: BLE001
                warn(f"{cls.__name__}.{k}: {ex}")
        return e

    def op(cls, a, b, pins=("A", "B")):
        e = node(cls)
        mel.connect_material_expressions(a, "", e, pins[0])
        mel.connect_material_expressions(b, "", e, pins[1])
        return e

    def lerp(a, b, t):
        e = node(unreal.MaterialExpressionLinearInterpolate)
        mel.connect_material_expressions(a, "", e, "A")
        mel.connect_material_expressions(b, "", e, "B")
        mel.connect_material_expressions(t, "", e, "Alpha")
        return e

    def const(v):
        return node(unreal.MaterialExpressionConstant, r=float(v))

    def const3(hexstr):
        return node(unreal.MaterialExpressionConstant3Vector,
                    constant=unreal.LinearColor(*srgb_to_linear(hexstr), 1.0))

    def scalar(name, default):
        return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=float(default))

    def per_primitive(name, index):
        """CPD scalar (StaticMeshActor) max'ed with PerInstanceCustomData (ISM/HISM)."""
        cpd = node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=0.0,
                   use_custom_primitive_data=True, primitive_data_index=index)
        cls = getattr(unreal, "MaterialExpressionPerInstanceCustomData", None)
        if cls is None:
            warn("no PerInstanceCustomData expression: ISM instances read CPD only")
            return cpd
        pic = node(cls, data_index=index, const_default_value=0.0)
        return op(unreal.MaterialExpressionMax, cpd, pic)

    base = node(unreal.MaterialExpressionVectorParameter, parameter_name="BaseColor",
                default_value=unreal.LinearColor(0.5, 0.45, 0.4, 1.0))
    rough_p = scalar("Roughness", 0.7)
    metal_p = scalar("Metallic", 0.0)
    emis_p = scalar("EmissiveStrength", 0.0)
    fade = scalar("Fade", 0.0)
    grime = scalar("Grime", 0.0)
    scalar(MASTER_TAG, 1.0)             # version tag, read by _master_ok
    dust = per_primitive("PrimDust", CPD_DUST)
    echo = per_primitive("Echo", CPD_ECHO)
    sheet = per_primitive("Sheet", CPD_SHEET)

    c = lerp(base, const3("#E4DCCB"), op(unreal.MaterialExpressionMultiply, fade, const(0.55)))
    c = lerp(c, const3("#4A3F33"), op(unreal.MaterialExpressionMultiply, grime, const(0.35)))
    # dust settles on up-facing faces
    up = node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    mel.connect_material_expressions(node(unreal.MaterialExpressionVertexNormalWS), "", up, "")
    dust_top = op(unreal.MaterialExpressionMultiply, dust, lerp(const(0.35), const(1.0), up))
    c = lerp(c, const3("#B9B2A6"), op(unreal.MaterialExpressionMultiply, dust_top, const(0.7)))
    c = lerp(c, const3("#D9D4C7"), sheet)                              # dust sheet
    rough = lerp(rough_p, const(0.95), dust)
    metal = lerp(metal_p, const(0.0), op(unreal.MaterialExpressionMax, dust, sheet))
    glow = op(unreal.MaterialExpressionMultiply, base, emis_p)
    glow = op(unreal.MaterialExpressionMultiply, glow, op(unreal.MaterialExpressionSubtract, const(1.0), sheet))
    glint = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMultiply, const3("#E8A33D"), echo),
               const(2.5))   # Echo amber, the only UI colour in the world
    emissive = op(unreal.MaterialExpressionAdd, glow, glint)
    MP = unreal.MaterialProperty
    ok = [mel.connect_material_property(c, "", MP.MP_BASE_COLOR),
          mel.connect_material_property(rough, "", MP.MP_ROUGHNESS),
          mel.connect_material_property(metal, "", MP.MP_METALLIC),
          mel.connect_material_property(emissive, "", MP.MP_EMISSIVE_COLOR)]
    if not all(ok) and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        slab = node(unreal.MaterialExpressionSubstrateSlabBSDF)
        mel.connect_material_expressions(c, "", slab, "Diffuse Albedo")
        mel.connect_material_expressions(rough, "", slab, "Roughness")
        mel.connect_material_expressions(emissive, "", slab, "Emissive Color")
        ok = [mel.connect_material_property(slab, "", MP.MP_FRONT_MATERIAL)]
    for prop in ("used_with_instanced_static_meshes", "used_with_nanite"):
        try:
            mat.set_editor_property(prop, True)
        except Exception as ex:  # noqa: BLE001
            warn(f"{MASTER}.{prop}: {ex}")
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"{MASTER}: pins {ok}")
    return mat


def make_instances(master, entries):
    """MI_INT_<Slot>[_<RRGGBB>] for every slot colour the manifest uses. Returns name -> MI."""
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mel = unreal.MaterialEditingLibrary
    out = {}
    for name, slot, colour in instances_wanted(entries):
        path = f"{MATERIALS_PATH}/{name}"
        mi = load_or_none(path)
        if mi is None:
            mi = tools.create_asset(name, MATERIALS_PATH, unreal.MaterialInstanceConstant,
                                    unreal.MaterialInstanceConstantFactoryNew())
        if mi is None:
            warn(f"could not create {path}")
            continue
        mel.set_material_instance_parent(mi, master)
        r, g, b = srgb_to_linear(colour)
        mel.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(r, g, b, 1.0))
        rough, metal, emis = SLOT_SURFACE[slot]
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
        mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metal)
        mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", emis)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
        out[name] = mi
    log(f"{len(out)} material instances under {MATERIALS_PATH}")
    return out


def _slot_names(sm):
    return [str(m.get_editor_property("material_slot_name")) for m in sm.get_editor_property("static_materials")]


def _adopt_scene_import(task, wanted_path):
    """Interchange imports a .glb as a scene (UE 5.8, seen by World art 16 Dec): the mesh lands at
    Props/<Name>/StaticMeshes/<Name>. Move the StaticMesh to Props/<Name>."""
    for obj_path in list(task.get_editor_property("imported_object_paths") or []):
        obj_path = str(obj_path)
        asset = unreal.EditorAssetLibrary.load_asset(obj_path)
        if isinstance(asset, unreal.StaticMesh):
            src = obj_path.split(".")[0]
            if src != wanted_path and unreal.EditorAssetLibrary.rename_asset(src, wanted_path):
                log(f"moved {src} -> {wanted_path}")
                return load_or_none(wanted_path)
            return asset
    return None


def _drop_scene_folder(name):
    folder = f"{PROPS_PATH}/{name}"
    if unreal.EditorAssetLibrary.does_directory_exist(folder):
        if not unreal.EditorAssetLibrary.delete_directory(folder):
            warn(f"could not delete {folder}")


def _enable_nanite(sm):
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    except Exception:  # noqa: BLE001
        sub = None
    settings = sm.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", True)
    if sub is not None and hasattr(sub, "set_nanite_settings"):
        sub.set_nanite_settings(sm, settings, apply_changes=True)
    else:
        sm.set_editor_property("nanite_settings", settings)


def _check_bounds(sm, e):
    try:
        box = sm.get_bounding_box()
        lo = (box.min.x, box.min.y, box.min.z)
        hi = (box.max.x, box.max.y, box.max.z)
    except Exception as ex:  # noqa: BLE001
        warn(f"{e['name']}: no bounds ({ex})")
        return
    for axis, want, got in bounds_error(e, lo, hi):
        warn(f"{e['name']}: {axis} bounds {got} != {want} cm (axis convention or import scale?)")


def import_props(ids=None, save=True):
    entries = read_manifest()
    if ids:
        wanted = set(ids)
        entries = [e for e in entries if e["id"] in wanted or e["name"] in wanted]
    ensure_dir(PROPS_PATH)
    master = make_master(force=os.environ.get("ITH_REBUILD_MASTERS") == "1")
    mis = make_instances(master, entries)
    tasks = []
    for e in entries:
        glb = os.path.join(MESH_DIR, e["file"])
        if not os.path.exists(glb):
            warn(f"missing {glb}")
            continue
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", glb)
        task.set_editor_property("destination_path", PROPS_PATH)
        task.set_editor_property("destination_name", e["name"])
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", False)
        tasks.append((e, task))
    log(f"importing {len(tasks)} props into {PROPS_PATH}")
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tasks])
    done = []
    for e, task in tasks:
        path = mesh_path(e["id"])
        sm = load_or_none(path)
        if sm is None or not isinstance(sm, unreal.StaticMesh):
            sm = _adopt_scene_import(task, path)
        if sm is None or not isinstance(sm, unreal.StaticMesh):
            warn(f"{path} not found after import (imported: {list(task.get_editor_property('imported_object_paths'))})")
            continue
        names = _slot_names(sm)
        assigned = 0
        for i, slot_name in enumerate(names):
            slot = slot_base(slot_name)
            mi = mis.get(mi_name(slot, e.get("colours", {}).get(slot))) or mis.get(mi_name(slot))
            if mi is None:
                warn(f"{e['name']}: no instance for slot '{slot_name}'")
                continue
            sm.set_material(i, mi)
            assigned += 1
        if set(e["slots"]) - {slot_base(s) for s in names}:
            warn(f"{e['name']}: slots {sorted(names)} != expected {e['slots']}")
        if ENABLE_NANITE:
            _enable_nanite(sm)
        _check_bounds(sm, e)
        if save:
            unreal.EditorAssetLibrary.save_loaded_asset(sm)
        if assigned >= len(names):
            _drop_scene_folder(e["name"])
        else:
            warn(f"{e['name']}: {assigned}/{len(names)} slots assigned; kept Props/{e['name']}/ materials")
        done.append(e["name"])
    msg = f"ITH_INT_PROPS_IMPORTED {len(done)}/{len(tasks)}"
    print(msg)
    log(msg)
    return done


def main(argv=None):
    args = list(sys.argv[1:] if argv is None else argv)
    return import_props(args or None)


if __name__ == "__main__":
    if unreal is None:
        print("ith_int_import_props must run inside Unreal Editor; manifest has", len(read_manifest()), "props")
    else:
        main()
