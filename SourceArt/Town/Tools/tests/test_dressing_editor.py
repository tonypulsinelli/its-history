"""The dressing editor script (ith_town_dressing) imports without Unreal and dresses every level.
Run: python3 -m unittest SourceArt/Town/Tools/tests/test_dressing_editor.py -v"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import towngen as tg  # noqa: E402
import streetdress  # noqa: E402
import wild  # noqa: E402
import yards  # noqa: E402

sys.path.insert(0, os.path.join(tg.ROOT, "SourceArt", "Town", "Editor"))
import ith_town_dressing as itd  # noqa: E402


class DressingEditorTests(unittest.TestCase):
    def test_plan_covers_every_district_and_zone(self):
        plan = itd.plan()
        levels = [p for p, _ in plan]
        self.assertEqual(len(levels), len(set(levels)))
        self.assertEqual(levels[-1], "/Game/ItsHistory/Town/Levels/L_Town_Terrain")
        for path in levels[:-1]:
            self.assertTrue(path.startswith("/Game/ItsHistory/Town/Levels/LI_Town_"), path)
        names = [n for _, ns in plan for n in ns]
        self.assertEqual(len(names), len(set(names)))
        self.assertEqual(set(plan[-1][1]), {wild.mesh_name(z) for z in wild.ZONES})
        self.assertEqual(itd.label("SM_ITH_Town_Yard_TheFlats"), "ITH_Town_Yard_TheFlats")

    def test_generators_write_what_the_plan_places(self):
        """Every glb the generators write is placed somewhere (none is orphaned)."""
        gen = tg.generate()
        written = set()
        for mod, obj in ((streetdress, streetdress.StreetDress(gen).run()),
                         (yards, yards.Yards(gen).run()),
                         (wild, wild.Wild(gen).run())):
            meshes = obj.meshes if mod is not wild else obj.meshes()
            written |= {m.name for m in meshes.values()}
        placed = {n for _, ns in itd.plan() for n in ns}
        self.assertLessEqual(written, placed)


if __name__ == "__main__":
    unittest.main()
