"""ith_int_blockout -- INT-01: House A's interior in its three Wear looks (A game by Apoth/TP).

Owner: Interiors (INT). Run on Tony's PC through Slice's runner, step run_script_editor with
script ith_int_house (Game/Scripts/ith_int_house.py calls main() here). It needs the full
editor (scene captures render), not the commandlet.

*** NOT YET RUN IN UNREAL: written in a cloud container against the UE 5.8 Python API.
*** Read the log the first time; every line it can't do is a WARNING, never a crash.

What it does (safe to re-run: it only replaces its own assets):
  1. Reads the dresser's output Data/Interiors/proof/house_a_{kept,worn,derelict}.json
     (Libs/Interiors writes them: its_history_interiors_dress --write Data/Interiors/proof)
     and the rooms in Data/Interiors/rooms.csv.
  2. Makes /Game/ItsHistory/Interiors/Materials/M_INT_Blockout: one material whose colour,
     dust, dust sheet and Echo glint come from Custom Primitive Data, so no instances.
  3. Builds level /Game/ItsHistory/Interiors/Levels/L_INT_HouseA_Looks: the three looks side by
     side (columns kept, worn, derelict), each floor laid out separately (row 0 ground floor,
     row 1 upstairs), Sims-style cutaway: far walls full height, near walls cut low. Every
     furniture and clutter placement is a box (or cylinder) at its real size, coloured by
     what it is and aged by the look; lamps that still work are lit.
  4. Renders 13 views with scene captures (1920 x 1080) to <ITH_RUNNER_OUT>/Interiors/
     int_*.png and prints ITH_INT_SHOT <name> <path> for each.

INT-02: where /Game/ItsHistory/Interiors/Props/SM_INT_<propId> exists (propgen.py's meshes,
imported by ith_int_import_props.py) a placement uses that mesh at scale 1 (pivot at the
footprint centre, base at z 0: location z = the base, not base + h/2; fallen = pitch -90 about
the base, as Libs/Interiors meshPose), with its slot materials (M_INT_Prop instances) and
Custom Primitive Data 0 Dust, 1 Echo, 2 Sheet, as the runtime module. Props without a mesh
stay cubes and cylinders. Lighting: an unbound PostProcessVolume with manual exposure and a
stronger sky light (first PC renders: shadow sides near black); the scene captures carry the
same exposure override. ITH_INT_EXPOSURE_BIAS (default 0.0) and ITH_INT_SKY (default 2.5)
tune them without editing.

Blockout, not art: the interior kit walls and stairs come with World art's WLD-08.
Prints last: ITH_INT_HOUSE_DONE <shots>
"""
from __future__ import annotations

import csv
import json
import os
import sys

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.environ.get("ITH_REPO_ROOT") or os.path.join(HERE, "..", "..", ".."))
DATA = os.path.join(REPO, "Data", "Interiors")
PROOF = os.path.join(DATA, "proof")
LOOKS = ("kept", "worn", "derelict")

CONTENT = "/Game/ItsHistory/Interiors"
MATERIAL_DIR = CONTENT + "/Materials"
MATERIAL = "M_INT_Blockout"
LEVEL = CONTENT + "/Levels/L_INT_HouseA_Looks"
PROPS_DIR = CONTENT + "/Props"                  # INT-02 meshes: SM_INT_<propId>
CUBE = "/Engine/BasicShapes/Cube.Cube"          # 100 cm, pivot at the centre
CYLINDER = "/Engine/BasicShapes/Cylinder.Cylinder"

COLUMN_CM = 1100     # spacing between looks (house body is 600 wide)
ROW_CM = 900         # spacing between the ground floor and the upstairs layout
FLOOR_Z = (40.0, 360.0)
WALL_H = (300.0, 280.0)
CUT_H = 35.0         # near walls in the cutaway
HOUSE_X0, HOUSE_Y1 = -280.0, 380.0   # inner faces of House A's west and north outer walls
WALL_GROUPS = {"curtains", "curtains_cafe", "picture", "picture_large", "poster", "wall_clock", "wall_phone",
               "calendar", "cabinet_mirror"}
SKY_CUBEMAP = "/Engine/MapTemplates/Sky/DaylightAmbientCubemap.DaylightAmbientCubemap"
WALL_T = 12.0

