"""Tests for the water material script (TWN-13) and the water mesh UVs it reads.
Run: python3 -m unittest discover SourceArt/Town/Tools/tests"""
import ast
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
TOWN = os.path.dirname(TOOLS)
ROOT = os.path.abspath(os.path.join(TOWN, "..", ".."))
EDITOR = os.path.join(TOWN, "Editor")
sys.path.insert(0, TOOLS)
sys.path.insert(0, EDITOR)
import towngen as tg  # noqa: E402
import townmesh as tm  # noqa: E402
import ith_town_water as water  # noqa: E402  (unreal is None outside the editor)


def _read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


class WaterMaterialTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.b = tm.Builder(tg.generate()).run()

    def test_imports_without_unreal(self):
        self.assertIsNone(water.unreal)

    def test_mpc_names_are_lightings_water_state_fields(self):
        h = _read(os.path.join(ROOT, "Libs", "Lighting", "Public", "ItsHistoryLighting", "Water.h"))
        body = h[h.index("struct WaterState"):]
        body = body[:body.index("};")]
        fields = set(re.findall(r"^\s*(?:double|Rgb)\s+(\w+)", body, re.M))
        for name in list(water.SCALARS) + list(water.VECTORS):
            self.assertIn(name[0].lower() + name[1:], fields, name)
        # the ones Docs/Studios/lighting.md says Town's water reads
        for need in ("RiverLevel", "RiverSpeed", "Turbidity", "Tint", "Ripple", "RiverIce",
                     "FallsFlow", "FallsIce", "Icicles"):
            self.assertIn(need, set(water.SCALARS) | set(water.VECTORS))

    def test_defaults_are_in_range(self):
        for n, v in water.SCALARS.items():
            self.assertTrue(0.0 <= v <= 1.0, n)
        for n, rgb in water.VECTORS.items():
            self.assertEqual(len(rgb), 3)
            self.assertTrue(all(0.0 <= c <= 1.0 for c in rgb), n)

    def test_every_water_slot_gets_a_material(self):
        self.assertEqual(set(self.b.water_mesh.slots), set(water.SLOTS))
        self.assertEqual(set(water.SLOTS.values()), set(water.GRAPHS))

    def test_v_is_metres_in_from_the_edge(self):
        # ice_mask grows ice from V = BANK_UNDER_M: V must never go negative, the edge is
        # V 0 and mid-water is well past the banks
        for slot, (pos, uv, tris, hints) in self.b.water_mesh.slots.items():
            vs = [v for _, v in uv]
            self.assertGreaterEqual(min(vs), 0.0, slot)
            self.assertEqual(min(vs), 0.0, slot)
            self.assertGreater(max(vs), water.BANK_UNDER_M, slot)

    def test_river_centre_v_is_half_width(self):
        pos, uv, _, _ = self.b.water_mesh.slots["Water"]
        # river rows are (edge, centre, edge): the centre's V is its distance to either edge
        checked = 0
        for i in range(0, len(pos) - 2):
            a, c, d = pos[i:i + 3]
            if uv[i][1] == 0.0 and uv[i + 2][1] == 0.0 and uv[i + 1][1] > 0.0 and uv[i][0] == uv[i + 1][0] == uv[i + 2][0]:
                half = ((a[0] - c[0]) ** 2 + (a[1] - c[1]) ** 2) ** 0.5
                self.assertAlmostEqual(uv[i + 1][1], half, delta=0.05)
                checked += 1
        self.assertGreater(checked, 50)

    def test_vector_params_are_masked_to_rgb(self):
        # a vector collection parameter is float4; lerping it with a float3 fails to compile
        src = _read(os.path.join(EDITOR, "ith_town_water.py"))
        for n in water.VECTORS:
            uses = re.findall(r'mpc\("%s"\)' % n, src)
            masked = re.findall(r'mask\(self\.mpc\("%s"\), "rgb"\)' % n, src)
            self.assertEqual(len(uses), len(masked), n)

    def test_streets_reapplies_water_after_reimport(self):
        src = _read(os.path.join(EDITOR, "ith_town_streets.py"))
        main = next(n for n in ast.parse(src).body if isinstance(n, ast.FunctionDef) and n.name == "main")
        text = ast.get_source_segment(src, main)
        self.assertIn("water.apply_to(", text)
        self.assertLess(text.index("save_imports()"), text.index("water.apply_to("))

    def test_launcher_runs_the_editor_script(self):
        src = _read(os.path.join(ROOT, "Game", "Scripts", "ith_town_water.py"))
        self.assertIn('"ith_town_water.py"', src)
        self.assertIn("run_name=\"__main__\"", src)


if __name__ == "__main__":
    unittest.main()
