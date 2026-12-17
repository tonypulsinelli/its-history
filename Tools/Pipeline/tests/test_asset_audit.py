"""Tests for Tools/Pipeline/Editor/asset_audit.py (PIP-04). It's History, a game by Apoth/TP."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Editor"))
import asset_audit  # noqa: E402


def rec(pkg, cls="StaticMesh", tags=None, deps=()):
    return {"package": pkg, "cls": cls, "tags": tags or {}, "deps": list(deps)}


class AuditTest(unittest.TestCase):
    def codes(self, rep):
        return sorted((f["code"], f["package"]) for f in rep["findings"])

    def test_folder_of(self):
        self.assertEqual(asset_audit.folder_of("/Game/ItsHistory/Town/Lots/SM_A"), "ItsHistory/Town")
        self.assertEqual(asset_audit.folder_of("/Game/Megascans/Brick/T_A"), "Megascans")
        self.assertEqual(asset_audit.folder_of("/Game/Thing"), "(root)")

    def test_broken_ref_and_cook_reach(self):
        rep = asset_audit.audit([
            rec("/Game/ItsHistory/Slice/BP_House", "Blueprint",
                deps=["/Game/Megascans/Brick/M_Brick", "/Game/ItsHistory/World/Gone", "/Script/Engine"]),
            rec("/Game/Megascans/Brick/M_Brick", "Material"),
            rec("/Game/Fab/Outfit/SK_Coat", "SkeletalMesh"),
        ])
        self.assertEqual(self.codes(rep), [
            ("BROKEN-REF", "/Game/ItsHistory/Slice/BP_House"),
            ("NOT-COOKED", "/Game/Fab"),
        ])

    def test_textures(self):
        rep = asset_audit.audit([
            rec("/Game/ItsHistory/World/T_ok", "Texture2D", {"Dimensions": "2048x2048"}),
            rec("/Game/ItsHistory/World/T_big", "Texture2D", {"Dimensions": "8192x8192"}),
            rec("/Game/ItsHistory/World/T_npot", "Texture2D", {"Dimensions": "1000x512"}),
            rec("/Game/ItsHistory/World/T_unk", "Texture2D", {}),
        ])
        self.assertEqual(self.codes(rep), [
            ("TEX-BIG", "/Game/ItsHistory/World/T_big"),
            ("TEX-NPOT", "/Game/ItsHistory/World/T_npot"),
        ])
        self.assertEqual(rep["unknown"]["tex_dims"], 1)

    def test_meshes(self):
        rep = asset_audit.audit([
            rec("/Game/ItsHistory/World/SM_heavy", tags={"Triangles": "250,000", "NaniteEnabled": "False"}),
            rec("/Game/ItsHistory/World/SM_nanite", tags={"Triangles": "900000", "NaniteEnabled": "True"}),
            rec("/Game/ItsHistory/World/SM_light", tags={"Triangles": "5000", "NaniteEnabled": "False"}),
            rec("/Game/ItsHistory/World/SM_unk", tags={"Triangles": "500000"}),
        ])
        self.assertEqual(self.codes(rep), [("MESH-HEAVY", "/Game/ItsHistory/World/SM_heavy")])
        self.assertEqual(rep["unknown"]["mesh_nanite"], 1)

    def test_render(self):
        rep = asset_audit.audit([rec("/Game/ItsHistory/Slice/A", deps=["/Game/ItsHistory/Slice/B"])])
        md = asset_audit.render_md(rep)
        self.assertIn("## BROKEN-REF (1)", md)
        self.assertIn("| ItsHistory/Slice | 1 | 1 |", md)


if __name__ == "__main__":
    unittest.main()