# Custom Primitive Data slots read by M_INT_Blockout.
CPD_COLOR = 0        # 0,1,2 = linear RGB
CPD_DUST = 3
CPD_ECHO = 4
CPD_SHEET = 5
# ... and by M_INT_Prop (INT-02 meshes), as the runtime's per-instance data: 0 Dust, 1 Echo, 2 Sheet
PROP_CPD_DUST, PROP_CPD_ECHO, PROP_CPD_SHEET = 0, 1, 2

# Lighting (first PC renders: shadow sides near black under auto exposure). The sun stays at
# 10 lux, the blockout's level since INT-01; exposure is manual so dark rooms don't pump.
SUN_LUX = 10.0
SKY_INTENSITY = float(os.environ.get("ITH_INT_SKY", "2.5"))
EXPOSURE_BIAS = float(os.environ.get("ITH_INT_EXPOSURE_BIAS", "0.0"))

# Lived-in palette (sRGB). Unknown groups fall back to their kind's colour.
PALETTE = {
    "sofa": "#7A5A3A", "armchair": "#8C6A4A", "coffee_table": "#9A7048", "side_table": "#9A7048",
    "rug": "#8E3B2E", "rug_small": "#A08066", "door_mat": "#8A7356", "bath_mat": "#B8C4C0",
    "fireplace": "#8C4A36", "picture_large": "#C9B48A", "picture": "#C9B48A", "poster": "#5E8CB8",
    "tv": "#3A3632", "bookcase": "#B08A5A", "bookcase_small": "#B08A5A", "coat_rack": "#6B4A2E",
    "curtains": "#B79C7A", "curtains_cafe": "#C25B4E", "house_plant": "#4F7A3A", "ceiling_light": "#EFE6D2",
    "table_lamp": "#D9C08A", "floor_lamp": "#D9C08A", "playpen": "#C8A878",
    "dining_table": "#8A6440", "dining_chair": "#8A6440", "sideboard": "#5E3E26", "wall_clock": "#C9A24A",
    "high_chair": "#D2B48C", "sink_unit": "#B8BCBE", "counter": "#D8CFB8", "stove": "#E9E2CC",
    "fridge": "#D9C9A3", "kitchen_table": "#C9B79A", "kitchen_chair": "#9A7048", "wall_phone": "#C8B88E",
    "calendar": "#F1ECDF", "bin": "#7E8A86", "laundry_hamper": "#B89A6A",
    "bed_double": "#E6DCC6", "bed_single": "#8FA8C8", "nightstand": "#8A6440", "dresser": "#7A5434",
    "wardrobe": "#6E4A2E", "bath_tub": "#F2F0EA", "toilet": "#F2F0EA", "basin": "#F2F0EA",
    "cabinet_mirror": "#C9D4D6", "desk": "#A07A50", "desk_chair": "#A07A50", "toy_chest": "#C0563E",
    "chair": "#C8B07A", "back_room_main": "#C8B08A", "back_room_side": "#8C7A64", "boxes": "#B89468",
    # clutter
    "mug": "#E8E0D0", "plates": "#F2EEE4", "newspaper": "#D9D3C4", "magazine": "#C85A54", "book": "#6A4A8A",
    "books": "#7A3A34", "photo": "#C9B48A", "toys": "#D9493A", "school_bag": "#3E6A9A", "shoes": "#4A3A2E",
    "laundry": "#9AA8BA", "pills": "#E0A060", "cards": "#F4F0E6", "flowers": "#D86A8A",
    "flowers_dead": "#7A6A4A", "baby": "#F2E6C8", "cassettes": "#2E2E2E", "vinyl": "#1E1E1E",
    "console": "#4A4A52", "cereal": "#E0B040", "dish_rack": "#BFC4C6", "fruit_bowl": "#D8862E",
    "keys": "#B8A060", "mail": "#EDE6D6", "mail_old": "#C9BFA6", "debris": "#C4BCAE", "leaves": "#8A6A3A",
    "glass": "#AFC4C8", "bottles": "#4E6A4A", "cobweb": "#D6D6D0", "stain": "#6E5E46", "peel": "#C8B890",
    "toolbox": "#B83A2E", "apron": "#E8E8E0", "doctor_bag": "#3A2A22", "notebook": "#D8D0BC",
    "boots": "#5A4630", "knitting": "#B86A7A", "crossword": "#EFEADC", "trophy": "#D4AF37",
    "diploma": "#E8DFC4", "radio": "#9A8A6A", "candles": "#F2E8D0",
    "echo_photo": "#C9B48A", "echo_keepsake": "#9A8A6A",
}
RECORD_COLOUR = "#D8C8A0"
FLOOR_COLOUR = {"living": "#8A6440", "dining": "#8A6440", "kitchen": "#C8C0A8", "landing": "#8A6440",
                "bedroom": "#9A7A58", "bath": "#D6DCDA", "back_room": "#9A7A58"}
