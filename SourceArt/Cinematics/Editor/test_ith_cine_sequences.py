"""Tests for ith_cine_sequences' pure helpers (stdlib unittest only, no Unreal). A game by Apoth/TP.

    python3 -B SourceArt/Cinematics/Editor/test_ith_cine_sequences.py
"""
from __future__ import annotations

import importlib.util
import math
import os
import sys
sys.dont_write_bytecode = True
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "ith_cine_sequences.py")


def load_script():
    spec = importlib.util.spec_from_file_location("ith_cine_sequences", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


M = load_script()


def tiny_scene(frames=5, cuts=(), fade=True):
    cols = ["t", "x", "y", "z", "pitch", "yaw", "roll", "fov", "fstop", "focusCm"] + (["fade"] if fade else [])
    rows = []
    for i in range(frames):
        r = [i / 30.0, 10.0 * i, 0.0, 100.0, -10.0, 170.0 + 5 * i, 0.0, 40.0, 4.0, 500.0]
        if fade:
            r.append(0.1 * i)
        rows.append(r)
    return {"scene": "Tiny", "fps": 30, "duration": (frames - 1) / 30.0, "frameCount": frames,
            "columns": cols, "frames": rows, "cuts": list(cuts),
            "cues": [{"time": 0.0, "id": "a.start", "arg": 0}, {"time": (frames - 1) / 30.0, "id": "a.end", "arg": 3}]}


class Helpers(unittest.TestCase):
    def test_imports_without_unreal(self):
        self.assertIsNone(M.unreal)

    def test_focal_length(self):
        # 90 degrees: focal = half the sensor width.
        self.assertAlmostEqual(M.focal_length_mm(90), M.SENSOR_WIDTH_MM / 2, places=9)
        # Round trip back to the FOV.
        for fov in (28, 40, 50, 60):
            f = M.focal_length_mm(fov)
            self.assertAlmostEqual(math.degrees(2 * math.atan(0.5 * M.SENSOR_WIDTH_MM / f)), fov, places=9)
        self.assertGreater(M.focal_length_mm(30), M.focal_length_mm(60))

    def test_unwrap(self):
        self.assertEqual(M.unwrap_degrees([170, 179, -179, -170]), [170, 179, 181, 190])
        self.assertEqual(M.unwrap_degrees([-170, 175]), [-170, -185])
        self.assertEqual(M.unwrap_degrees([]), [])

    def test_frames_and_ticks(self):
        self.assertEqual(M.seconds_to_frame(0.0333, 30), 1)
        self.assertEqual(M.seconds_to_frame(5.0, 30), 150)
        self.assertEqual(M.display_to_tick(30, 30), 24000)
        self.assertEqual(M.display_to_tick(1, 30, (60000, 1)), 2000)

    def test_keys_every_frame(self):
        s = tiny_scene(5)
        keys = M.scene_keys(s)
        self.assertEqual([k["frame"] for k in keys], [0, 1, 2, 3, 4])
        k = keys[2]
        self.assertEqual(k["location"], (20.0, 0.0, 100.0))
        self.assertEqual(k["rotation"], (0.0, -10.0, 180.0))  # roll, pitch, yaw
        self.assertAlmostEqual(k["focal"], M.focal_length_mm(40))
        self.assertEqual((k["aperture"], k["focus"]), (4.0, 500.0))
        self.assertAlmostEqual(k["fade"], 0.2)
        self.assertFalse(any(k["constant"] for k in keys))
        self.assertEqual(M.end_frame(s), 5)

    def test_yaw_unwrapped_across_keys(self):
        s = tiny_scene(4)
        s["frames"][3][5] = -175.0  # 185 wrapped
        self.assertEqual(M.scene_keys(s)[3]["rotation"][2], 185.0)

    def test_step_keeps_last_and_cuts(self):
        s = tiny_scene(9, cuts=[5 / 30.0])
        keys = M.scene_keys(s, step=3)
        self.assertEqual([k["frame"] for k in keys], [0, 3, 4, 5, 6, 8])
        self.assertEqual([k["frame"] for k in keys if k["constant"]], [4])

    def test_large_scene_steps_by_two(self):
        self.assertEqual(M.key_step(tiny_scene(M.LARGE_SCENE_FRAMES + 1, fade=False)), 2)
        self.assertEqual(M.key_step(tiny_scene(10)), 1)

    def test_no_fade_column(self):
        self.assertIsNone(M.scene_keys(tiny_scene(3, fade=False))[0]["fade"])

    def test_markers_and_names(self):
        self.assertEqual(M.cue_markers(tiny_scene(5)), [(0, "a.start"), (4, "a.end")])
        self.assertEqual(M.asset_name("Death_Illness"), "LS_ITH_Death_Illness")

    def test_baked_files_parse(self):
        files = M.baked_files()
        self.assertTrue(files, "no baked scenes in " + M.BAKED_DIR)
        for path in files:
            s = M.load_scene(path)
            self.assertEqual(s["fps"], 30)
            self.assertEqual(len(s["frames"]), s["frameCount"])
            self.assertEqual(s["scene"] + ".json", os.path.basename(path))
            keys = M.scene_keys(s)
            self.assertEqual(keys[-1]["frame"], M.end_frame(s) - 1)
            for k in keys:
                self.assertTrue(0 < k["focal"] < 200)
            for frame, label in M.cue_markers(s):
                self.assertTrue(0 <= frame < M.end_frame(s) and label)


if __name__ == "__main__":
    unittest.main()
