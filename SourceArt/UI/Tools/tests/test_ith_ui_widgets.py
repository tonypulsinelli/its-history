"""Tests for Game/Scripts/ith_ui_widgets.py, the UI studio's editor script (stdlib unittest only).

    python3 -B -m unittest discover SourceArt/UI/Tools/tests

The script must import without Unreal (unreal = None) and plan exactly the
assets the C++ looks for: UIhUISettings' Widget Blueprint paths, the theme
path, and the font families and weights UIhUITheme resolves.
"""
from __future__ import annotations

import ast
import importlib.util
import os
import re
import sys
sys.dont_write_bytecode = True  # importing Game/Scripts must not leave __pycache__ in the repo
import tempfile
import unittest

TESTS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(TESTS, "..", "..", "..", ".."))
SCRIPT = os.path.join(REPO, "Game", "Scripts", "ith_ui_widgets.py")
UI_SRC = os.path.join(REPO, "Game", "Source", "ItsHistoryUI")
sys.path.insert(0, os.path.join(TESTS, ".."))  # fetch_fonts


def load_script():
    spec = importlib.util.spec_from_file_location("ith_ui_widgets", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def read(*parts):
    with open(os.path.join(*parts), "r", encoding="utf-8") as f:
        return f.read()


class ScriptTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mod = load_script()

    def test_imports_without_unreal(self):
        self.assertIsNone(self.mod.unreal)

    def test_docstring_shape(self):
        doc = ast.get_docstring(ast.parse(read(SCRIPT)))
        self.assertIn("A game by Apoth/TP", doc.splitlines()[0])
        for needle in ("What it does, in order", "Prints, last:", "IH_UI_WIDGETS=OK", "IH_UI_WIDGETS=FAIL", "Run:"):
            self.assertIn(needle, doc)

    def test_widget_paths_match_ui_settings(self):
        settings = read(UI_SRC, "Private", "IhUISettings.cpp")
        expected = set(re.findall(r'WidgetClassPath\(TEXT\("(\w+)"\), TEXT\("(\w+)"\)\)', settings))
        self.assertEqual(len(expected), 15)
        planned = {(folder, name) for folder, name, _ in self.mod.WIDGETS}
        self.assertEqual(planned, expected)
        for folder, name, _ in self.mod.WIDGETS:
            self.assertEqual(self.mod.widget_object_path(folder, name), f"/Game/ItsHistory/UI/{folder}/{name}.{name}_C")

    def test_parent_classes_exist_and_are_not_abstract(self):
        headers = (read(UI_SRC, "Public", "IhScreens.h") + read(UI_SRC, "Public", "IhPrimaryLayout.h")
                   + read(UI_SRC, "Public", "IhBuildBuyScreen.h")
                   + read(UI_SRC, "Public", "IhGameplayCardScreen.h")
                   + read(UI_SRC, "Public", "IhDayScreen.h"))
        for _, _, parent in self.mod.WIDGETS:
            self.assertTrue(parent.startswith("/Script/ItsHistoryUI."), parent)
            cls = "U" + parent.split(".")[-1]
            m = re.search(r"UCLASS\(((?:[^()]|\([^)]*\))*)\)\s*class ITSHISTORYUI_API " + cls + r"\b", headers)
            self.assertIsNotNone(m, cls)
            self.assertNotIn("Abstract", m.group(1), cls)

    def test_build_buy_screen_is_wired(self):
        # WBP_BuildBuy (COL-15): a settings path, a native fallback class, a console
        # name, and the GameMenu layer like the other in-world panels.
        self.assertIn(("Screens", "WBP_BuildBuy", "/Script/ItsHistoryUI.IhBuildBuyScreen"), self.mod.WIDGETS)
        subsystem = read(UI_SRC, "Private", "IhUISubsystem.cpp")
        self.assertIn("case EIhScreen::BuildBuy: return UIhBuildBuyScreen::StaticClass();", subsystem)
        self.assertIn("case EIhScreen::BuildBuy: Soft = &S->BuildBuyScreenClass; break;", subsystem)
        self.assertIn('{TEXT("buildbuy"), EIhScreen::BuildBuy}', subsystem)
        self.assertRegex(subsystem, r"case EIhScreen::BuildBuy: Layer = EIhUILayer::GameMenu;")
        console = read(UI_SRC, "Private", "IhUIConsole.cpp")
        self.assertIn("buildbuy", console)
        self.assertNotIn("<= static_cast<uint8>(EIhScreen::NewRun)", console)

    def test_gameplay_card_screen_is_wired(self):
        # WBP_GameplayCard (UI-07): settings path, native fallback, console name, Modal layer.
        self.assertIn(("Screens", "WBP_GameplayCard", "/Script/ItsHistoryUI.IhGameplayCardScreen"), self.mod.WIDGETS)
        subsystem = read(UI_SRC, "Private", "IhUISubsystem.cpp")
        self.assertIn("case EIhScreen::GameplayCard: return UIhGameplayCardScreen::StaticClass();", subsystem)
        self.assertIn("case EIhScreen::GameplayCard: Soft = &S->GameplayCardScreenClass; break;", subsystem)
        self.assertIn('{TEXT("card"), EIhScreen::GameplayCard}', subsystem)
        self.assertRegex(subsystem, r"case EIhScreen::GameplayCard: Layer = EIhUILayer::Modal;")
        console = read(UI_SRC, "Private", "IhUIConsole.cpp")
        self.assertNotIn("<= static_cast<uint8>(EIhScreen::BuildBuy)", console)

    def test_day_screen_is_wired(self):
        # WBP_Day (UI-09): settings path, native fallback, console name, GameMenu layer, Y key.
        self.assertIn(("Screens", "WBP_Day", "/Script/ItsHistoryUI.IhDayScreen"), self.mod.WIDGETS)
        subsystem = read(UI_SRC, "Private", "IhUISubsystem.cpp")
        self.assertIn("case EIhScreen::Day: return UIhDayScreen::StaticClass();", subsystem)
        self.assertIn("case EIhScreen::Day: Soft = &S->DayScreenClass; break;", subsystem)
        self.assertIn('{TEXT("day"), EIhScreen::Day}', subsystem)
        self.assertRegex(subsystem, r"case EIhScreen::Day: Layer = EIhUILayer::GameMenu;")
        self.assertIn("MapKey(Day, EKeys::Y)", subsystem)
        console = read(UI_SRC, "Private", "IhUIConsole.cpp")
        self.assertIn("static_cast<uint8>(EIhScreen::Day)", console)
        self.assertNotIn("<= static_cast<uint8>(EIhScreen::GameplayCard)", console)

    def test_theme_path_matches_settings(self):
        settings = read(UI_SRC, "Private", "IhUISettings.cpp")
        self.assertIn(f'"{self.mod.THEME_PATH}/{self.mod.THEME_NAME}.{self.mod.THEME_NAME}"', settings)

    def test_fonts_match_theme(self):
        theme = read(UI_SRC, "Private", "IhUITheme.cpp")
        for family, weights in self.mod.FONT_FAMILIES.items():
            quoted = ", ".join(f'TEXT("{w}")' for w in weights)
            self.assertIn(f'TEXT("{family}"), {{{quoted}}}', theme, family)
        self.assertIn(f'"{self.mod.FONTS_PATH}"', read(UI_SRC, "Public", "IhUITheme.h"))

    def test_font_files_and_licences_are_in_the_repo(self):
        p = self.mod.plan()
        self.assertEqual(p["missing_fonts"], [])
        self.assertEqual(len(p["faces"]), sum(len(w) for w in self.mod.FONT_FAMILIES.values()))
        for family in self.mod.FONT_FAMILIES:
            self.assertTrue(os.path.isfile(os.path.join(self.mod.FONT_SOURCE, family, "OFL.txt")), family)
        licences = read(REPO, "SourceArt", "UI", "LICENSES.md")
        for family in ("Big Shoulders Display", "Inter", "IBM Plex Mono", "Caveat"):
            self.assertIn(family, licences)
        self.assertIn("OFL-1.1", licences)

    def test_font_files_are_truetype(self):
        for family, weight, src, _, _ in self.mod.plan()["faces"]:
            with open(src, "rb") as f:
                head = f.read(4)
            if head.startswith(b"version https://git-lfs"):
                self.skipTest("fonts are LFS pointers in this checkout")
            self.assertEqual(head, b"\x00\x01\x00\x00", f"{family}-{weight}")

    def test_plan_reports_missing_fonts(self):
        with tempfile.TemporaryDirectory() as empty:
            p = self.mod.plan(empty)
        self.assertEqual(p["faces"], [])
        self.assertEqual(len(p["missing_fonts"]), 14)

    def test_everything_stays_under_ui_root(self):
        p = self.mod.plan()
        paths = [f[3] for f in p["faces"]] + [p["theme"][0]] + [w[0] for w in p["widgets"]]
        paths.append(self.mod.font_asset("Inter")[0])
        for path in paths:
            self.assertTrue(path.startswith("/Game/ItsHistory/UI/"), path)
        self.assertEqual(self.mod.font_face_asset("Inter", "Bold"), ("/Game/ItsHistory/UI/Fonts/Inter", "FF_IH_Inter_Bold"))
        self.assertEqual(self.mod.font_asset("Caveat"), ("/Game/ItsHistory/UI/Fonts", "F_IH_Caveat"))

    def test_theme_asset_names_match_cpp(self):
        theme = read(UI_SRC, "Private", "IhUITheme.cpp")
        self.assertIn('TEXT("FF_IH_%s_%s")', theme)
        self.assertIn('TEXT("F_IH_%s")', theme)

    def test_result_lines(self):
        self.assertEqual(self.mod.result_line(True, 33), "IH_UI_WIDGETS=OK 33 assets")
        self.assertEqual(self.mod.result_line(False, reason="no module"), "IH_UI_WIDGETS=FAIL no module")


if __name__ == "__main__":
    unittest.main()


class FetchFontsTests(unittest.TestCase):
    def test_manifest_covers_every_family_and_weight(self):
        import fetch_fonts
        paths = {e["path"] for e in fetch_fonts.load_manifest()}
        for family, weights in load_script().FONT_FAMILIES.items():
            for w in weights:
                self.assertIn(f"{family}/{family}-{w}.ttf", paths)

    def test_fetch_checks_hash_and_skips_present_files(self):
        import tempfile, fetch_fonts
        data = b"font-bytes"
        entry = {"path": "Fam/Fam-Regular.ttf", "url": "u", "sha256": fetch_fonts.sha256(data)}
        with tempfile.TemporaryDirectory() as d:
            calls = []
            ok, n, _ = fetch_fonts.fetch(d, [entry], download=lambda u: calls.append(u) or data)
            self.assertTrue(ok); self.assertEqual(n, 1); self.assertEqual(len(calls), 1)
            ok, n, _ = fetch_fonts.fetch(d, [entry], download=lambda u: calls.append(u) or data)
            self.assertTrue(ok); self.assertEqual(len(calls), 1)  # already present: no download
            bad = dict(entry, path="Fam/Fam-Bold.ttf")
            ok, _, why = fetch_fonts.fetch(d, [bad], download=lambda u: b"other")
            self.assertFalse(ok); self.assertIn("sha256", why)