WALL_COLOUR = {"living": "#D9CBA8", "dining": "#C9B48A", "kitchen": "#E3DCC0", "landing": "#D9CBA8",
               "bedroom": "#B8C4B0", "bath": "#C8D8D6", "back_room": "#D0C4A8"}
FADED = "#E4DCCB"     # what sun and years bleach colours toward
GRIME = "#4A3F33"
SHEET = "#D9D4C7"
ROUND = {"mug", "pills", "bin", "house_plant", "table_lamp", "floor_lamp", "ceiling_light", "flowers",
         "flowers_dead", "baby", "candles", "trophy", "fruit_bowl", "bottles", "keys", "wall_clock"}
LAMPS = {"ceiling_light", "table_lamp", "floor_lamp"}

# Views: (name, look or None for all, floor row, target x, y, z, distance cm, yaw, pitch, fov).
# Yaw 135 = the camera sits south-east looking north-west, over the cut-down near walls.
VIEWS = [
    ("int_all_looks", None, 0, 1100, 450, 0, 3600, 135, -42, 50),
    ("int_kept_overview", "kept", 0, 0, 450, 0, 1700, 135, -50, 55),
    ("int_worn_overview", "worn", 0, 0, 450, 0, 1700, 135, -50, 55),
    ("int_derelict_overview", "derelict", 0, 0, 450, 0, 1700, 135, -50, 55),
    ("int_kept_front_room", "kept", 0, 140, 40, 80, 520, 135, -32, 70),
    ("int_worn_front_room", "worn", 0, 140, 40, 80, 520, 135, -32, 70),
    ("int_derelict_front_room", "derelict", 0, 140, 40, 80, 520, 135, -32, 70),
    ("int_kept_kitchen", "kept", 0, -140, 240, 80, 470, 135, -35, 70),
    ("int_worn_kitchen", "worn", 0, -140, 240, 80, 470, 135, -35, 70),
    ("int_derelict_kitchen", "derelict", 0, -140, 240, 80, 470, 135, -35, 70),
    ("int_kept_kids_room", "kept", 1, -140, -40, 60, 450, 135, -38, 70),
    ("int_worn_kids_room", "worn", 1, -140, -40, 60, 450, 135, -38, 70),
    ("int_derelict_kids_room", "derelict", 1, -140, -40, 60, 450, 135, -38, 70),
]


# ---------------------------------------------------------------------------
# Pure helpers (unit-tested without Unreal: SourceArt/Interiors/Tools/tests)
# ---------------------------------------------------------------------------
def read_csv(name):
    with open(os.path.join(DATA, name), newline="", encoding="utf-8") as f:
        return list(csv.DictReader(line for line in f if not line.startswith("#")))


def load_proof(look):
    with open(os.path.join(PROOF, f"house_a_{look}.json"), encoding="utf-8") as f:
        return json.load(f)


def srgb(hexstr):
    h = hexstr.lstrip("#")
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


def to_linear(rgb):
    return tuple(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb)


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def aged(hexstr, params):
    """A colour after the look's Fade and Grime (sRGB in, linear out)."""
    c = mix(srgb(hexstr), srgb(FADED), 0.55 * params.get("Fade", 0.0))
    c = mix(c, srgb(GRIME), 0.35 * params.get("Grime", 0.0))
    return to_linear(c)


def offset(look_index, floor):
    """World offset of one look's floor layout."""
    return (look_index * COLUMN_CM, floor * ROW_CM)


def prop_sizes():
    return {p["id"]: (float(p["w"]), float(p["d"]), float(p["h"])) for p in read_csv("props.csv")}


