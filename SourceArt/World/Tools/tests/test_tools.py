"""Tests for the It's History world-art tools (stdlib unittest + numpy + Pillow).

    python3 -m unittest discover SourceArt/World/Tools/tests
    (python3 -m pytest SourceArt/World/Tools/tests also works if pytest is installed)
"""
from __future__ import annotations

import importlib
import json
import math
import os
import py_compile
import shutil
import struct
import sys
sys.dont_write_bytecode = True  # importing Game/Scripts must not leave __pycache__ in the repo
import tempfile
import types
import unittest

import numpy as np
from PIL import Image

TESTS = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(TESTS)
WORLDART = os.path.dirname(TOOLS)
DATA = os.path.join(WORLDART, "..", "..", "Data", "World")
EDITOR = os.path.join(WORLDART, "Editor")
sys.path.insert(0, TOOLS)

import kitgen  # noqa: E402
import lutgen  # noqa: E402


def load(name):
    if name == "kit.json":  # merged with its module_files, as every consumer sees it
        return kitgen.load_kit(os.path.join(DATA, name))
    with open(os.path.join(DATA, name), "r", encoding="utf-8") as f:
        return json.load(f)


# ---------------------------------------------------------------------------
# tiny glb validator
# ---------------------------------------------------------------------------
COMP = {5126: ("<f4", 4), 5125: ("<u4", 4), 5123: ("<u2", 2), 5121: ("<u1", 1)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def validate_glb(path):
    """Structural glb 2.0 check. Returns (doc, {prim_index: arrays}). Raises AssertionError."""
    with open(path, "rb") as f:
        data = f.read()
    assert len(data) >= 28, "file too short"
    magic, version, length = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67, "bad magic"
    assert version == 2, "bad version"
    assert length == len(data), "header length != file size"
    jlen, jtype = struct.unpack_from("<II", data, 12)
    assert jtype == 0x4E4F534A, "first chunk is not JSON"
    assert jlen % 4 == 0, "JSON chunk not 4-byte aligned"
    doc = json.loads(data[20:20 + jlen].decode("utf-8"))
    off = 20 + jlen
    blen, btype = struct.unpack_from("<II", data, off)
    assert btype == 0x004E4942, "second chunk is not BIN"
    assert blen % 4 == 0, "BIN chunk not aligned"
    assert off + 8 + blen == len(data), "trailing bytes"
    binary = data[off + 8:]
    assert doc["asset"]["version"] == "2.0"
    assert doc["buffers"][0]["byteLength"] <= blen
    for v in doc["bufferViews"]:
        assert v["buffer"] == 0
        assert v.get("byteOffset", 0) % 4 == 0
        assert v.get("byteOffset", 0) + v["byteLength"] <= doc["buffers"][0]["byteLength"]

    def arr(i):
        acc = doc["accessors"][i]
        view = doc["bufferViews"][acc["bufferView"]]
        dt, size = COMP[acc["componentType"]]
        n = NCOMP[acc["type"]]
        need = acc.get("byteOffset", 0) + acc["count"] * n * size
        assert need <= view["byteLength"], f"accessor {i} overruns its bufferView"
        a = np.frombuffer(binary, dtype=dt, count=acc["count"] * n,
                          offset=view.get("byteOffset", 0) + acc.get("byteOffset", 0))
        a = a.reshape(acc["count"], n) if n > 1 else a
        if "min" in acc:
            np.testing.assert_allclose(np.atleast_2d(a).min(axis=0) if n > 1 else [a.min()], acc["min"], atol=1e-6)
            np.testing.assert_allclose(np.atleast_2d(a).max(axis=0) if n > 1 else [a.max()], acc["max"], atol=1e-6)
        return a

    out = {}
    for mesh in doc["meshes"]:
        for pi, prim in enumerate(mesh["primitives"]):
            assert prim.get("mode", 4) == 4
            at = prim["attributes"]
            for key in ("POSITION", "NORMAL", "TEXCOORD_0", "COLOR_0"):
                assert key in at, f"missing {key}"
            pos = arr(at["POSITION"])
            assert "min" in doc["accessors"][at["POSITION"]], "POSITION needs min/max"
            nrm = arr(at["NORMAL"])
            uv = arr(at["TEXCOORD_0"])
            col = arr(at["COLOR_0"])
            idx = arr(prim["indices"])
            counts = {len(pos), len(nrm), len(uv), len(col)}
            assert len(counts) == 1, "attribute counts differ"
            assert len(idx) % 3 == 0
            assert idx.max() < len(pos), "index out of range"
            np.testing.assert_allclose(np.linalg.norm(nrm, axis=1), 1.0, atol=1e-4)
            assert np.all(np.isfinite(pos))
            # CCW winding around the stored normal (glTF front faces)
            tri = pos[idx.reshape(-1, 3)].astype(np.float64)
            cr = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
            fn = nrm[idx.reshape(-1, 3)][:, 0]
            assert np.all(np.einsum("ij,ij->i", cr, fn) > 0), "triangle winding disagrees with normal"
            out[pi] = dict(pos=pos, nrm=nrm, uv=uv, col=col, idx=idx,
                           material=doc["materials"][prim["material"]]["name"])
    return doc, out


class ModuleFilesTests(unittest.TestCase):
    """kit.json's module_files merge cleanly: unique ids, known slots, and a real builder for each piece."""

    def test_merged_kit(self):
        kit = load("kit.json")
        ids = [m["id"] for m in kit["modules"]]
        self.assertEqual(len(ids), len(set(ids)), "duplicate module id across kit files")
        for fname in kit.get("module_files", []):
            for m in load(fname).get("modules", []):
                self.assertIn(m["id"], kitgen.BUILDERS, f"{fname}: {m['id']} has no builder in kit_*.py")
                for s in m["slots"]:
                    self.assertIn(s, kit["material_slots"], f"{m['id']}: unknown slot {s}")


class BuildCatalogKitTests(unittest.TestCase):
    """Every "TBD:" kit_module in Build's Data/Build/catalog.csv exists in the merged kit with the
    catalog footprint, has a builder, and generates valid glbs (base, variants, survivor remnants)."""
    CATALOG = os.path.join(WORLDART, "..", "..", "Data", "Build", "catalog.csv")
    YARD_CELL, FURN_UNIT = 300, 50

    @classmethod
    def setUpClass(cls):
        import csv
        with open(cls.CATALOG, encoding="utf-8") as f:
            rows = [ln for ln in f if ln.strip() and not ln.startswith("#")]
        cls.rows = list(csv.DictReader(rows))
        cls.kit = load("kit.json")
        cls.mods = {m["id"]: m for m in cls.kit["modules"]}
        # BLD-04 dropped the "TBD:" prefixes: the rows checked here are the ones that were TBD, i.e. those
        # naming a build-and-buy module (a kit module carrying a 'catalog' list); kept as "TBD:<id>" below.
        build_ids = {m["id"] for m in cls.kit["modules"] if m.get("catalog")}
        cls.tbd = []
        for r in cls.rows:
            mid = r["kit_module"][4:] if r["kit_module"].startswith("TBD:") else r["kit_module"]
            if r["kit_module"].startswith("TBD:") or mid in build_ids:
                cls.tbd.append(dict(r, kit_module="TBD:" + mid))

    def expected_size(self, row, mod):
        unit = self.FURN_UNIT if row["category"] == "Furniture" else self.YARD_CELL
        size = mod["size"]
        var = mod.get("catalog_variant", {}).get(row["id"])
        if var:
            size = mod["variant_sizes"][var]
        return int(row["d"]) * unit, int(row["w"]) * unit, size

    def test_catalog_modules_exist_with_footprint(self):
        self.assertTrue(self.tbd, "catalog has no TBD modules?")
        for row in self.tbd:
            mid = row["kit_module"][4:]
            with self.subTest(piece=row["id"], module=mid):
                self.assertIn(mid, self.mods, "catalog names a module the kit lacks")
                self.assertIn(mid, kitgen.BUILDERS)
                mod = self.mods[mid]
                self.assertIn(row["id"], mod.get("catalog", []), "kit_build.json 'catalog' must list the piece")
                x, y, size = self.expected_size(row, mod)
                # edge pieces (fence-like) and wall-mounted pieces: X is a thickness, not a footprint
                if mod.get("mount") not in ("edge", "wall"):
                    self.assertEqual(size[0], x, "X (catalog d)")
                self.assertEqual(size[1], y, "Y (catalog w)")
                if row["survivor"] == "1":
                    self.assertTrue(any(v.endswith("remnant") for v in mod.get("variants", [])),
                                    "survivor needs a remnant variant")

    def test_catalog_modules_generate(self):
        tol = float(self.kit["grid"]["bevel"]) * 2
        tmp = tempfile.mkdtemp(prefix="ith_build_")
        try:
            for mid in sorted({r["kit_module"][4:] for r in self.tbd}):
                mod = self.mods[mid]
                for var in [None] + list(mod.get("variants", [])):
                    name = mid if var is None else kitgen.variant_mesh_name(mid, var)
                    with self.subTest(mesh=name):
                        m = kitgen.build_module(mod, var if var else (mod.get("variants") or [None])[0])
                        path = os.path.join(tmp, name + ".glb")
                        kitgen.write_glb(m, path)
                        doc, prims = validate_glb(path)
                        ue = kitgen.gltf_to_ue_points(
                            np.concatenate([p["pos"] for p in prims.values()]).astype(np.float64))
                        lo, hi = ue.min(axis=0), ue.max(axis=0)
                        size = np.array(mod.get("variant_sizes", {}).get(var, mod["size"]), dtype=float)
                        self.assertTrue(np.all(lo >= -0.01) and np.all(hi <= size + 0.01), (lo, hi, size))
                        slots = [mt["name"] for mt in doc["materials"]]
                        self.assertTrue(set(slots) <= set(mod["slots"]), slots)
                        if var is None or var in mod.get("variant_sizes", {}) and not var.endswith("remnant"):
                            np.testing.assert_allclose(lo, 0.0, atol=0.01)
                            np.testing.assert_allclose(hi, size, atol=tol)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_new_slots_have_materials(self):
        for slot in ("Floor", "Wood", "Fabric", "Foliage", "Water", "Decal"):
            self.assertIn(slot, self.kit["material_slots"])
            self.assertIn(slot, kitgen.SLOT_PREVIEW)


class KitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp(prefix="ith_kit_")
        cls.kit = load("kit.json")
        cls.manifest = kitgen.generate(os.path.join(DATA, "kit.json"), os.path.join(DATA, "art_tokens.json"),
                                       cls.tmp, verbose=False)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def test_every_module_generates(self):
        names = {e["name"] for e in self.manifest["meshes"]}
        for m in self.kit["modules"]:
            self.assertIn(m["id"], names)
            self.assertTrue(os.path.exists(os.path.join(self.tmp, m["id"] + ".glb")))
            for v in m.get("variants", []):
                self.assertIn(kitgen.variant_mesh_name(m["id"], v), names)

    def test_glb_valid_bounds_pivot_slots(self):
        mods = {m["id"]: m for m in self.kit["modules"]}
        bevel_tol = float(self.kit["grid"]["bevel"]) * 2  # 8 cm on roofs/trims
        for e in self.manifest["meshes"]:
            with self.subTest(mesh=e["name"]):
                doc, prims = validate_glb(os.path.join(self.tmp, e["file"]))
                mod = mods[e["module"]]
                size = np.array(mod["size"], dtype=float)
                allpos = np.concatenate([p["pos"] for p in prims.values()]).astype(np.float64)
                ue = kitgen.gltf_to_ue_points(allpos)
                lo, hi = ue.min(axis=0), ue.max(axis=0)
                # never outside the module box (float32 slack)
                self.assertTrue(np.all(lo >= -0.01), f"below pivot: {lo}")
                self.assertTrue(np.all(hi <= size + 0.01), f"outside size: {hi} > {size}")
                slots = [p["material"] for p in prims.values()]
                self.assertEqual(len(slots), len(set(slots)), "one primitive per slot")
                self.assertEqual([m["name"] for m in doc["materials"]], slots)
                if e["variant"] is None or e["name"] == mod["id"]:
                    # base mesh: exact slots, pivot at the corner, full size
                    self.assertEqual(slots, mod["slots"])
                    np.testing.assert_allclose(lo, 0.0, atol=bevel_tol)
                    np.testing.assert_allclose(hi, size, atol=bevel_tol)
                    np.testing.assert_allclose(lo, 0.0, atol=0.01)  # pivot exactly at the corner
                else:
                    self.assertTrue(set(slots) <= set(mod["slots"]), f"variant slots {slots}")
                for p in prims.values():
                    self.assertTrue(set(np.unique(p["col"][:, 0])) <= {0.0, 1.0})
                    self.assertTrue(np.all((p["col"][:, 1] >= 0) & (p["col"][:, 1] <= 1)))

    def test_edge_faces_present(self):
        for e in self.manifest["meshes"]:
            if e["variant"] not in (None,) and e["name"] != e["module"]:
                continue
            _, prims = validate_glb(os.path.join(self.tmp, e["file"]))
            self.assertTrue(any((p["col"][:, 0] > 0.5).any() for p in prims.values()),
                            f"{e['name']} has no chamfer faces")

    def test_axis_conversion(self):
        p = np.array([[100.0, 200.0, 300.0]])
        g = kitgen.ue_to_gltf_points(p)
        np.testing.assert_allclose(g, [[1.0, 3.0, 2.0]])  # UE Z up -> glTF Y up
        np.testing.assert_allclose(kitgen.gltf_to_ue_points(g), p)
        # mirror => handedness flip
        M = np.eye(3)[[0, 2, 1]]
        self.assertAlmostEqual(np.linalg.det(M), -1.0)

    def test_uv_world_scale(self):
        # Solid wall face (+X) spans Y 0..300 -> U range 3.0 (1 UV = 100 cm)
        _, prims = validate_glb(os.path.join(self.tmp, "SM_Wall_Solid_1x1.glb"))
        wall = [p for p in prims.values() if p["material"] == "Wall"][0]
        self.assertAlmostEqual(float(wall["uv"][:, 0].max() - wall["uv"][:, 0].min()), 3.0, places=3)


class LutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp(prefix="ith_lut_")
        cls.man = lutgen.generate(os.path.join(DATA, "grades.json"), os.path.join(DATA, "art_tokens.json"),
                                  cls.tmp, verbose=False)
        cls.grades = lutgen.resolve_grades(load("grades.json"))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def png(self, gid):
        with Image.open(os.path.join(self.tmp, f"LUT_ITH_{gid}.png")) as im:
            return np.asarray(im.convert("RGB"))

    def test_outputs_exist(self):
        ids = [g["id"] for g in self.grades]
        self.assertEqual(ids[0], "neutral")
        self.assertIn("echo", ids)
        for gid in ids:
            with Image.open(os.path.join(self.tmp, f"LUT_ITH_{gid}.png")) as img:
                self.assertEqual(img.size, (256, 16))
            with open(os.path.join(self.tmp, f"PP_ITH_{gid}.json"), encoding="utf-8") as f:
                side = json.load(f)
            for key in ("VignetteIntensity", "FilmGrainIntensity", "ColorGradingLUT"):
                self.assertIn(key, side["settings"])
        self.assertTrue(os.path.exists(os.path.join(self.tmp, "grade_preview.png")))

    def test_neutral_is_identity(self):
        img = self.png("neutral").astype(np.float64) / 255.0
        ideal = lutgen.neutral_lut_coords()
        self.assertLessEqual(np.abs(img - ideal).max(), 1.0 / 255.0 + 1e-9)
        # and through trilinear lookup
        rng = np.random.default_rng(1)
        x = rng.random((500, 3))
        y = lutgen.apply_lut(x, self.png("neutral"))
        self.assertLessEqual(np.abs(y - x).max(), 1.0 / 255.0 + 1e-9)

    def test_layout_matches_ue(self):
        img = self.png("neutral")
        self.assertEqual(tuple(img[0, 0]), (0, 0, 0))
        self.assertEqual(tuple(img[0, 15]), (255, 0, 0))     # red across a slice
        self.assertEqual(tuple(img[15, 0]), (0, 255, 0))     # green down
        self.assertEqual(tuple(img[0, 240]), (0, 0, 255))    # blue = slice
        self.assertEqual(tuple(img[15, 255]), (255, 255, 255))

    def test_grades_monotonic_per_channel(self):
        t = np.linspace(0, 1, 64)
        rng = np.random.default_rng(7)
        for g in self.grades:
            with self.subTest(grade=g["id"]):
                grey = lutgen.apply_grade(np.stack([t, t, t], -1), g)
                # Along the grey axis all inputs move together; once one channel
                # clips at white, saturation can pull another back by a hair.
                # Allow half an 8-bit code value there (strict per-channel below).
                self.assertTrue(np.all(np.diff(grey, axis=0) >= -0.5 / 255), "grey ramp not monotonic")
                for ch in range(3):
                    for _ in range(20):
                        base = rng.random(3)
                        pts = np.repeat(base[None], len(t), 0)
                        pts[:, ch] = t
                        out = lutgen.apply_grade(pts, g)[:, ch]
                        self.assertTrue(np.all(np.diff(out) >= -1e-6), f"channel {ch} not monotonic at {base}")
                # the quantised LUT too, along each axis
                cube = lutgen.lut_to_cube(self.png(g["id"]))  # [b, g, r]
                self.assertTrue(np.all(np.diff(cube[..., 0], axis=2) >= -1 / 255 - 1e-9))
                self.assertTrue(np.all(np.diff(cube[..., 1], axis=1) >= -1 / 255 - 1e-9))
                self.assertTrue(np.all(np.diff(cube[..., 2], axis=0) >= -1 / 255 - 1e-9))

    def test_white_balance_direction(self):
        warm = lutgen.white_balance_gains(5000)
        cool = lutgen.white_balance_gains(8000)
        self.assertGreater(warm[0], warm[2])
        self.assertGreater(cool[2], cool[0])
        np.testing.assert_allclose(lutgen.white_balance_gains(6500), 1.0)


class WearTableTests(unittest.TestCase):
    def test_covers_0_to_100_without_gaps(self):
        st = load("wear_stages.json")["stages"]
        self.assertEqual(st[0]["wear_min"], 0)
        self.assertEqual(st[-1]["wear_max"], 100)
        for a, b in zip(st, st[1:]):
            self.assertEqual(a["wear_max"], b["wear_min"], f"gap/overlap between {a['id']} and {b['id']}")
            self.assertLess(a["wear_min"], a["wear_max"])


# ---------------------------------------------------------------------------
# Editor scripts with a stub `unreal`
# ---------------------------------------------------------------------------
class _Anything:
    """Permissive stand-in for any unreal attribute/class/call."""

    def __init__(self, *a, **k):
        pass

    def __getattr__(self, name):
        return _Anything()

    def __call__(self, *a, **k):
        return _Anything()

    def __iter__(self):
        return iter(())

    def __bool__(self):
        return False


def make_unreal_stub():
    mod = types.ModuleType("unreal")
    mod.__getattr__ = lambda name: _Anything  # PEP 562
    mod.log = mod.log_warning = mod.log_error = lambda *a, **k: None
    return mod


class EditorScriptTests(unittest.TestCase):
    SCRIPTS = ["ith_common.py", "ith_import_kit.py", "ith_make_materials.py", "ith_import_luts.py", "ith_set_wear.py"]

    def test_compile(self):
        for s in self.SCRIPTS:
            with self.subTest(script=s):
                py_compile.compile(os.path.join(EDITOR, s), doraise=True,
                                   cfile=os.path.join(tempfile.gettempdir(), s + "c"))

    def test_marked_untested(self):
        for s in self.SCRIPTS:
            with open(os.path.join(EDITOR, s), encoding="utf-8") as f:
                self.assertIn("UNTESTED IN UE", f.read())

    def test_import_with_stub_and_pure_helpers(self):
        saved = sys.modules.get("unreal")
        sys.modules["unreal"] = make_unreal_stub()
        sys.path.insert(0, EDITOR)
        try:
            mods = {}
            for s in self.SCRIPTS:
                name = s[:-3]
                sys.modules.pop(name, None)
                mods[name] = importlib.import_module(name)
            C = mods["ith_common"]
            self.assertEqual(C.wear_from_condition(100), 0)
            self.assertEqual(C.wear_from_condition(35), 65)
            self.assertEqual(C.wear_from_condition(150), 0)
            self.assertEqual(C.wear_stage(0)["id"], "new")
            self.assertEqual(C.wear_stage(79.9)["id"], "derelict")
            self.assertEqual(C.wear_stage(80)["id"], "ruin")      # [min,max): an edge is the higher stage
            self.assertEqual(C.wear_stage(5)["id"], "kept")       # ihb::wearStage(950) == "kept"
            self.assertEqual(C.wear_stage(95)["id"], "empty_lot")
            self.assertEqual(C.wear_stage(100)["id"], "empty_lot")
            for w in range(0, 101):
                C.wear_stage(w)
            r, g, b = C.srgb_hex_to_linear("#FFFFFF")
            self.assertAlmostEqual(r, 1.0)
            self.assertTrue(os.path.isdir(C.DATA_DIR))
            plans = mods["ith_make_materials"].plan_instances(load("kit.json"), load("art_tokens.json"))
            names = [p["name"] for p in plans]
            self.assertEqual(len(names), len(set(names)))
            for slot in load("kit.json")["material_slots"]:
                self.assertIn(f"MI_ITH_{slot}", names)
        finally:
            sys.path.remove(EDITOR)
            for s in self.SCRIPTS:
                sys.modules.pop(s[:-3], None)
            if saved is None:
                sys.modules.pop("unreal", None)
            else:
                sys.modules["unreal"] = saved



class KitFitTests(unittest.TestCase):
    """Every recipe's body + deepest front extra + 50 cm yard fits the engine's lot footprint."""
    FRONT_DEPTH = {"SM_Porch_1x1": 200, "SM_Portico": 240, "SM_Awning_1x1": 120, "SM_Steps_1x1": 120}
    YARD = 50

    def test_recipes_fit_lots(self):
        with open(os.path.join(DATA, "kit.json")) as f:
            kit = json.load(f)
        cell = kit["grid"]["cell"]
        lots = kit["assembly"]["lot_footprints_cm"]
        kinds = dict(kit["assembly"]["sim_kind_to_recipe"])
        pairs = []
        for kind, rec in kinds.items():
            if isinstance(rec, dict):
                pairs += [(kind, r) for r in sorted(set(rec.values()))]
            else:
                pairs.append((kind, rec))
        for kind, name in pairs:
            with self.subTest(kind=kind, recipe=name):
                rec = kit["recipes"][name]
                deep, wide = rec["footprint"]
                front = max([self.FRONT_DEPTH.get(e, 0) for e in rec.get("extras", [])] + [0])
                lot_x, lot_y = lots[kind]
                self.assertLessEqual(wide * cell + 2 * self.YARD, lot_x)
                self.assertLessEqual(deep * cell + front + 2 * self.YARD, lot_y)

    def test_grade_bands_cover_sim_gaps(self):
        with open(os.path.join(DATA, "grades.json")) as f:
            g = json.load(f)
        for years in range(2, 81):
            hits = [x["id"] for x in g["grades"] if x["gap_years"][0] <= years <= x["gap_years"][1]]
            self.assertEqual(len(hits), 1, (years, hits))


class HouseScriptTests(unittest.TestCase):
    """Game/Scripts/ith_world_house.py (runner script for the Wear proof): layout stays in the lot."""

    def test_house_layout_in_lot_and_materials_exist(self):
        import math
        repo = os.path.abspath(os.path.join(WORLDART, "..", ".."))
        script = os.path.join(repo, "Game", "Scripts", "ith_world_house.py")
        py_compile.compile(script, doraise=True, cfile=os.path.join(tempfile.gettempdir(), "ith_world_house.pyc"))
        saved = sys.modules.get("unreal")
        sys.modules["unreal"] = make_unreal_stub()
        sys.path[:0] = [EDITOR, os.path.dirname(script)]
        try:
            for n in ("ith_common", "ith_make_materials", "ith_world_house"):
                sys.modules.pop(n, None)
            C = importlib.import_module("ith_common")
            M = importlib.import_module("ith_make_materials")
            H = importlib.import_module("ith_world_house")
            kit = {m["id"]: m for m in C.load_data("kit")["modules"]}
            names = {p["name"] for p in M.plan_instances(C.load_data("kit"), C.load_data("art_tokens"))}
            lot = C.load_data("kit")["assembly"]["lot_footprints_cm"]["House"]
            for part, mesh, (x, y, z), yaw, (sx, sy, sz) in H.house_layout():
                with self.subTest(part=part):
                    self.assertIn(mesh, kit)
                    X, Y = kit[mesh]["size"][0] * sx, kit[mesh]["size"][1] * sy
                    a = math.radians(yaw)
                    for cx in (0, X):
                        for cy in (0, Y):
                            px = x + cx * math.cos(a) - cy * math.sin(a)
                            py = y + cx * math.sin(a) + cy * math.cos(a)
                            self.assertLessEqual(abs(px), lot[0] / 2 + 0.01)
                            self.assertLessEqual(abs(py), lot[1] / 2 + 0.01)
                    for slot in kit[mesh]["slots"]:
                        self.assertIn(H.part_material(part, slot), names)
            # the house run imports only the building kit (not build/street/interior families)
            base = set(H.base_kit_ids())
            self.assertTrue({m for _, m, *_ in H.house_layout()} <= base)
            self.assertNotIn("SM_Pool", base)
            # street ground instances pick M_ITH_Ground's asphalt / sidewalk layers
            plans = {p["name"]: p for p in M.plan_instances(C.load_data("kit"), C.load_data("art_tokens"))}
            self.assertEqual(C.LAYER_INDEX[plans["MI_ITH_Ground_Street_Asphalt"]["layer"]], 1)
            self.assertEqual(C.LAYER_INDEX[plans["MI_ITH_Ground_Street_Sidewalk"]["layer"]], 2)
            self.assertEqual(C.LAYER_INDEX[plans["MI_ITH_Ground_Street_Curb"]["layer"]], 2)
        finally:
            sys.path.remove(EDITOR)
            sys.path.remove(os.path.dirname(script))
            if saved is not None:
                sys.modules["unreal"] = saved
            else:
                sys.modules.pop("unreal", None)


class StreetDressingTests(unittest.TestCase):
    """WLD-07: dressgen is deterministic, keeps props off carriageways, buildings and driveways, stays inside
    sidewalks, only uses kit modules, dresses Wren Street densely, and the editor plan works under the stub."""
    WREN_MIN_VISIBLE = 800     # placements visible at the preview state (upkeep 0.7, lot wear 15); 820 today
    WREN_MIN_PROPS = 170       # the same without curb/slab/manhole/drain surface pieces; 184 today

    @classmethod
    def setUpClass(cls):
        import dressgen
        cls.dg = dressgen
        cls.kit = load("kit.json")
        cls.doc = dressgen.generate("Wren Street", kit=cls.kit)
        cls.town = cls.doc["_town"]
        cls.mods = {m["id"]: m for m in cls.kit["modules"]}

    def _clean(self, doc):
        return json.dumps({k: v for k, v in doc.items() if k != "_town"}, sort_keys=True)

    def test_deterministic_in_process_and_across_hash_seeds(self):
        again = self.dg.generate("Wren Street", kit=self.kit)
        self.assertEqual(self._clean(self.doc), self._clean(again))
        import subprocess
        outs = []
        for seed in ("1", "977"):
            tmp = tempfile.mkdtemp(prefix="ith_dress_")
            try:
                env = dict(os.environ, PYTHONHASHSEED=seed, PYTHONDONTWRITEBYTECODE="1")
                subprocess.run([sys.executable, os.path.join(TOOLS, "dressgen.py"), "--out", tmp, "--no-png", "-q"],
                               check=True, env=env, stdout=subprocess.DEVNULL)
                with open(os.path.join(tmp, "wren_street.json"), "rb") as f:
                    outs.append(f.read())
            finally:
                shutil.rmtree(tmp, ignore_errors=True)
        self.assertEqual(outs[0], outs[1], "output depends on PYTHONHASHSEED")

    def test_modules_exist_in_kit(self):
        for p in self.doc["placements"]:
            m = self.mods.get(p["module"])
            self.assertIsNotNone(m, p["module"])
            vs = m.get("variants") or []
            names = {m["id"]} | {kitgen.variant_mesh_name(m["id"], v) for v in vs}
            self.assertIn(p["mesh"], names)
            if p.get("variant") is not None:
                self.assertIn(p["variant"], vs)
            self.assertEqual(len(p["location"]), 3)
            self.assertEqual(len(p["rotation"]), 3)

    def test_off_carriageways_buildings_and_driveways(self):
        dg, town = self.dg, self.town
        road_ok = {"parking": {"SM_Car_Sedan80s", "SM_Car_Wagon80s", "SM_Car_Pickup80s"},
                   "gutter": {"SM_StormDrain", "SM_TrafficCone", "SM_LeafPile"},
                   "roadway": {"SM_Manhole"}}
        for p in self.doc["placements"]:
            m = self.mods[p["module"]]
            if m.get("overhead"):
                continue
            sx, sy, _ = m["size"]
            b = m.get("base") or [0, 0, sx, sy]
            poly = dg.rect_corners(p["centre"][0], p["centre"][1], (b[2] - b[0]) * p["scale"][0] / 2.0,
                                   (b[3] - b[1]) * p["scale"][1] / 2.0, p["rotation"][1])
            with self.subTest(module=p["module"], rule=p["rule"], centre=p["centre"]):
                if p["zone"] in road_ok:
                    self.assertIn(p["module"], road_ok[p["zone"]])
                for q in dg.sample_points(poly):
                    if p["zone"] not in road_ok:
                        self.assertIsNone(town.in_carriageway(q), "on a carriageway")
                    self.assertIsNone(town.in_building(q), "inside a lot's building footprint")
                    if p["zone"] != "driveway":
                        self.assertIsNone(town.in_driveway(q), "on a driveway")

    def test_street_props_stay_on_their_sidewalk(self):
        for p in self.doc["placements"]:
            src = p["source"]
            if "edge" not in src or p["zone"] not in ("furniture", "frontage", "sidewalk", "curb"):
                continue
            e = next(x for x in self.town.edges if x["id"] == src["edge"])
            hw, sw = e["width"] / 2.0, float(e["sidewalk"])
            m = self.mods[p["module"]]
            b = m.get("base") or [0, 0, m["size"][0], m["size"][1]]
            poly = self.dg.rect_corners(p["centre"][0], p["centre"][1], (b[2] - b[0]) * p["scale"][0] / 2.0,
                                        (b[3] - b[1]) * p["scale"][1] / 2.0, p["rotation"][1])
            line = self.town.lines[e["id"]]
            for q in poly:
                d = abs(line.project(*q)[0])
                self.assertGreaterEqual(d, hw - 1.0, (p["module"], p["centre"]))
                self.assertLessEqual(d, hw + sw + 1.0, (p["module"], p["centre"]))

    def test_wren_street_is_dense(self):
        doc = self.doc
        vis = [p for p in doc["placements"] if self.dg.visible(p, 0.7, 15)]
        props = [p for p in vis if p["layer"] != "surface"]
        self.assertGreaterEqual(len(vis), self.WREN_MIN_VISIBLE)
        self.assertGreaterEqual(len(props), self.WREN_MIN_PROPS)
        have = {p["module"] for p in vis}
        for mid in ("SM_PostLamp_Acorn", "SM_StreetLight_Cobra", "SM_Hydrant", "SM_TrashCan", "SM_Bench",
                    "SM_Planter", "SM_NewsBox", "SM_Payphone", "SM_CollectionMailbox", "SM_BikeRack",
                    "SM_TrafficSignalMast", "SM_StreetNameSign", "SM_Curb", "SM_SidewalkSlab", "SM_Manhole",
                    "SM_StormDrain", "SM_Car_Sedan80s"):
            self.assertIn(mid, have)
        self.assertEqual(doc["scope"]["street"], "wren_street")

    def test_upkeep_bands(self):
        vis = lambda u, w, pred: sum(1 for p in self.doc["placements"] if self.dg.visible(p, u, w) and pred(p))
        litter = lambda p: p["layer"] == "clutter"
        cars = lambda p: p["layer"] == "parking"
        self.assertGreater(vis(0.15, 70, litter), vis(0.9, 5, litter))
        self.assertLess(vis(0.15, 70, cars), vis(0.9, 5, cars))
        tilted = [p for p in self.doc["placements"] if p["rule"].endswith(":tilted")]
        self.assertTrue(tilted, "low upkeep should lean some poles/signs")
        for p in tilted:
            self.assertTrue(abs(p["rotation"][0]) > 1 or abs(p["rotation"][2]) > 1)
            self.assertIsNotNone(p["show"]["upkeep"][1])

    def test_material_overrides_exist(self):
        saved = sys.modules.get("unreal")
        sys.modules["unreal"] = make_unreal_stub()
        sys.path.insert(0, EDITOR)
        try:
            for n in ("ith_common", "ith_make_materials"):
                sys.modules.pop(n, None)
            M = importlib.import_module("ith_make_materials")
            names = {p["name"] for p in M.plan_instances(self.kit, load("art_tokens.json"))}
            for m in load("kit_street.json")["modules"]:
                for slot, mi in m.get("materials", {}).items():
                    self.assertIn(slot, m["slots"], m["id"])
                    self.assertIn(mi, names, m["id"])
        finally:
            sys.path.remove(EDITOR)
            for n in ("ith_common", "ith_make_materials"):
                sys.modules.pop(n, None)
            if saved is None:
                sys.modules.pop("unreal", None)
            else:
                sys.modules["unreal"] = saved

    def test_editor_plan_under_stub(self):
        script = os.path.join(EDITOR, "ith_dress_street.py")
        py_compile.compile(script, doraise=True, cfile=os.path.join(tempfile.gettempdir(), "ith_dress_street.pyc"))
        with open(script, encoding="utf-8") as f:
            self.assertIn("UNTESTED IN UE", f.read())
        saved = sys.modules.get("unreal")
        sys.modules["unreal"] = make_unreal_stub()
        sys.path.insert(0, EDITOR)
        try:
            for n in ("ith_common", "ith_dress_street"):
                sys.modules.pop(n, None)
            D = importlib.import_module("ith_dress_street")
            doc = json.loads(self._clean(self.doc))
            plan = D.plan_spawn(doc, self.kit)
            n = sum(len(g["instances"]) for g in plan["groups"])
            self.assertEqual(n, self.doc["visible_at_preview"])
            meshes = [g["mesh"] for g in plan["groups"]]
            self.assertEqual(meshes, sorted(meshes))
            for g in plan["groups"]:
                self.assertTrue(g["asset"].startswith("/Game/ItsHistory/World/Kit/"))
                self.assertTrue(g["label"].startswith("ITH_Dress_wren_street_"))
                for inst in g["instances"]:
                    self.assertEqual(len(inst["custom"]), 3)
            low = D.plan_spawn(doc, self.kit, upkeep=0.1, lot_wear=80, skip_layers=["surface"])
            self.assertFalse(any(g["module"] in ("SM_Curb", "SM_SidewalkSlab") for g in low["groups"]))
            a = D.parse_args(["town", "upkeep=0.3", "wear=60", "skip=surface"])
            self.assertEqual((a["scope"], a["upkeep"], a["lot_wear"], a["skip"]), ("town", 0.3, 60.0, ["surface"]))
        finally:
            sys.path.remove(EDITOR)
            for n in ("ith_common", "ith_dress_street"):
                sys.modules.pop(n, None)
            if saved is None:
                sys.modules.pop("unreal", None)
            else:
                sys.modules["unreal"] = saved


class ScannedMastersTests(unittest.TestCase):
    """WLD-06: Megascans surfaces (Data/World/surfaces.json), the import planner and the scanned masters' node plan."""

    @classmethod
    def setUpClass(cls):
        cls.saved = sys.modules.get("unreal")
        sys.modules["unreal"] = make_unreal_stub()
        sys.path.insert(0, EDITOR)
        for n in ("ith_common", "ith_import_megascans", "ith_scanned_masters"):
            sys.modules.pop(n, None)
        cls.IM = importlib.import_module("ith_import_megascans")
        cls.SM = importlib.import_module("ith_scanned_masters")
        cls.S = load("surfaces.json")
        cls.full = {r: {m: {"path": f"/Game/Test/{spec['asset']}/T_{m}", "channel": None} for m in spec["maps"]}
                    for r, spec in cls.S["roles"].items()}

    @classmethod
    def tearDownClass(cls):
        sys.path.remove(EDITOR)
        for n in ("ith_common", "ith_import_megascans", "ith_scanned_masters"):
            sys.modules.pop(n, None)
        if cls.saved is None:
            sys.modules.pop("unreal", None)
        else:
            sys.modules["unreal"] = cls.saved

    def test_scripts_compile_and_marked(self):
        for s in ("ith_import_megascans.py", "ith_scanned_masters.py"):
            py_compile.compile(os.path.join(EDITOR, s), doraise=True, cfile=os.path.join(tempfile.gettempdir(), s + "c"))
            with open(os.path.join(EDITOR, s), encoding="utf-8") as f:
                self.assertIn("UNTESTED IN UE", f.read())

    def test_surfaces_cover_roles_and_licences(self):
        S = self.S
        with open(os.path.join(WORLDART, "LICENSES.md"), encoding="utf-8") as f:
            lic = f.read()
        rows = [l for l in lic.splitlines() if l.startswith("| Megascans:")]
        for slug, a in S["assets"].items():
            with self.subTest(asset=slug):
                self.assertTrue(any(f"Megascans: {a['name']} " in r and a["fab_uid"] in r for r in rows),
                                f"{a['name']} ({a['fab_uid']}) has no row in LICENSES.md")
                self.assertEqual(a["fab_url"], "https://www.fab.com/listings/" + a["fab_uid"])
        for role, spec in S["roles"].items():
            with self.subTest(role=role):
                a = S["assets"][spec["asset"]]
                self.assertEqual((spec["name"], spec["fab_uid"]), (a["name"], a["fab_uid"]))
                self.assertTrue(spec["maps"] and set(spec["maps"]) <= set(self.IM.MAPS))
                self.assertTrue(spec["fallback"] is None or spec["fallback"] in S["roles"])
                if a["kind"] == "surface":
                    self.assertGreater(spec["tile_cm"], 0)
        for m, spec in S["masters"].items():
            self.assertIn(m, self.SM.SCANNED_MASTERS)
            for r in spec["required"] + spec["optional"]:
                self.assertIn(r, S["roles"], f"{m} references unknown role {r}")
        # every listed Megascans asset feeds some role, and the roles named in the card are there
        self.assertEqual({r["asset"] for r in S["roles"].values()}, set(S["assets"]))
        for r in ("wall_paint_new", "wall_paint_peel", "wood_bare", "brick_new", "brick_worn", "concrete", "roof_shingle",
                  "metal_rust", "grime_leak_decal", "rain_streak_mask", "moss_soil", "lawn_kept", "soil", "asphalt"):
            self.assertIn(r, S["roles"])

    def test_zip_and_project_planning(self):
        IM, S = self.IM, self.S
        names = {"painted_wooden_facade_vdlmeh0_8k.zip": "PaintedWoodenFacade",
                 "painted_wooden_planks_x1_4k.zip": "PaintedWoodenPlanks",
                 "Painted-Planks-2K.zip": "PaintedPlanks",
                 "tileable_leakage_ab_4k.zip": "TileableLeakage", "leakage_ab_4k.zip": "Leakage",
                 "lawn_grass_q_2k.zip": "LawnGrass", "grass_lawn_q_2k.zip": "GrassLawn",
                 "mossy_soil_4k.zip": "MossySoil", "soil_4k.zip": "Soil", "dirty_sidewalk_tiles_4k.zip": "DirtySidewalkTiles",
                 "industrial_decal_leak_2_4k.zip": "IndustrialDecalLeak02", "unrelated_rock_4k.zip": None}
        for n, slug in names.items():
            self.assertEqual(IM.match_asset(n, S), slug, n)
        members = ["vdlmeh0_8K_Albedo.jpg", "vdlmeh0_8K_Normal.jpg", "vdlmeh0_8K_NormalBump.jpg", "vdlmeh0_8K_Roughness.jpg",
                   "vdlmeh0_8K_AO.jpg", "vdlmeh0_8K_Displacement.exr", "vdlmeh0_8K_Displacement.jpg", "vdlmeh0_8K_Cavity.jpg",
                   "vdlmeh0_8K_Gloss.jpg", "vdlmeh0_Preview.png", "vdlmeh0.json"]
        picked = IM.pick_members(members)
        self.assertEqual({k: v[0] for k, v in picked.items()},
                         {"BaseColor": "vdlmeh0_8K_Albedo.jpg", "Normal": "vdlmeh0_8K_Normal.jpg",
                          "Roughness": "vdlmeh0_8K_Roughness.jpg", "AO": "vdlmeh0_8K_AO.jpg",
                          "Height": "vdlmeh0_8K_Displacement.jpg", "Cavity": "vdlmeh0_8K_Cavity.jpg"})
        for n, m in (("x_BaseColor.png", "BaseColor"), ("x_Normal.png", "Normal"), ("x_Roughness.png", "Roughness"),
                     ("x_AO.png", "AO"), ("x_Displacement.png", "Height"), ("x_Opacity.png", "Opacity")):
            self.assertEqual(IM.classify_map(n), [(m, None, 3)], n)
        # texture settings: colour sRGB, normal map, masks linear + grayscale
        self.assertEqual(IM.texture_settings("BaseColor")["srgb"], True)
        n = IM.texture_settings("Normal")
        self.assertEqual((n["srgb"], n["compression"], n["flip_green"]), (False, "TC_NORMALMAP", True))
        self.assertFalse(IM.texture_settings("Normal", flip_green=False)["flip_green"])
        for m in ("Roughness", "AO", "Height", "Cavity", "Opacity"):
            st = IM.texture_settings(m)
            self.assertEqual((st["srgb"], st["compression"]), (False, "TC_GRAYSCALE"), m)
        self.assertEqual(IM.sampler_type_name("TC_NORMALMAP", False), "SAMPLERTYPE_NORMAL")
        self.assertEqual(IM.sampler_type_name("TC_GRAYSCALE", False), "SAMPLERTYPE_LINEAR_GRAYSCALE")
        self.assertEqual(IM.sampler_type_name("TC_MASKS", False, True), "SAMPLERTYPE_VIRTUAL_MASKS")
        self.assertEqual(IM.sampler_type_name("TC_DEFAULT", True), "SAMPLERTYPE_COLOR")
        # containers: the resolution nearest at/above the cap wins
        plans = IM.plan_containers([("/d/painted_wooden_facade_v_8k.zip", members, ""),
                                    ("/d/painted_wooden_facade_v_4k.zip", [m.replace("8K", "4K") for m in members], ""),
                                    ("/d/painted_wooden_facade_v_1k.zip", [m.replace("8K", "1K") for m in members], ""),
                                    ("/d/vdlmeh0.zip", ["vdlmeh0_2K_Albedo.jpg"], "Flaked Paint Wall vdlmeh0")], S, 4096)
        self.assertEqual(plans["PaintedWoodenFacade"]["container"], "/d/painted_wooden_facade_v_4k.zip")
        self.assertIn("FlakedPaintWall", plans)    # named only by the json inside the zip
        # project: Fab plugin layout with packed ORDp, and our own imports winning
        tex = ["/Game/Fab/Megascans/Surfaces/Flaked_Paint_Wall_ub3/Textures/T_ub3_4K_B",
               "/Game/Fab/Megascans/Surfaces/Flaked_Paint_Wall_ub3/Textures/T_ub3_4K_N",
               "/Game/Fab/Megascans/Surfaces/Flaked_Paint_Wall_ub3/Textures/T_ub3_4K_ORDp",
               "/Game/Fab/Megascans/Surfaces/Soil/Mossy_Soil_k2/T_k2_2K_D",
               "/Game/ItsHistory/World/Textures/Megascans/FlakedPaintWall/T_ITH_FlakedPaintWall_Normal"]
        found = IM.plan_project(tex, S)
        self.assertEqual(found["FlakedPaintWall"]["Height"], {"path": tex[2], "channel": "b"})
        self.assertEqual(found["FlakedPaintWall"]["Normal"]["path"], tex[4])
        self.assertIn("MossySoil", found)
        self.assertNotIn("Soil", found)
        # roles resolve with fallbacks; a master's report lists its missing required roles
        by_asset = {"PaintedWoodenFacade": {m: {"path": "p", "channel": None} for m in ("BaseColor", "Normal", "Roughness", "Height")},
                    "BrickWallWorn": {m: {"path": "b", "channel": None} for m in ("BaseColor", "Normal", "Roughness", "Height")}}
        res = IM.resolve_roles(S, by_asset)
        self.assertEqual(res["wall_paint_new"]["from"], "wall_paint_new")   # AO/Cavity optional
        self.assertEqual(res["trim_paint"]["from"], "wall_paint_new")
        self.assertEqual(res["brick_new"]["from"], "brick_worn")
        self.assertNotIn("roof_shingle", res)
        rep = IM.report(S, by_asset, res, {})
        self.assertFalse(rep["masters"]["M_ITH_Building"]["scanned"])
        self.assertIn("wall_paint_peel", rep["masters"]["M_ITH_Building"]["missing_required"])
        with tempfile.TemporaryDirectory() as d:
            import zipfile
            with zipfile.ZipFile(os.path.join(d, "soil_q_2k.zip"), "w") as z:
                z.writestr("q_2K_Albedo.jpg", b"x")
            self.assertEqual([(os.path.basename(a), b) for a, b, _ in IM.scan_drop_dir(d)], [("soil_q_2k.zip", ["q_2K_Albedo.jpg"])])

    def test_master_node_plans(self):
        SM, S = self.SM, self.S
        for name in SM.SCANNED_MASTERS:
            with self.subTest(master=name):
                spec = S["masters"][name]
                plan = SM.plan_master(name, self.full, S)
                reach = plan.reachable_params(plan.outputs)
                for p in SM.REQUIRED_PARAMS + (SM.SCANNED_TAG,):
                    self.assertIn(p, reach, f"{name} lost parameter {p}")
                roles = plan.roles()
                self.assertTrue(roles <= set(S["roles"]))
                self.assertTrue(roles <= set(spec["required"] + spec["optional"]), roles - set(spec["required"] + spec["optional"]))
                self.assertTrue(set(spec["required"]) <= plan.reachable_roles(plan.outputs))
                texs = [n for n in plan.nodes if n["cls"] == "MaterialExpressionTextureSampleParameter2D"]
                self.assertTrue(all(n["props"]["sampler_source"] == SM.SHARED_SAMPLER for n in texs))
                self.assertLessEqual(len(texs), 64)
                names = [n["props"]["parameter_name"] for n in texs]
                self.assertEqual(len(names), len(set(names)), "one sampler per texture/tile")
                self.assertTrue(set(plan.outputs) >= {"base", "rough", "normal", "ao"})
                # instanced kit (street dressing, Build #162): per-instance custom data 0 adds to Wear
                picd = [n for n in plan.nodes if n["cls"] == "MaterialExpressionPerInstanceCustomData"]
                self.assertEqual([n["props"].get("data_index") for n in picd], [0])
                self.assertIn(picd[0]["id"], plan.reachable(plan.outputs))
                # instance colours really reach the colour output (not only the zero-weight "keep" sum)
                self.assertIn("BaseColor", plan.reachable_params({"base": plan.outputs["base"]}))
                if name != "M_ITH_Ground":
                    self.assertIn("mask", plan.outputs)   # break-away / roof holes stay masked
                # only the required roles: still builds, optional ones fall back to constants
                only = {r: self.full[r] for r in spec["required"]}
                self.assertEqual(SM.missing_required(name, only, S), [])
                lean = SM.plan_master(name, only, S)
                self.assertTrue(lean.roles() <= set(spec["required"]))
                self.assertTrue(set(SM.REQUIRED_PARAMS) <= lean.reachable_params(lean.outputs))
                self.assertEqual(SM.missing_required(name, {}, S), spec["required"])
                self.assertNotEqual(SM.signature(name, only, S), SM.signature(name, self.full, S))

    def test_window_glow_math(self):
        """Glass emissive from per-instance custom data 1..4 (Interiors' window glow), evaluated with
        a numeric stand-in for the material graph; -1 (undriven) keeps the old Night-lit look."""
        repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
        scripts = os.path.join(repo, "Game", "Scripts")
        sys.path.insert(0, scripts)
        try:
            sys.modules.pop("ith_world_house", None)
            H = importlib.import_module("ith_world_house")

            def vec(x):
                return x if isinstance(x, tuple) else (x, x, x)

            def op(f):
                def run(a, b):
                    if isinstance(a, tuple) or isinstance(b, tuple):
                        return tuple(f(p, q) for p, q in zip(vec(a), vec(b)))
                    return f(a, b)
                return run

            class Num:
                def __init__(self, data):
                    self.data = data
                def expr(self, cls, data_index, const_default_value):
                    return self.data.get(data_index, const_default_value)
                def const(self, v): return float(v)
                def col(self, h): return tuple(int(h[i:i + 2], 16) / 255.0 for i in (1, 3, 5))
                add = staticmethod(op(lambda a, b: a + b))
                mul = staticmethod(op(lambda a, b: a * b))
                max = staticmethod(op(max))
                def sat(self, x): return min(1.0, max(0.0, x))
                def lerp(self, a, b, t):
                    return op(lambda p, q: p + (q - p) * t)(a, b)

            lit = Num({}).col(H.LIT_WINDOW)
            # nobody drives it: lit by Night, warm colour
            self.assertEqual(H._window_glow(Num({}), 0.8), (0.8, lit))
            self.assertEqual(H._window_glow(Num({}), None)[0], 0.0)
            # street dressing's floats 0..2 (wear bias, tint, fails_below) don't touch the glass
            self.assertEqual(H._window_glow(Num({0: 0.3, 1: 0.9, 2: 0.4}), 0.8), (0.8, lit))
            # driven dark at night: off even though Night = 1
            self.assertEqual(H._window_glow(Num({3: 1.0, 4: 0.0}), 1.0)[0], 0.0)
            # driven bright at night, own colour
            s, c = H._window_glow(Num({3: 1.0, 4: 1.5, 5: 0.2, 6: 0.4, 7: 1.0}), 1.0)
            self.assertAlmostEqual(s, 1.5)
            for got, want in zip(c, (0.2, 0.4, 1.0)):
                self.assertAlmostEqual(got, want)
            # driven by day: dimmed to 15%
            s, c = H._window_glow(Num({3: 1.0, 4: 1.0, 5: 1.0, 6: 0.8, 7: 0.5}), 0.0)
            self.assertAlmostEqual(s, 0.15)
        finally:
            sys.path.remove(scripts)
            sys.modules.pop("ith_world_house", None)

    def test_outputs_wire_with_named_pins(self):
        """UE's connect_material_property/expressions take an expression object and an output name;
        a texture channel output is an (expression, "R") tuple and must be split (PC run 16 Dec: Roof failed)."""
        SM, S = self.SM, self.S
        calls = []

        class _MEL:
            @staticmethod
            def connect_material_property(e, o, prop):
                calls.append((e, o, prop))
                return isinstance(e, SM.PlanNode) and isinstance(o, str)

            @staticmethod
            def connect_material_expressions(e, o, dst, pin):
                calls.append((e, o, pin))
                return isinstance(e, SM.PlanNode) and isinstance(o, str)

        class _MP:
            MP_BASE_COLOR, MP_ROUGHNESS, MP_NORMAL, MP_AMBIENT_OCCLUSION = "bc", "r", "n", "ao"
            MP_METALLIC, MP_OPACITY_MASK, MP_FRONT_MATERIAL = "m", "mask", "front"

        stub = type("unreal", (), {"MaterialEditingLibrary": _MEL, "MaterialProperty": _MP})
        old = SM.unreal
        SM.unreal = stub
        try:
            for name in SM.SCANNED_MASTERS:
                spec = S["masters"][name]
                for avail in (self.full, {r: self.full[r] for r in spec["required"]}):
                    with self.subTest(master=name, n=len(avail)):
                        plan = SM.plan_master(name, avail, S)
                        if name == "M_ITH_Roof":
                            self.assertTrue(any(isinstance(v, tuple) for v in plan.outputs.values()),
                                            "the case that broke on the PC")
                        del calls[:]
                        self.assertTrue(all(SM._wire_legacy(plan.outputs)))
                        self.assertGreaterEqual(len(calls), 4)
                        for e, o, _ in calls:
                            self.assertIsInstance(e, SM.PlanNode)
                            self.assertIsInstance(o, str)
        finally:
            SM.unreal = old

    def test_house_hook_skips_and_keeps_placeholders(self):
        repo = os.path.abspath(os.path.join(WORLDART, "..", ".."))
        scripts = os.path.join(repo, "Game", "Scripts")
        sys.path.insert(0, scripts)
        old = os.environ.get("ITH_SCANNED")
        try:
            sys.modules.pop("ith_world_house", None)
            H = importlib.import_module("ith_world_house")
            os.environ["ITH_SCANNED"] = "0"
            self.assertEqual(H.build_scanned_masters(), set())
            for n, spec in self.SM.SCANNED_MASTERS.items():
                self.assertEqual(spec, H.MASTERS[n], "scanned and placeholder masters share defaults")
            self.assertEqual(H.PLACEHOLDER_TAG, "Placeholder6")
        finally:
            sys.path.remove(scripts)
            sys.modules.pop("ith_world_house", None)
            if old is None:
                os.environ.pop("ITH_SCANNED", None)
            else:
                os.environ["ITH_SCANNED"] = old


if __name__ == "__main__":
    unittest.main()


class InteriorKitTests(unittest.TestCase):
    """WLD-08: House A interior pieces (kit_interior.json / kit_interior.py) line up with the grid and the
    exterior kit, the doorway is passable, stairs rise one storey with uniform in-code risers, glbs are valid."""
    IDS = ["SM_Wall_Interior_1x1", "SM_Wall_InteriorDoorway_1x1", "SM_Floor_Interior_1x1", "SM_Stairs_L"]
    MAX_RISER, MIN_GOING = 19.0, 25.0
    DOOR_W, DOOR_H = 80.0, 200.0

    @classmethod
    def setUpClass(cls):
        cls.kit = load("kit.json")
        cls.grid = cls.kit["grid"]
        cls.mods = {m["id"]: m for m in cls.kit["modules"]}
        cls.tmp = tempfile.mkdtemp(prefix="ith_interior_")
        cls.meshes = {}  # mesh name -> (module id, variant, doc, prims)
        for mid in cls.IDS + ["SM_Stairs_1x1"]:
            mod = cls.mods[mid]
            for var in [None] + list(mod.get("variants", [])):
                name = mid if var is None else kitgen.variant_mesh_name(mid, var)
                m = kitgen.build_module(mod, var if var else (mod.get("variants") or [None])[0])
                path = os.path.join(cls.tmp, name + ".glb")
                kitgen.write_glb(m, path)
                doc, prims = validate_glb(path)
                cls.meshes[name] = (mid, var, doc, prims)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def tris(self, name, slots=None):
        """[(tri UE cm (k,3,3), normals UE (k,3))] for a mesh, optionally limited to slots."""
        _, _, _, prims = self.meshes[name]
        ts, ns = [], []
        for p in prims.values():
            if slots and p["material"] not in slots:
                continue
            ue = kitgen.gltf_to_ue_points(p["pos"].astype(np.float64))
            ts.append(ue[p["idx"].reshape(-1, 3)])
            ns.append(p["nrm"][p["idx"].reshape(-1, 3)][:, 0][:, [0, 2, 1]].astype(np.float64))
        return np.concatenate(ts), np.concatenate(ns)

    def test_registered_and_slots(self):
        self.assertIn("kit_interior.json", self.kit["module_files"])
        for mid in self.IDS:
            self.assertIn(mid, kitgen.BUILDERS)
        self.assertIn("Plaster", self.kit["material_slots"])
        self.assertIn("Plaster", kitgen.SLOT_PREVIEW)

    def test_grid_alignment(self):
        g = self.grid
        cell, storey, snap, wall_t = g["cell"], g["storey"], g["snap"], g["wall_thickness"]
        ext_wall = self.mods["SM_Wall_Solid_1x1"]["size"]
        ext_floor = self.mods["SM_Floor_1x1"]["size"]
        for mid in ("SM_Wall_Interior_1x1", "SM_Wall_InteriorDoorway_1x1"):
            self.assertEqual(self.mods[mid]["size"], [wall_t, cell, storey], mid)
            self.assertEqual(self.mods[mid]["size"][1:], ext_wall[1:], f"{mid} must line up with exterior walls")
        self.assertEqual(self.mods["SM_Floor_Interior_1x1"]["size"], [cell, cell, ext_floor[2]],
                         "interior floor must stack like SM_Floor_1x1")
        sx, sy, sz = self.mods["SM_Stairs_L"]["size"]
        self.assertEqual((sx % cell, sy % cell, sz % snap), (0, 0, 0))
        self.assertEqual(self.mods["SM_Stairs_L"]["stair"]["rise"], storey)
        interior = load("kit_interior.json")["interior"]
        self.assertEqual(interior["ceiling_z"], storey - ext_floor[2])
        self.assertEqual(interior["wall_module"], wall_t)

    def test_glbs_valid_and_in_bounds(self):
        for name, (mid, var, doc, prims) in self.meshes.items():
            mod = self.mods[mid]
            size = np.array(mod["size"], dtype=float)
            with self.subTest(mesh=name):
                ue, _ = self.tris(name)
                lo, hi = ue.reshape(-1, 3).min(0), ue.reshape(-1, 3).max(0)
                self.assertTrue(np.all(lo >= -0.01) and np.all(hi <= size + 0.01), (lo, hi, size))
                slots = [mt["name"] for mt in doc["materials"]]
                self.assertTrue(set(slots) <= set(mod["slots"]), slots)
                if var is None:
                    self.assertEqual(slots, mod["slots"])
                    np.testing.assert_allclose(lo, 0.0, atol=0.01)
                    np.testing.assert_allclose(hi, size, atol=0.01)
                self.assertEqual(doc["asset"]["copyright"], "Apoth/TP")

    def test_floor_variants_fill_the_cell(self):
        for var in self.mods["SM_Floor_Interior_1x1"]["variants"]:
            name = kitgen.variant_mesh_name("SM_Floor_Interior_1x1", var)
            ue, n = self.tris(name, ("Floor",))
            top = ue[n[:, 2] > 0.999]
            with self.subTest(variant=var):
                self.assertAlmostEqual(float(top[..., 2].max()), 20.0, places=2)
                pts = top.reshape(-1, 3)
                np.testing.assert_allclose(pts[:, :2].min(0), 0.0, atol=1.0)
                np.testing.assert_allclose(pts[:, :2].max(0), 300.0, atol=1.0)

    def test_doorway_passable(self):
        for var in self.mods["SM_Wall_InteriorDoorway_1x1"]["variants"]:
            name = kitgen.variant_mesh_name("SM_Wall_InteriorDoorway_1x1", var)
            ue, _ = self.tris(name)
            lo, hi = ue.min(axis=1), ue.max(axis=1)
            # the closed leaf and its hardware (fully inside the jamb, on the leaf line) swing out of the way
            leaf = (lo[:, 1] > 107.4) & (hi[:, 1] < 192.6) & (lo[:, 0] > 4.9) & (hi[:, 0] < 15.1) & (lo[:, 2] < 206)
            keep = ~leaf if var == "door" else np.ones(len(ue), bool)
            with self.subTest(variant=var):
                band = keep & (hi[:, 2] > 1.0) & (lo[:, 2] < self.DOOR_H) & (hi[:, 1] > 60) & (lo[:, 1] < 240)
                cy = 0.5 * (lo[:, 1] + hi[:, 1])
                left = hi[band & (cy < 150), 1].max()
                right = lo[band & (cy > 150), 1].min()
                self.assertFalse(np.any(band & (lo[:, 1] < 150) & (hi[:, 1] > 150)), "something spans the opening")
                self.assertGreaterEqual(right - left, self.DOOR_W, (left, right))
                over = keep & (hi[:, 1] > 150 - self.DOOR_W / 2) & (lo[:, 1] < 150 + self.DOOR_W / 2) & (hi[:, 2] > 1.0)
                self.assertGreaterEqual(lo[over, 2].min(), self.DOOR_H)

    def stair_levels(self, name):
        """Tread/landing top levels: [(z, (xmin, ymin), (xmax, ymax))] from upward Floor faces."""
        ue, n = self.tris(name, ("Floor",))
        up = ue[n[:, 2] > 0.999]
        z = np.round(up[:, 0, 2], 2)
        out = []
        for lv in sorted(set(z.tolist())):
            pts = up[z == lv].reshape(-1, 3)
            out.append((lv, pts[:, :2].min(0), pts[:, :2].max(0)))
        return out

    def test_stairs_rise_one_storey_within_code(self):
        storey = float(self.grid["storey"])
        for name in ("SM_Stairs_L", "SM_Stairs_L_Wall", "SM_Stairs_L_Open", "SM_Stairs_1x1"):
            with self.subTest(mesh=name):
                lv = self.stair_levels(name)
                z = np.array([0.0] + [l[0] for l in lv] + [storey])
                risers = np.diff(z)
                self.assertTrue(np.all(np.abs(risers - risers.mean()) < 0.05), risers)
                self.assertLessEqual(risers.max(), self.MAX_RISER)
                self.assertAlmostEqual(float(risers.sum()), storey, places=2)
                if name.startswith("SM_Stairs_L"):
                    st = self.mods["SM_Stairs_L"]["stair"]
                    self.assertEqual(len(risers), st["risers"])
                    self.assertAlmostEqual(float(risers.mean()), st["riser_cm"], places=2)
                for (za, a0, a1), (zb, b0, b1) in zip(lv, lv[1:]):
                    depth = min(a1 - a0)  # walkable depth of each tread top (landing: its smaller side)
                    self.assertGreaterEqual(depth, self.MIN_GOING, (za, a0, a1))
                    step = max(np.abs(b0 - a0).max(), np.abs(b1 - a1).max())
                    self.assertGreaterEqual(step, self.MIN_GOING, (za, zb))

    def test_stairs_l_layout_and_headroom(self):
        st = self.mods["SM_Stairs_L"]["stair"]
        storey, floor_t = self.grid["storey"], self.mods["SM_Floor_1x1"]["size"][2]
        for name in ("SM_Stairs_L_Wall", "SM_Stairs_L_Open"):
            with self.subTest(mesh=name):
                lv = self.stair_levels(name)
                # going between flight treads matches the data
                g = [abs(b[1][1] - a[1][1]) for a, b in zip(lv[:7], lv[1:8])]
                np.testing.assert_allclose(g, st["going_cm"], atol=0.05)
                # last tread ends at the arrival face; nothing of the stair occupies the floor slab over cell 0
                self.assertAlmostEqual(float(lv[-1][2][0]), st["arrival"]["x"], places=2)
                ue, _ = self.tris(name)
                lo, hi = ue.min(axis=1), ue.max(axis=1)
                slab = (hi[:, 2] > storey - floor_t + 0.01) & (lo[:, 1] < 300 - 0.01)
                self.assertFalse(np.any(slab), "geometry where the floor above cell 0 goes")
                # headroom under that floor for every tread in cell 0
                tops = [l[0] for l in lv if l[1][1] < 300]
                self.assertGreaterEqual(storey - floor_t - max(tops), 200.0)

    def test_plaster_and_variant_materials_planned(self):
        saved = sys.modules.get("unreal")
        sys.modules["unreal"] = make_unreal_stub()
        sys.path.insert(0, EDITOR)
        try:
            for n in ("ith_common", "ith_make_materials"):
                sys.modules.pop(n, None)
            M = importlib.import_module("ith_make_materials")
            plans = {p["name"]: p for p in M.plan_instances(self.kit, load("art_tokens.json"))}
            self.assertEqual(plans["MI_ITH_Plaster"]["layer"], "paint")
            self.assertIsNotNone(plans["MI_ITH_Plaster"]["color"])
            vm = self.mods["SM_Floor_Interior_1x1"]["variant_materials"]
            for var in self.mods["SM_Floor_Interior_1x1"]["variants"]:
                self.assertIn(vm[var], plans, var)
        finally:
            sys.path.remove(EDITOR)
            for n in ("ith_common", "ith_make_materials"):
                sys.modules.pop(n, None)
            if saved is None:
                sys.modules.pop("unreal", None)
            else:
                sys.modules["unreal"] = saved


# ---------------------------------------------------------------------------
# WLD-09: seasonal foliage
# ---------------------------------------------------------------------------
def make_named_unreal_stub():
    """Like make_unreal_stub, but every attribute is its own class named after it (so a recorder can tell
    MaterialExpressionAdd from MaterialExpressionLerp), constructible with any arguments."""
    mod = types.ModuleType("unreal")
    cache = {}

    def getattr_(name):
        if name not in cache:
            cache[name] = type(name, (), {"__init__": lambda self, *a, **k: None})
        return cache[name]
    mod.__getattr__ = getattr_
    mod.log = mod.log_warning = mod.log_error = lambda *a, **k: None
    return mod


class _GraphNode:
    def __init__(self, op, props):
        self.op, self.props, self.inputs = op, dict(props), {}


def make_recorder(H):
    """A _G that records the node graph instead of calling MaterialEditingLibrary, and can evaluate it."""

    class Recorder(H._G):
        def __init__(self, mpc_names=("Season", "Snow", "Wet", "Night", "Upkeep")):
            self.n, self.nodes, self.mpc_names = 0, [], set(mpc_names)

        def node(self, cls, **props):
            e = _GraphNode(cls.__name__.replace("MaterialExpression", ""), props)
            self.nodes.append(e)
            return e

        def link(self, src, dst, pin, out=""):
            if isinstance(src, (int, float)):
                src = self.const(src)
            dst.inputs[pin] = src

        def col(self, hexstr):
            return self.node(type("MaterialExpressionConstant3Vector", (), {}), hex=hexstr)

        def vector(self, name, hexstr):
            return self.node(type("MaterialExpressionVectorParameter", (), {}), parameter_name=name, hex=hexstr)

        def mpc(self, name):
            if name not in self.mpc_names:
                return None
            return self.node(type("MaterialExpressionCollectionParameter", (), {}), parameter_name=name)

    return Recorder


def graph_params(root, kinds=("ScalarParameter", "VectorParameter", "CollectionParameter")):
    seen, out, stack = set(), set(), [root]
    while stack:
        n = stack.pop()
        if id(n) in seen:
            continue
        seen.add(id(n))
        if n.op in kinds:
            out.add(n.props["parameter_name"])
        out.add("op:" + n.op)
        stack.extend(n.inputs.values())
    return out


def graph_eval(root, env):
    """Evaluate a recorded material graph for one pixel. env: parameter / MPC values plus
    'vc' (vertex colour rgb), 'normal', 'instance_random', 'noise', 'custom0'."""
    from kitgen import srgb_hex_to_linear
    memo = {}

    def ev(n):
        if id(n) in memo:
            return memo[id(n)]
        a = lambda pin: ev(n.inputs[pin])  # noqa: E731
        op, P = n.op, n.props
        if op == "Constant":
            v = float(P["r"])
        elif op == "Constant3Vector":
            v = np.array(srgb_hex_to_linear(P["hex"]))
        elif op == "ScalarParameter":
            v = float(env.get(P["parameter_name"], P["default_value"]))
        elif op == "VectorParameter":
            v = np.array(env.get(P["parameter_name"], srgb_hex_to_linear(P["hex"])), dtype=float)
        elif op == "CollectionParameter":
            v = float(env.get(P["parameter_name"], 0.0))
        elif op in ("Add", "Subtract", "Multiply", "Divide", "Max", "Min"):
            x, y = a("A"), a("B")
            v = {"Add": np.add, "Subtract": np.subtract, "Multiply": np.multiply, "Divide": np.divide,
                 "Max": np.maximum, "Min": np.minimum}[op](x, y)
        elif op == "LinearInterpolate":
            x, y, t = a("A"), a("B"), a("Alpha")
            v = x + (y - x) * t
        elif op == "Saturate":
            v = np.clip(a(""), 0.0, 1.0)
        elif op == "OneMinus":
            v = 1.0 - a("")
        elif op == "Frac":
            x = a("")
            v = x - np.floor(x)
        elif op == "ComponentMask":
            x = np.asarray(a(""), dtype=float)
            v = float(x["rgb".index(next(c for c in "rgb" if P.get(c)))])
        elif op == "VertexColor":
            v = np.array(env["vc"], dtype=float)
        elif op == "VertexNormalWS":
            v = np.array(env.get("normal", (0.0, 0.0, 1.0)), dtype=float)
        elif op == "PerInstanceRandom":
            v = float(env.get("instance_random", 0.25))
        elif op == "PerInstanceCustomData":
            v = float(env.get("custom0", 0.0))
        elif op == "ObjectPositionWS" or op == "WorldPosition":
            v = np.zeros(3)
        elif op == "Noise":
            v = float(env.get("noise", 0.25))
        else:
            raise AssertionError(f"graph_eval: no rule for {op}")
        memo[id(n)] = v
        return v
    return ev(root)


class SeasonalFoliageTests(unittest.TestCase):
    """WLD-09: tree modules (kit_street), per-clump random in vertex colour B, M_ITH_Foliage season logic
    (recorded and evaluated), Foliage slot -> M_ITH_Foliage with instances, street and yard trees in dressgen."""
    TREES = ["SM_StreetTree_Maple", "SM_StreetTree_Oak", "SM_YardTree_Birch", "SM_Tree_Conifer"]
    HEIGHTS = {"SM_StreetTree_Maple": (800, 950), "SM_StreetTree_Oak": (950, 1100),
               "SM_YardTree_Birch": (500, 700), "SM_Tree_Conifer": (800, 1000)}
    WREN_MIN_TREES = 12        # 14 today (kept 350 cm clear of lamps and poles)

    @classmethod
    def setUpClass(cls):
        cls.kit = load("kit.json")
        cls.mods = {m["id"]: m for m in cls.kit["modules"]}
        cls.tmp = tempfile.mkdtemp(prefix="ith_trees_")
        cls.meshes = {}
        for mid in cls.TREES:
            mod = cls.mods[mid]
            vs = mod.get("variants") or []
            for var in [None] + vs:
                name = mid if var is None else kitgen.variant_mesh_name(mid, var)
                m = kitgen.build_module(mod, var if var else (vs[0] if vs else None))
                path = os.path.join(cls.tmp, name + ".glb")
                kitgen.write_glb(m, path)
                doc, prims = validate_glb(path)
                cls.meshes[name] = (mid, var, m, prims)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def test_tree_modules_exist_with_builders_and_valid_glbs(self):
        for mid in self.TREES:
            with self.subTest(module=mid):
                mod = self.mods[mid]
                self.assertIn(mid, kitgen.BUILDERS)
                self.assertEqual(mod.get("layer"), "trees")
                self.assertIn("Foliage", mod["slots"])
                lo_h, hi_h = self.HEIGHTS[mid]
                self.assertTrue(lo_h <= mod["size"][2] <= hi_h, mod["size"])
                _, _, m, prims = self.meshes[mid]
                self.assertLess(m.triangle_count(), 12000)
                ue = kitgen.gltf_to_ue_points(np.concatenate([p["pos"] for p in prims.values()]).astype(np.float64))
                np.testing.assert_allclose(ue.min(axis=0), 0.0, atol=0.01)
                np.testing.assert_allclose(ue.max(axis=0), mod["size"], atol=8.0)
                self.assertEqual([p["material"] for p in prims.values()], mod["slots"])

    def test_leaf_clumps_in_foliage_trunk_in_bark_slot(self):
        for name, (mid, var, m, prims) in sorted(self.meshes.items()):
            with self.subTest(mesh=name):
                by = {p["material"]: p for p in prims.values()}
                leaves, bark = by["Foliage"], by["Wood"]
                lz = kitgen.gltf_to_ue_points(leaves["pos"].astype(np.float64))[:, 2]
                bz = kitgen.gltf_to_ue_points(bark["pos"].astype(np.float64))[:, 2]
                self.assertAlmostEqual(float(bz.min()), 0.0, places=2)          # the trunk stands on the ground
                self.assertGreater(float(lz.min()), 60.0)                        # no leaves at the root
                if mid != "SM_Tree_Conifer":   # deciduous: clear trunk, limbs reach well up into the crown
                    self.assertGreater(float(lz.min()), 150.0)
                    self.assertGreater(float(bz.max()), 0.6 * self.mods[mid]["size"][2])
                # per-clump random: one value per clump, constant over each triangle, in 0.02..0.98
                b = leaves["col"][:, 2]
                tri_b = b[leaves["idx"].reshape(-1, 3)]
                self.assertTrue(np.all(tri_b.max(axis=1) == tri_b.min(axis=1)))
                vals = np.unique(b)
                self.assertGreaterEqual(len(vals), 15)
                self.assertTrue(float(vals.min()) >= 0.0199 and float(vals.max()) <= 0.9801, vals)
                self.assertEqual(len(vals), m.part_count["Foliage"])
                self.assertGreater(float(np.std(vals)), 0.15)                    # spread, not a ramp to one end
                for slot, p in by.items():
                    if slot != "Foliage":
                        self.assertTrue(np.all(p["col"][:, 2] == 0.0), slot)
        # stable: rebuilding gives the same clump values
        mod = self.mods["SM_StreetTree_Maple"]
        a = kitgen.build_module(mod, "grate").primitive_arrays("Foliage")[3]
        b = kitgen.build_module(mod, "grate").primitive_arrays("Foliage")[3]
        np.testing.assert_array_equal(a, b)

    def _house(self, stub):
        repo = os.path.abspath(os.path.join(WORLDART, "..", ".."))
        scripts = os.path.join(repo, "Game", "Scripts")
        saved = sys.modules.get("unreal")
        sys.modules["unreal"] = stub
        sys.path[:0] = [EDITOR, scripts]
        for n in ("ith_common", "ith_world_house", "ith_make_materials", "ith_import_kit"):
            sys.modules.pop(n, None)

        def restore():
            sys.path.remove(EDITOR)
            sys.path.remove(scripts)
            for n in ("ith_common", "ith_world_house", "ith_make_materials", "ith_import_kit"):
                sys.modules.pop(n, None)
            if saved is None:
                sys.modules.pop("unreal", None)
            else:
                sys.modules["unreal"] = saved
        self.addCleanup(restore)
        return importlib.import_module("ith_world_house")

    def test_trees_launcher_imports_every_tree_module(self):
        """Game/Scripts/ith_world_trees.py: the runner can't pass script args, so the launcher names the trees."""
        H = self._house(make_unreal_stub())
        sys.modules.pop("ith_world_trees", None)
        self.addCleanup(lambda: sys.modules.pop("ith_world_trees", None))
        T = importlib.import_module("ith_world_trees")
        self.assertEqual(sorted(T.TREE_MODULES), sorted(self.TREES))
        self.assertIn(T.FOLIAGE_MASTER, H.MASTERS)
        import ith_import_kit as K
        import ith_make_materials as M
        calls = []
        stubs = {(H, "ensure_numpy"): lambda: calls.append("numpy"),
                 (H, "generate_meshes"): lambda: calls.append("meshes"),
                 (H, "ensure_mpc"): lambda: calls.append("mpc"),
                 (H, "make_master"): lambda name, *a, **k: calls.append(("master", name, k.get("force", False))),
                 (M, "make_materials"): lambda: calls.append("materials"),
                 (K, "import_kit"): lambda names=None, save=True: calls.append(("kit", tuple(names) if names else None)) or list(names or [])}
        for (mod, attr), fn in stubs.items():
            self.addCleanup(setattr, mod, attr, getattr(mod, attr))
            setattr(mod, attr, fn)
        T.main()
        self.assertEqual(calls, ["numpy", "meshes", "mpc", ("master", "M_ITH_Foliage", False), "materials",
                                 ("kit", T.TREE_MODULES)])
        # the whole-kit launcher (Build's catalog: SM_Stairs_1x1, SM_GardenBed_1x1, ...) imports every family
        del calls[:]
        sys.modules.pop("ith_world_kit", None)
        self.addCleanup(lambda: sys.modules.pop("ith_world_kit", None))
        importlib.import_module("ith_world_kit").main()
        self.assertEqual(calls[-1], ("kit", None))
        self.assertEqual(calls[:-1], ["numpy", "meshes", "mpc", ("master", "M_ITH_Foliage", False), "materials"])
        # import_kit matches a module id to all of its variant meshes (SM_StreetTree_Maple_Lawn rides along)
        maple = self.mods["SM_StreetTree_Maple"]
        self.assertIn("lawn", maple.get("variants", []))

    def test_luts_launcher_generates_then_imports(self):
        """Game/Scripts/ith_world_luts.py: lutgen on Data/World/grades.json into Generated/LUTs, then
        ith_import_luts (T_LUT_ITH_<id>, the path Lighting's runtime grades load)."""
        H = self._house(make_unreal_stub())
        sys.modules.pop("ith_world_luts", None)
        self.addCleanup(lambda: sys.modules.pop("ith_world_luts", None))
        L = importlib.import_module("ith_world_luts")
        import ith_common as C
        import ith_import_luts as I
        import lutgen
        calls = []
        stubs = {(H, "ensure_numpy"): lambda: calls.append("numpy"),
                 (L, "ensure_pillow"): lambda: calls.append("pillow"),
                 (lutgen, "generate"): lambda g, t, out, **k: calls.append(("lutgen", g, t, out)),
                 (I, "import_luts"): lambda save=True: calls.append("import") or ["T_LUT_ITH_clearday"]}
        for (mod, attr), fn in stubs.items():
            self.addCleanup(setattr, mod, attr, getattr(mod, attr))
            setattr(mod, attr, fn)
        L.main()
        self.assertEqual(calls, ["numpy", "pillow",
                                 ("lutgen", os.path.join(C.DATA_DIR, "grades.json"),
                                  os.path.join(C.DATA_DIR, "art_tokens.json"), C.LUT_DIR), "import"])
        self.assertEqual(C.LUT_PATH, "/Game/ItsHistory/World/LUTs")

    def test_foliage_master_registered_and_others_unchanged(self):
        H = self._house(make_unreal_stub())
        self.assertEqual(H.MASTERS["M_ITH_Foliage"][2], "foliage")
        self.assertEqual({k: v for k, v in H.MASTERS.items() if k != "M_ITH_Foliage"}, {
            "M_ITH_Building": ("#EFE4C8", 0.6, "building"), "M_ITH_Roof": ("#5D6571", 0.7, "roof"),
            "M_ITH_Glass": ("#9FC3D6", 0.08, "glass"), "M_ITH_Ground": ("#86B25C", 0.85, "ground"),
            "M_ITH_Sign": ("#D8473C", 0.4, "sign")})
        self.assertEqual(H.PLACEHOLDER_TAG, "Placeholder6")
        self.assertIn("Season", H.MPC_SCALARS)
        self.assertIn("Snow", H.MPC_SCALARS)
        # never a scanned master, so the house script's placeholder loop builds it
        sys.path.insert(0, EDITOR)
        SM = importlib.import_module("ith_scanned_masters")
        self.addCleanup(lambda: sys.modules.pop("ith_scanned_masters", None))
        self.assertNotIn("M_ITH_Foliage", SM.SCANNED_MASTERS)
        sys.path.remove(EDITOR)

    def test_foliage_master_node_plan_and_season_logic(self):
        H = self._house(make_named_unreal_stub())
        R = make_recorder(H)
        out = H._build_foliage_graph(R(), "#5E9A48", 0.8)
        self.assertEqual(set(out), {"base", "rough", "mask"})
        mask, base = graph_params(out["mask"]), graph_params(out["base"])
        for p in ("Season", "Evergreen", "Wear", "op:VertexColor"):
            self.assertIn(p, mask)
        for p in ("Season", "Snow", "BaseColor", "Wear", "Evergreen", "LeafHue", "LeafHueVariation"):
            self.assertIn(p, base)
        self.assertIn(H.PLACEHOLDER_TAG, graph_params(out["rough"]))   # _master_ok needs the tag exposed
        # without the MPC it still builds, with a look-dev season parameter
        lean = H._build_foliage_graph(R(mpc_names=()), "#5E9A48", 0.8)
        self.assertIn("SeasonPreview", graph_params(lean["mask"]))

        rs = np.linspace(0.02, 0.98, 49)

        def shown(season, ever=0.0, wear=0.0, **kw):
            kw.setdefault("Upkeep", 1.0)   # a kept town unless a test says otherwise
            return np.array([graph_eval(out["mask"], dict(kw, Season=season, Evergreen=ever, Wear=wear,
                                                          vc=(0.0, 0.7, r))) for r in rs])

        def colour(season, ever=0.0, r=0.4, **kw):
            kw.setdefault("Upkeep", 1.0)
            return graph_eval(out["base"], dict(kw, Season=season, Evergreen=ever, vc=(0.0, 0.7, r)))

        # deciduous: full in spring and summer, ~15 % down at autumn, bare in winter, buds back in the spring blend
        self.assertTrue(np.all(shown(0.0) == 1.0))
        self.assertTrue(np.all(shown(1.0) == 1.0))
        # a run-down town thins street trees through MPC Upkeep (street_dressing.json upkeep contract)
        self.assertLess(shown(1.0, Upkeep=0.0).mean(), 0.6)
        a = shown(2.0).mean()
        self.assertTrue(0.7 < a < 0.95, a)
        self.assertLess(shown(2.5).mean(), a)
        self.assertTrue(np.all(shown(3.0) == 0.0))
        self.assertTrue(0.2 < shown(3.5).mean() < 0.8)
        self.assertTrue(np.all(shown(3.999) >= shown(3.5)))
        # clump by clump: a clump that is down stays down as the season advances
        for s0, s1 in ((2.0, 2.3), (2.3, 2.7), (2.7, 3.0)):
            self.assertTrue(np.all(shown(s1) <= shown(s0)))
        # every tree drops at its own pace (per-instance random)
        self.assertNotEqual(shown(2.0, instance_random=0.0, noise=0.0).sum(), shown(2.0, instance_random=0.45, noise=0.0).sum())
        # evergreen keeps everything all year; Wear thins it anyway (dead tree)
        for s in (0.0, 1.0, 2.0, 2.5, 3.0, 3.5):
            self.assertTrue(np.all(shown(s, ever=1.0) == 1.0), s)
        self.assertLess(shown(1.0, wear=1.0).mean(), 0.25)
        self.assertLess(shown(1.0, ever=1.0, wear=1.0).mean(), 0.25)
        self.assertTrue(np.all(shown(1.0, wear=0.25) == 1.0))   # a little wear only browns
        # colours: spring light green, summer = BaseColor, autumn warm, evergreen darker in winter
        spring, summer, autumn = colour(0.0), colour(1.0), colour(2.0)
        self.assertGreater(spring[1], spring[0])
        self.assertGreater(summer[1], summer[0])
        self.assertGreater(spring.sum(), summer.sum())                 # fresh, lighter green
        self.assertGreater(autumn[0], autumn[1])                       # yellow/orange/red: R > G
        reds = [colour(2.0, r=r)[1] / colour(2.0, r=r)[0] for r in rs]
        self.assertGreater(max(reds) - min(reds), 0.2)                 # clumps vary along the gradient
        self.assertLess(colour(3.0, ever=1.0).sum(), colour(1.0, ever=1.0).sum())
        self.assertGreater(colour(3.0, ever=1.0)[1], colour(3.0, ever=1.0)[0])   # still green
        brown = colour(1.0, Wear=0.9)
        self.assertGreater(brown[0], brown[1])                         # Wear browns the leaves
        snowy = colour(1.0, Snow=1.0)
        side = colour(1.0, Snow=1.0, normal=(1.0, 0.0, 0.0))
        self.assertGreater(snowy.min(), 0.7)                           # up-facing leaves go white
        self.assertLess(side.min(), 0.3)

    def test_foliage_slot_masters_and_instances(self):
        self.assertEqual(self.kit["material_slots"]["Foliage"]["master"], "M_ITH_Foliage")
        H = self._house(make_unreal_stub())
        M = importlib.import_module("ith_make_materials")
        IK = importlib.import_module("ith_import_kit")
        plans = {p["name"]: p for p in M.plan_instances(self.kit, load("art_tokens.json"))}
        self.assertEqual(plans["MI_ITH_Foliage"]["master"], "M_ITH_Foliage")
        for name, ever in (("MI_ITH_Foliage_Deciduous", 0.0), ("MI_ITH_Foliage_Maple", 0.0),
                           ("MI_ITH_Foliage_Oak", 0.0), ("MI_ITH_Foliage_Birch", 0.0),
                           ("MI_ITH_Foliage_Conifer", 1.0), ("MI_ITH_Foliage_Hedge", 1.0)):
            with self.subTest(mi=name):
                self.assertEqual(plans[name]["master"], "M_ITH_Foliage")
                self.assertEqual(plans[name]["scalars"]["Evergreen"], ever)
                self.assertIsNotNone(plans[name]["color"])
        self.assertFalse([n for n in plans if n.startswith("MI_ITH_Foliage_Foliage_Autumn")],
                         "the season drives autumn colour; no autumn presets")
        for mid in self.TREES + ["SM_Hedge_1x1"]:
            mod = self.mods[mid]
            for slot, mi in mod.get("materials", {}).items():
                self.assertIn(slot, mod["slots"], mid)
                self.assertIn(mi, plans, mid)
            self.assertNotEqual(plans[IK.slot_material_name("Wood", mod.get("materials"))]["master"]
                                if "Wood" in mod["slots"] else "", "M_ITH_Foliage")
        self.assertEqual(IK.slot_material_name("Foliage", self.mods["SM_Hedge_1x1"]["materials"]), "MI_ITH_Foliage_Hedge")
        self.assertEqual(IK.slot_material_name("Foliage_1", None), "MI_ITH_Foliage")
        self.assertEqual(plans[self.mods["SM_Tree_Conifer"]["materials"]["Foliage"]]["scalars"]["Evergreen"], 1.0)
        self.assertEqual(plans["MI_ITH_Wood_Foliage_Bark"]["master"], self.kit["material_slots"]["Wood"]["master"])

    def test_street_trees_on_wren_street(self):
        import dressgen
        doc = dressgen.generate("Wren Street", kit=self.kit)
        town = doc["_town"]
        trees = [p for p in doc["placements"] if p["layer"] == "trees"]
        self.assertGreaterEqual(len(trees), self.WREN_MIN_TREES)
        self.assertEqual({p["module"] for p in trees}, {"SM_StreetTree_Maple"})   # small maples downtown
        self.assertEqual({p["mesh"] for p in trees}, {"SM_StreetTree_Maple"})     # base mesh = the grate
        e = town.edges[0]
        self.assertEqual(e["street"], "wren_street")
        line, hw, sw = town.lines[e["id"]], e["width"] / 2.0, float(e["sidewalk"])
        lo, hi = dressgen.Dresser(town, [e], [], []).span(e)
        hyd = [p for p in doc["placements"] if p["module"] == "SM_Hydrant"]
        lamps = [p for p in doc["placements"] if p["module"] == "SM_PostLamp_Acorn" and not p["rule"].endswith(":tilted")]
        for p in trees:
            with self.subTest(centre=p["centre"]):
                self.assertTrue(dressgen.visible(p, 0.7, 15) and dressgen.visible(p, 0.05, 100))
                self.assertEqual(p["zone"], "furniture")
                d, s, _ = line.project(*p["centre"])
                self.assertTrue(hw + 30 + 60 - 1 <= d <= hw + sw - 90 - 60 + 1, d)   # grate clear of curb, walk left
                self.assertTrue(lo + 600 - 1 <= s <= hi - 600 + 1, s)              # junction sight lines
                for h in hyd:
                    self.assertGreater(math.dist(h["centre"], p["centre"]), 250.0)
                for q in lamps:
                    self.assertGreater(math.dist(q["centre"], p["centre"]), 120.0)
                for q in doc["placements"]:   # crowns clear of lamp heads, signals and power lines
                    if q["module"] in dressgen.TALL_MODULES:
                        self.assertGreaterEqual(math.dist(q["centre"], p["centre"]), dressgen.TALL_CLEAR - 1)
                ring = [(p["centre"][0] + 60 * math.cos(k * 0.785), p["centre"][1] + 60 * math.sin(k * 0.785)) for k in range(8)]
                for q in ring + [tuple(p["centre"])]:
                    self.assertIsNone(town.in_carriageway(q))
                    self.assertIsNone(town.in_building(q))
                    self.assertIsNone(town.in_driveway(q))
        # both sides are planted (staggered like the acorn lamps they fall between)
        sides = {}
        for p in trees:
            sides.setdefault(p["source"]["side"], []).append(p["source"]["s"])
        self.assertEqual(set(sides), {"left", "right"})

    def test_yard_and_verge_trees_town_wide(self):
        import dressgen
        doc = dressgen.generate(None, all_town=True, kit=self.kit)
        town = doc["_town"]
        trees = [p for p in doc["placements"] if p["layer"] == "trees"]
        lot = [p for p in trees if p["rule"].startswith("lot:")]
        verge = [p for p in trees if p["zone"] == "verge"]
        self.assertGreater(len(lot), 50)
        self.assertGreater(len(verge), 100)
        self.assertTrue({"SM_YardTree_Birch", "SM_Tree_Conifer"} <= {p["module"] for p in lot})
        self.assertTrue({"SM_StreetTree_Maple", "SM_StreetTree_Oak"} <= {p["module"] for p in verge})
        for p in lot + verge:
            if self.mods[p["module"]].get("variants"):
                self.assertTrue(p["mesh"].endswith("_Lawn"), p["mesh"])     # no sidewalk grates in yards
            for q in [tuple(p["centre"])]:
                self.assertIsNone(town.in_carriageway(q))
                self.assertIsNone(town.in_building(q))
                self.assertIsNone(town.in_driveway(q))
        # yard trees keep their crowns mostly off the house
        for p in lot:
            fr = town.lot_frames[p["source"]["lot"]]
            u, v = fr.to_local(*p["centre"])
            gap_u, gap_v = abs(u) - fr.fx / 2.0, abs(v) - fr.fy / 2.0
            self.assertGreater(max(gap_u, gap_v), 0.4 * self.mods[p["module"]]["crown"] - 1.0, p["centre"])
