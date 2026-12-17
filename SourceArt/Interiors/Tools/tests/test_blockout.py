"""Tests for the INT-01 blockout script's pure helpers (a game by Apoth/TP). Owner: Interiors (INT).
Run: python3 -m unittest discover SourceArt/Interiors/Tools/tests"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "Editor"))
import ith_int_blockout as B  # noqa: E402

sys.path.insert(0, os.path.join(HERE, ".."))
import plan_svg as P  # noqa: E402


class BlockoutTests(unittest.TestCase):
    def test_every_group_has_a_colour(self):
        # House A's groups in the blockout palette; INT-04's in plan_svg's until the blockout draws them.
        groups = {p["group"] for p in B.read_csv("props.csv")}
        missing = sorted(g for g in groups if g not in P.PALETTE and not g.startswith("record_"))
        self.assertEqual(missing, [])
        house = {s["group"] for s in B.read_csv("slots.csv") if s["house"] == "house_a"}
        self.assertEqual(sorted(g for g in house if g not in B.PALETTE), [])

    def test_every_room_kind_has_a_floor_colour(self):
        kinds = {r["kind"] for r in B.read_csv("rooms.csv")}
        self.assertEqual(sorted(k for k in kinds if k not in P.FLOOR_COLOUR), [])

    def test_plans_for_every_recipe(self):
        import tempfile
        recipes = sorted({r["house"] for r in B.read_csv("rooms.csv")})
        self.assertEqual(recipes, ["diner", "farmhouse", "house_a", "school", "storefront", "town_hall", "workshop"])
        with tempfile.TemporaryDirectory() as tmp:
            for recipe in recipes:
                out = P.main(["--recipe", recipe, os.path.join(tmp, recipe + ".svg")])
                with open(out, encoding="utf-8") as f:
                    svg = f.read()
                self.assertIn("Apoth/TP", svg)
                self.assertEqual(svg.count("ground floor"), 3)
                # the plans in Docs/ are current (regenerate: plan_svg.py --recipe R Docs/R_looks.svg)
                with open(os.path.join(HERE, "..", "..", "Docs", recipe + "_looks.svg"), encoding="utf-8") as f:
                    self.assertEqual(f.read(), svg, recipe)

    def test_proof_files_name_known_props(self):
        sizes = B.prop_sizes()
        for look in B.LOOKS:
            data = B.load_proof(look)
            self.assertEqual(data["look"], look)
            self.assertEqual(data["credit"], "A game by Apoth/TP")
            for p in data["placements"]:
                self.assertIn(p["prop"], sizes)

    def test_box_sits_on_its_base(self):
        loc, rot, scale = B.box_transform({"x": 10, "y": 20, "z": 40, "yaw": 90}, (200, 90, 85))
        self.assertEqual(loc, (10, 20, 40 + 42.5))
        self.assertEqual(scale, (0.9, 2.0, 0.85))
        self.assertEqual(rot, (0.0, 0.0, 90.0))
        loc, rot, scale = B.box_transform({"x": 0, "y": 0, "z": 40, "yaw": 0, "tilt": 90}, (80, 32, 180))
        self.assertEqual(loc[2], 40 + 16)  # a fallen bookcase lies as high as it was deep
        self.assertEqual(rot[1], -90.0)

    def test_mesh_sits_on_its_base(self):
        # INT-02 meshes: pivot at the footprint centre, base at z 0 -> location z is the base
        loc, rot, scale = B.mesh_transform({"x": 10, "y": 20, "z": 40, "yaw": 90}, (200, 90, 85))
        self.assertEqual(loc, (10, 20, 40))
        self.assertEqual(rot, (0.0, 0.0, 90.0))
        self.assertEqual(scale, (1.0, 1.0, 1.0))

    def test_fallen_mesh_matches_the_runtime_pose(self):
        # Libs/Interiors meshPose(centredBox=false): up d/2, forward -h/2, pitch -90
        import math
        for yaw in (0.0, 90.0, 180.0, -45.0):
            loc, rot, _ = B.mesh_transform({"x": 100, "y": 50, "z": 40, "yaw": yaw, "tilt": 90}, (80, 32, 180))
            self.assertEqual(rot, (0.0, -90.0, yaw))
            self.assertAlmostEqual(loc[2], 40 + 16)
            self.assertAlmostEqual(loc[0], 100 - 90 * math.cos(math.radians(yaw)))
            self.assertAlmostEqual(loc[1], 50 - 90 * math.sin(math.radians(yaw)))

    def test_fallen_mesh_centre_where_the_box_was(self):
        # rotating the mesh's centre (0, 0, h/2) by pitch -90 about the pivot lands on the box centre
        import math
        size = (80, 32, 180)
        p = {"x": 0, "y": 0, "z": 0, "yaw": 0, "tilt": 90}
        (mx, my, mz), _, _ = B.mesh_transform(p, size)
        (bx, by, bz), _, _ = B.box_transform(p, size)
        t = math.radians(-90.0)   # UE pitch: x' = x cos t - z sin t, z' = x sin t + z cos t
        vx, vz = 0.0, size[2] / 2.0
        cx = mx + vx * math.cos(t) - vz * math.sin(t)
        cz = mz + vx * math.sin(t) + vz * math.cos(t)
        self.assertAlmostEqual(cx, bx)
        self.assertAlmostEqual(my, by)
        self.assertAlmostEqual(cz, bz)

    def test_prop_mesh_path_matches_the_importer(self):
        import ith_int_import_props as I
        self.assertEqual(B.prop_mesh_path("sofa_floral"), I.mesh_path("sofa_floral"))

    def test_exposure_is_manual(self):
        o = dict(B.exposure_overrides())
        self.assertEqual(o["auto_exposure_method"], "AEM_MANUAL")
        self.assertTrue(o["override_auto_exposure_bias"])

    def test_shell_has_a_floor_and_four_walls_per_room(self):
        rooms = [r for r in B.read_csv("rooms.csv") if r["house"] == "house_a"]
        parts = B.shell(rooms)
        self.assertEqual(len(parts), 5 * len(rooms))
        for kind, r, fl, loc, scale in parts:
            if kind in ("wall_s", "wall_e"):
                self.assertAlmostEqual(scale[2], B.CUT_H / 100.0)
        # partitions are cut too: only the house's outer north and west walls stand full height
        full = [(kind, r["id"]) for kind, r, fl, loc, scale in parts if scale[2] > B.CUT_H / 100.0 + 0.01]
        self.assertIn(("wall_w", "kitchen"), full)
        self.assertNotIn(("wall_w", "living"), full)
        self.assertNotIn(("wall_n", "dining"), full)

    def test_wall_things_on_cut_walls_hide(self):
        rooms = {r["id"]: r for r in B.read_csv("rooms.csv") if r["house"] == "house_a"}
        curtain = {"group": "curtains", "kind": "furniture", "x": 278, "y": -50, "z": 40, "floor": 0, "room": "living"}
        self.assertTrue(B.on_cut_wall(curtain, rooms["living"]))
        clock = {"group": "wall_clock", "kind": "furniture", "x": -274, "y": -55, "z": 230, "floor": 0, "room": "dining"}
        self.assertFalse(B.on_cut_wall(clock, rooms["dining"]))   # on the outer west wall
        sofa = {"group": "sofa", "kind": "furniture", "x": 60, "y": 25, "z": 40, "floor": 0, "room": "living"}
        self.assertFalse(B.on_cut_wall(sofa, rooms["living"]))

    def test_lamps_follow_lights(self):
        lamp = {"group": "ceiling_light", "prop": "ceiling_light_shade", "slot": "liv_light"}
        self.assertFalse(B.lamp_on(lamp, 0.0))
        self.assertTrue(B.lamp_on(lamp, 1.0))
        self.assertFalse(B.lamp_on({"group": "sofa", "prop": "sofa_corduroy"}, 1.0))

    def test_cameras_look_down_from_the_south_east(self):
        for view in B.VIEWS:
            loc, rot = B.camera(view)
            li = B.LOOKS.index(view[1]) if view[1] else 0
            ox, oy = B.offset(li, view[2])
            self.assertGreater(loc[2], B.FLOOR_Z[view[2]] + 200, view[0])
            self.assertGreater(loc[0], view[3] + ox, view[0])   # east of the target
            self.assertLess(loc[1], view[4] + oy, view[0])      # south of it

    def test_ageing_fades_colour(self):
        new = B.aged("#7A5A3A", {"Fade": 0, "Grime": 0})
        old = B.aged("#7A5A3A", {"Fade": 0.8, "Grime": 0})
        self.assertGreater(sum(old), sum(new))


if __name__ == "__main__":
    unittest.main()