def box_transform(p, size):
    """(location, rotation (roll, pitch, yaw), scale) of a placement as a 100 cm basic shape.
    The shape's X is the prop's facing (d), Y its width (w), Z its height (h)."""
    w, d, h = size
    yaw = float(p["yaw"])
    if p.get("tilt"):
        # fallen forward onto its front (pitch -90): its height now lies along the facing,
        # its depth is how tall it lies. The dresser already moved the centre forward.
        return ((p["x"], p["y"], p["z"] + d / 2.0), (0.0, -90.0, yaw), (d / 100.0, w / 100.0, h / 100.0))
    return ((p["x"], p["y"], p["z"] + h / 2.0), (0.0, 0.0, yaw), (d / 100.0, w / 100.0, h / 100.0))


def prop_mesh_path(prop_id):
    return f"{PROPS_DIR}/SM_INT_{prop_id}"


def mesh_transform(p, size):
    """(location, rotation (roll, pitch, yaw), scale) of a placement as its INT-02 mesh: pivot at
    the footprint centre, base at z 0, front +X. Same pose as Libs/Interiors ihi::meshPose
    (centredBox = false): standing, the pivot sits on the base; fallen forward onto its front
    (pitch -90), the base swings back up to stand d/2 off the floor and the pivot moves back
    by h/2 along the facing, so the lying box is centred where the dresser put it."""
    import math
    w, d, h = size
    yaw = float(p["yaw"])
    if p.get("tilt"):
        a = math.radians(yaw)
        back = -h / 2.0
        return ((p["x"] + math.cos(a) * back, p["y"] + math.sin(a) * back, p["z"] + d / 2.0),
                (0.0, -90.0, yaw), (1.0, 1.0, 1.0))
    return ((p["x"], p["y"], p["z"]), (0.0, 0.0, yaw), (1.0, 1.0, 1.0))


def exposure_overrides():
    """PostProcessSettings fields (name, value) for the volume and every scene capture."""
    return [("override_auto_exposure_method", True), ("auto_exposure_method", "AEM_MANUAL"),
            ("override_auto_exposure_apply_physical_camera_exposure", True),
            ("auto_exposure_apply_physical_camera_exposure", False),
            ("override_auto_exposure_bias", True), ("auto_exposure_bias", EXPOSURE_BIAS)]


def shell(rooms):
    """Floor slabs and cutaway walls per room: list of (kind, room, floor, loc, scale).
    Only the house's own far walls (outer north and west) stand full height; every other wall,
    partitions included, is cut low, so a camera from the south-east sees into every room
    (first PC run: full-height partitions hid the kitchen)."""
    out = []
    for r in rooms:
        fl = int(r["floor"])
        x0, y0, x1, y1 = (float(r[k]) for k in ("x0", "y0", "x1", "y1"))
        cx, cy = (x0 + x1) / 2.0, (y0 + y1) / 2.0
        fz = FLOOR_Z[fl]
        out.append(("floor", r, fl, (cx, cy, fz - 1.0), ((x1 - x0) / 100.0, (y1 - y0) / 100.0, 0.02)))
        cut = CUT_H
        north = WALL_H[fl] if y1 >= HOUSE_Y1 else cut
        west = WALL_H[fl] if x0 <= HOUSE_X0 else cut
        for side, (lx, ly, sx, sy, height) in {
            "n": (cx, y1 + WALL_T / 2, x1 - x0 + WALL_T, WALL_T, north),
            "w": (x0 - WALL_T / 2, cy, WALL_T, y1 - y0 + WALL_T, west),
            "s": (cx, y0 - WALL_T / 2, x1 - x0 + WALL_T, WALL_T, cut),
            "e": (x1 + WALL_T / 2, cy, WALL_T, y1 - y0 + WALL_T, cut),
        }.items():
            out.append(("wall_" + side, r, fl, (lx, ly, fz + height / 2.0), (sx / 100.0, sy / 100.0, height / 100.0)))
    return out


def on_cut_wall(p, room):
    """Wall-hung things on a wall the cutaway lowered are hidden, as in a dollhouse view."""
    if p["group"] not in WALL_GROUPS and p["kind"] != "clutter":
        return False
    if p["kind"] == "clutter" and p["z"] - FLOOR_Z[p["floor"]] < 40:
        return False
    x0, y0, x1, y1 = (float(room[k]) for k in ("x0", "y0", "x1", "y1"))
    near = 16.0
    if abs(p["y"] - y0) < near or abs(p["x"] - x1) < near:
        return True
    if abs(p["y"] - y1) < near and y1 < HOUSE_Y1:
        return True
    if abs(p["x"] - x0) < near and x0 > HOUSE_X0:
        return True
    return False


def lamp_on(p, lights):
    """Whether a lamp still works: the share given by the Lights param, picked stably per lamp."""
    if p["group"] not in LAMPS or lights <= 0:
        return False
    key = sum(ord(c) * (i + 1) for i, c in enumerate(p.get("slot", p["prop"]))) % 100
    return key < lights * 100


def camera(view):
    """(location, rotation) for a view: orbit `distance` back from the target."""
    import math
    _, look, row, tx, ty, tz, dist, yaw, pitch, _fov = view
    li = LOOKS.index(look) if look else 0
    ox, oy = offset(li, row)
    yr, pr = math.radians(yaw), math.radians(pitch)
    fx, fy, fz = math.cos(pr) * math.cos(yr), math.cos(pr) * math.sin(yr), math.sin(pr)
    target = (tx + ox, ty + oy, tz + FLOOR_Z[row])
    loc = (target[0] - fx * dist, target[1] - fy * dist, target[2] - fz * dist)
    return loc, (0.0, pitch, yaw)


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


def make_material():
    """M_INT_Blockout: BaseColor/Dust/Echo/Sheet from Custom Primitive Data."""
    path = f"{MATERIAL_DIR}/{MATERIAL}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mel = unreal.MaterialEditingLibrary
        mat = unreal.EditorAssetLibrary.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        ensure_dir(MATERIAL_DIR)
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mat = tools.create_asset(MATERIAL, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mel = unreal.MaterialEditingLibrary
    n = [0]

    def node(cls, **props):
        n[0] += 1
        e = mel.create_material_expression(mat, cls, -900 + 220 * (n[0] % 5), -400 + 140 * (n[0] // 5))
        for k, v in props.items():
            try:
                e.set_editor_property(k, v)
            except Exception as ex:  # noqa: BLE001
                warn(f"{cls.__name__}.{k}: {ex}")
        return e

    def const3(rgb):
        return node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(*to_linear(srgb(rgb)), 1.0))

    def scalar_cpd(name, index):
        return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=0.0,
                    use_custom_primitive_data=True, primitive_data_index=index)

    def lerp(a, b, t):
        e = node(unreal.MaterialExpressionLinearInterpolate)
        mel.connect_material_expressions(a, "", e, "A")
        mel.connect_material_expressions(b, "", e, "B")
        mel.connect_material_expressions(t, "", e, "Alpha")
        return e

    def mul(a, b):
        e = node(unreal.MaterialExpressionMultiply)
        mel.connect_material_expressions(a, "", e, "A")
        mel.connect_material_expressions(b, "", e, "B")
        return e

    def const(v):
        return node(unreal.MaterialExpressionConstant, r=float(v))

    base = node(unreal.MaterialExpressionVectorParameter, parameter_name="BaseColor",
                default_value=unreal.LinearColor(0.5, 0.45, 0.4, 1.0),
                use_custom_primitive_data=True, primitive_data_index=CPD_COLOR)
    dust = scalar_cpd("Dust", CPD_DUST)
    echo = scalar_cpd("Echo", CPD_ECHO)
    sheet = scalar_cpd("Sheet", CPD_SHEET)
    # dust settles on top: more on up-facing faces
    up = node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    mel.connect_material_expressions(node(unreal.MaterialExpressionVertexNormalWS), "", up, "")
    dust_top = mul(dust, lerp(const(0.45), const(1.0), up))
    c = lerp(base, const3("#B9B2A6"), mul(dust_top, const(0.65)))
    c = lerp(c, const3(SHEET), sheet)
    rough = lerp(const(0.55), const(0.95), dust)
    glint = mul(mul(const3("#E8A33D"), echo), const(2.5))   # Echo amber, the only UI colour in the world
    MP = unreal.MaterialProperty
    ok = [mel.connect_material_property(c, "", MP.MP_BASE_COLOR),
          mel.connect_material_property(rough, "", MP.MP_ROUGHNESS),
          mel.connect_material_property(glint, "", MP.MP_EMISSIVE_COLOR)]
    if not all(ok) and hasattr(unreal, "MaterialExpressionSubstrateSlabBSDF"):
        slab = node(unreal.MaterialExpressionSubstrateSlabBSDF)
        mel.connect_material_expressions(c, "", slab, "Diffuse Albedo")
        mel.connect_material_expressions(rough, "", slab, "Roughness")
        mel.connect_material_expressions(glint, "", slab, "Emissive Color")
        ok = [mel.connect_material_property(slab, "", MP.MP_FRONT_MATERIAL)]
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"{MATERIAL}: pins {ok}")
    return mat


def set_cpd(comp, index, value):
    for fn in ("set_default_custom_primitive_data_float", "set_custom_primitive_data_float"):
        if hasattr(comp, fn):
            getattr(comp, fn)(index, float(value))
            return
    warn("no custom primitive data setter on this engine")


class Builder:
    def __init__(self, mat):
        self.mat = mat
        self.cube = unreal.EditorAssetLibrary.load_asset(CUBE)
        self.cyl = unreal.EditorAssetLibrary.load_asset(CYLINDER)
        self.actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        self.count = 0
        self.meshes = {}
        self.mesh_count = 0

    def prop_mesh(self, prop_id):
        """SM_INT_<propId> if INT-02 imported it, else None (cached)."""
        if prop_id not in self.meshes:
            path = prop_mesh_path(prop_id)
            ok = unreal.EditorAssetLibrary.does_asset_exist(path)
            self.meshes[prop_id] = unreal.EditorAssetLibrary.load_asset(path) if ok else None
        return self.meshes[prop_id]

    def mesh(self, label, folder, sm, loc, rot, params, dust=0.0, echo=False, sheet=False):
        a = self.actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc),
                                               unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
        if a is None:
            warn(f"could not spawn {label}")
            return None
        a.set_actor_label(label)
        a.set_folder_path(folder)
        comp = a.static_mesh_component
        comp.set_static_mesh(sm)
        set_cpd(comp, PROP_CPD_DUST, dust)
        set_cpd(comp, PROP_CPD_ECHO, 1.0 if echo else 0.0)
        set_cpd(comp, PROP_CPD_SHEET, 1.0 if sheet else 0.0)
        for name in ("Fade", "Grime"):
            try:
                comp.set_scalar_parameter_value_on_materials(name, float(params.get(name, 0.0)))
            except Exception as ex:  # noqa: BLE001
                warn(f"{label}: {name}: {ex}")
                break
        self.count += 1
        self.mesh_count += 1
        return a

    def shape(self, label, folder, round_, loc, rot, scale, colour_lin, dust=0.0, echo=False, sheet=False):
        a = self.actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc),
                                               unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
        if a is None:
            warn(f"could not spawn {label}")
            return None
        a.set_actor_label(label)
        a.set_folder_path(folder)
        comp = a.static_mesh_component
        comp.set_static_mesh(self.cyl if round_ else self.cube)
        comp.set_material(0, self.mat)
        a.set_actor_scale3d(unreal.Vector(*scale))
        for i, v in enumerate(colour_lin):
            set_cpd(comp, CPD_COLOR + i, v)
        set_cpd(comp, CPD_DUST, dust)
        set_cpd(comp, CPD_ECHO, 1.0 if echo else 0.0)
        set_cpd(comp, CPD_SHEET, 1.0 if sheet else 0.0)
        self.count += 1
        return a

    def light(self, label, folder, loc, intensity, radius, colour="#FFC98A"):
        a = self.actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(*loc))
        if a is None:
            return
        a.set_actor_label(label)
        a.set_folder_path(folder)
        lc = a.point_light_component
        lc.set_intensity(intensity)
        lc.set_attenuation_radius(radius)
        r, g, b = srgb(colour)
        lc.set_light_color(unreal.LinearColor(r, g, b, 1.0))


def build_look(b, li, look, rooms, sizes):
    data = load_proof(look)
    params = data["params"]
    lights = params.get("Lights", 1.0)
    folder = f"Interiors/{look}"
    lit = 0
    for kind, r, fl, (x, y, z), scale in shell(rooms):
        ox, oy = offset(li, fl)
        palette = FLOOR_COLOUR if kind == "floor" else WALL_COLOUR
        b.shape(f"{look}_{r['id']}_{kind}", folder + "/Shell", False, (x + ox, y + oy, z), (0, 0, 0), scale,
                aged(palette.get(r["kind"], "#C8B89A"), params), dust=params.get("Dust", 0.0) * 0.6)
    by_id = {r["id"]: r for r in rooms}
    hidden = 0
    for i, p in enumerate(data["placements"]):
        if p["room"] in by_id and on_cut_wall(p, by_id[p["room"]]):
            hidden += 1
            continue
        size = sizes.get(p["prop"])
        if size is None:
            warn(f"{look}: unknown prop {p['prop']}")
            continue
        ox, oy = offset(li, p["floor"])
        label = f"{look}_{p.get('slot') or p.get('rule') or p['kind']}_{i:03d}_{p['prop']}"
        sm = b.prop_mesh(p["prop"])
        if sm is not None:
            loc, rot, _ = mesh_transform(p, size)
            b.mesh(label, f"{folder}/{p['kind']}", sm, (loc[0] + ox, loc[1] + oy, loc[2]), rot, params,
                   dust=p.get("dust", 0.0), echo=p.get("echo", False), sheet=p.get("covered", False))
        else:
            loc, rot, scale = box_transform(p, size)
            hexc = RECORD_COLOUR if p["kind"] == "record" else PALETTE.get(p["group"], "#9A8A74")
            b.shape(label, f"{folder}/{p['kind']}", p["group"] in ROUND, (loc[0] + ox, loc[1] + oy, loc[2]), rot,
                    scale, aged(hexc, params), dust=p.get("dust", 0.0), echo=p.get("echo", False),
                    sheet=p.get("covered", False))
        if lamp_on(p, lights) and not p.get("tilt"):
            h = size[2]
            z = p["z"] + (h * 0.8 if p["group"] != "ceiling_light" else -10.0)
            loc = (p["x"], p["y"], z)
            b.light(f"{look}_lamp_{i:03d}", folder + "/Lights", (loc[0] + ox, loc[1] + oy, z),
                    intensity=6.0 if p["group"] == "ceiling_light" else 3.0, radius=450.0)
            lit += 1
    log(f"{look}: {len(data['placements'])} placements ({hidden} on cut walls hidden), {lit} lamps lit, "
        f"{b.mesh_count} INT-02 meshes so far, params {params}")


def build_lighting():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 2000),
                                        unreal.Rotator(roll=0, pitch=-38, yaw=-135))
    if sun is not None:
        sun.set_actor_label("INT_Sun")
        sun.light_component.set_intensity(SUN_LUX)
        r, g, b = srgb("#FFE2B8")
        sun.light_component.set_light_color(unreal.LinearColor(r, g, b, 1.0))
        for prop in ("atmosphere_sun_light", "b_atmosphere_sun_light"):
            try:
                sun.light_component.set_editor_property(prop, True)
                break
            except Exception:  # noqa: BLE001
                continue
    for cls, label in ((getattr(unreal, "SkyAtmosphere", None), "INT_Sky"),
                       (getattr(unreal, "SkyLight", None), "INT_SkyLight"),
                       (getattr(unreal, "ExponentialHeightFog", None), "INT_Fog")):
        if cls is None:
            continue
        a = actors.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0))
        if a is not None:
            a.set_actor_label(label)
            if label == "INT_SkyLight":
                # First PC run: shadows were pitch black. Use the engine's daylight cubemap so
                # shade gets fill light even where the real-time sky capture doesn't update.
                lc = a.light_component
                cube = unreal.EditorAssetLibrary.load_asset(SKY_CUBEMAP)
                try:
                    if cube is not None:
                        lc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
                        lc.set_editor_property("cubemap", cube)
                    else:
                        warn(f"{SKY_CUBEMAP} missing: real-time sky capture instead")
                        lc.set_editor_property("real_time_capture", True)
                    lc.set_intensity(SKY_INTENSITY)
                    lc.recapture_sky()
                except Exception as ex:  # noqa: BLE001
                    warn(f"sky light: {ex}")
    ppv_cls = getattr(unreal, "PostProcessVolume", None)
    if ppv_cls is not None:
        ppv = actors.spawn_actor_from_class(ppv_cls, unreal.Vector(0, 0, 0))
        if ppv is not None:
            ppv.set_actor_label("INT_PostProcess")
            try:
                ppv.set_editor_property("unbound", True)
            except Exception as ex:  # noqa: BLE001
                warn(f"post process volume unbound: {ex}")
            ppv.set_editor_property("settings", apply_exposure(ppv.get_editor_property("settings")))
    else:
        warn("no PostProcessVolume class: auto exposure stays")
    ground = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
        unreal.StaticMeshActor, unreal.Vector(COLUMN_CM, ROW_CM / 2.0, -2.0))
    if ground is not None:
        ground.set_actor_label("INT_Ground")
        ground.static_mesh_component.set_static_mesh(unreal.EditorAssetLibrary.load_asset(CUBE))
        ground.set_actor_scale3d(unreal.Vector(60, 40, 0.04))


def apply_exposure(settings):
    """Manual exposure on a PostProcessSettings struct (returned: Python gets a copy)."""
    for name, value in exposure_overrides():
        try:
            if name == "auto_exposure_method":
                value = getattr(unreal.AutoExposureMethod, value)
            settings.set_editor_property(name, value)
        except Exception as ex:  # noqa: BLE001
            warn(f"post process {name}: {ex}")
    return settings


def render(views, out_dir):
    """One scene capture actor and render target per view (first PC run: reusing one gave
    11 identical images), each captured twice so temporal effects settle, then exported."""
    os.makedirs(out_dir, exist_ok=True)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    shots = []
    for view in views:
        loc, rot = camera(view)
        rt = unreal.RenderingLibrary.create_render_target2d(world, 1920, 1080,
                                                            unreal.TextureRenderTargetFormat.RTF_RGBA8)
        cap = actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*loc),
                                            unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
        if cap is None or rt is None:
            warn(f"{view[0]}: no capture actor or render target")
            continue
        comp = cap.capture_component2d
        comp.set_editor_property("texture_target", rt)
        comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
        comp.set_editor_property("capture_every_frame", False)
        comp.set_editor_property("capture_on_movement", False)
        comp.set_editor_property("fov_angle", float(view[9]))
        try:
            comp.set_editor_property("post_process_settings", apply_exposure(comp.get_editor_property("post_process_settings")))
            comp.set_editor_property("post_process_blend_weight", 1.0)
        except Exception as ex:  # noqa: BLE001
            warn(f"{view[0]}: capture post process: {ex}")
        comp.set_world_location_and_rotation(unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]),
                                             False, True)
        got = comp.get_world_location()
        if abs(got.x - loc[0]) > 1 or abs(got.y - loc[1]) > 1 or abs(got.z - loc[2]) > 1:
            warn(f"{view[0]}: capture at {got}, wanted {loc}")
        comp.capture_scene()
        comp.capture_scene()
        name = view[0] + ".png"
        unreal.RenderingLibrary.export_render_target(world, rt, out_dir, name)
        path = os.path.join(out_dir, name)
        shots.append(path)
        print(f"ITH_INT_SHOT {view[0]} {path} cam {tuple(round(c) for c in loc)}")
        log(f"ITH_INT_SHOT {view[0]} {path} cam {tuple(round(c) for c in loc)}")
        actors.destroy_actor(cap)
    return shots


def main():
    rooms = [r for r in read_csv("rooms.csv") if r["house"] == "house_a"]
    sizes = prop_sizes()
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    ensure_dir(CONTENT + "/Levels")
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL):
        les.load_level(LEVEL)
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        for a in actors.get_all_level_actors():
            if a.get_actor_label().startswith(LOOKS + ("INT_",)):
                actors.destroy_actor(a)
    else:
        les.new_level(LEVEL)
    mat = make_material()
    b = Builder(mat)
    build_lighting()
    for li, look in enumerate(LOOKS):
        build_look(b, li, look, rooms, sizes)
    les.save_current_level()
    log(f"{LEVEL}: {b.count} shapes")
    out = os.path.join(os.environ.get("ITH_RUNNER_OUT") or os.path.join(REPO, "Saved"), "Interiors")
    shots = render(VIEWS, out)
    print(f"ITH_INT_HOUSE_DONE {len(shots)}")
    log(f"ITH_INT_HOUSE_DONE {len(shots)}")


if __name__ == "__main__" and unreal is not None:
    main()
