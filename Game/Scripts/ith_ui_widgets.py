"""ith_ui_widgets -- make the UI studio's editor assets: fonts, theme, Widget Blueprints (A game by Apoth/TP).

Not yet proven on Tony's PC: the first Unreal runner pass makes it count.

What it does, in order (safe to re-run; it only touches /Game/ItsHistory/UI):
  1. Imports the bundled fonts (SourceArt/UI/Fonts/<Family>/<Family>-<Weight>.ttf,
     all SIL OFL 1.1, see SourceArt/UI/LICENSES.md) as Font Face assets:
     /Game/ItsHistory/UI/Fonts/<Family>/FF_IH_<Family>_<Weight>.
  2. Tries to make one composite Font per family, /Game/ItsHistory/UI/Fonts/F_IH_<Family>,
     with a typeface entry per weight. UE's Python may not be able to fill a
     composite font (FCompositeFont / FFontData are not Blueprint types); if it
     can't, no F_IH_ asset is left behind and the game builds the same composite
     at runtime from the Font Faces (UIhUITheme::ResolveFamilyFont, step 3).
  3. Creates (or updates) the theme, /Game/ItsHistory/UI/Theme/DA_IH_UITheme
     (UIhUITheme): colours reset to the tokens in code, and the role fonts
     (Title, UI, Record, Handwriting, PlainNotebook) pointed at the F_IH_ fonts
     when step 2 made them (left empty otherwise; the theme then finds the Font Faces).
  4. Creates the Widget Blueprints the UI subsystem loads (UIhUISettings paths):
       /Game/ItsHistory/UI/Layout/WBP_PrimaryLayout   parent UIhPrimaryLayout
       /Game/ItsHistory/UI/Screens/WBP_Hud ... WBP_NewRun, WBP_BuildBuy, WBP_GameplayCard, WBP_Day  parent UIh<Name>Screen
     with empty widget trees, compiled and saved. An empty tree means the C++
     class builds its designed layout itself (code-first); open a WBP in the
     designer to replace it with your own. An existing WBP is never rebuilt,
     only re-parented if its parent class is wrong and recompiled.

Prints, last:  IH_UI_WIDGETS=OK <n> assets      (n = fonts + theme + widget blueprints)
          or:  IH_UI_WIDGETS=FAIL <reason>

Run: runner run_script step, or the Output Log: py "<repo>/Game/Scripts/ith_ui_widgets.py"
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))

try:
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

UI_ROOT = "/Game/ItsHistory/UI"
FONTS_PATH = UI_ROOT + "/Fonts"
THEME_PATH = UI_ROOT + "/Theme"
THEME_NAME = "DA_IH_UITheme"
THEME_CLASS = "/Script/ItsHistoryUI.IhUITheme"
FONT_SOURCE = os.path.join(REPO, "SourceArt", "UI", "Fonts")

# Family -> weights shipped in SourceArt/UI/Fonts (must match UIhUITheme's FamilyFor).
FONT_FAMILIES = {
    "BigShouldersDisplay": ["Regular", "Bold", "ExtraBold", "Black"],
    "Inter": ["Regular", "Medium", "SemiBold", "Bold"],
    "IBMPlexMono": ["Regular", "Medium", "SemiBold", "Bold"],
    "Caveat": ["Regular", "Bold"],
}

# UIhUITheme font property -> (family, default typeface).
THEME_FONTS = {
    "TitleFont": ("BigShouldersDisplay", "Black"),
    "UIFont": ("Inter", "Regular"),
    "RecordFont": ("IBMPlexMono", "Regular"),
    "HandwritingFont": ("Caveat", "Regular"),
    "PlainNotebookFont": ("Inter", "Regular"),
}

# (asset folder, asset name, parent class path). Paths match UIhUISettings' defaults
# ("/Game/ItsHistory/UI/<Folder>/<Name>.<Name>_C").
WIDGETS = [
    ("Layout", "WBP_PrimaryLayout", "/Script/ItsHistoryUI.IhPrimaryLayout"),
    ("Screens", "WBP_Hud", "/Script/ItsHistoryUI.IhHudScreen"),
    ("Screens", "WBP_Wheel", "/Script/ItsHistoryUI.IhWheelScreen"),
    ("Screens", "WBP_Notebook", "/Script/ItsHistoryUI.IhNotebookScreen"),
    ("Screens", "WBP_People", "/Script/ItsHistoryUI.IhPeopleScreen"),
    ("Screens", "WBP_Death", "/Script/ItsHistoryUI.IhDeathScreen"),
    ("Screens", "WBP_TimeSkip", "/Script/ItsHistoryUI.IhTimeSkipScreen"),
    ("Screens", "WBP_Rebirth", "/Script/ItsHistoryUI.IhRebirthScreen"),
    ("Screens", "WBP_Achievements", "/Script/ItsHistoryUI.IhAchievementsScreen"),
    ("Screens", "WBP_Settings", "/Script/ItsHistoryUI.IhSettingsScreen"),
    ("Screens", "WBP_Title", "/Script/ItsHistoryUI.IhTitleScreen"),
    ("Screens", "WBP_NewRun", "/Script/ItsHistoryUI.IhNewRunScreen"),
    ("Screens", "WBP_BuildBuy", "/Script/ItsHistoryUI.IhBuildBuyScreen"),
    ("Screens", "WBP_GameplayCard", "/Script/ItsHistoryUI.IhGameplayCardScreen"),
    ("Screens", "WBP_Day", "/Script/ItsHistoryUI.IhDayScreen"),
]


# --- plan (pure Python, tested without unreal) ---------------------------------------------

def font_file(family: str, weight: str, root: str = FONT_SOURCE) -> str:
    return os.path.join(root, family, f"{family}-{weight}.ttf")


def font_face_asset(family: str, weight: str) -> tuple[str, str]:
    """(package folder, asset name) of one imported Font Face."""
    return f"{FONTS_PATH}/{family}", f"FF_IH_{family}_{weight}"


def font_asset(family: str) -> tuple[str, str]:
    """(package folder, asset name) of a family's composite Font."""
    return FONTS_PATH, f"F_IH_{family}"


def widget_object_path(folder: str, name: str) -> str:
    """The object path UIhUISettings soft-references (the generated class)."""
    return f"{UI_ROOT}/{folder}/{name}.{name}_C"


def plan(root: str = FONT_SOURCE) -> dict:
    """Everything the script would make, and which font files are missing."""
    faces, missing = [], []
    for family, weights in FONT_FAMILIES.items():
        for weight in weights:
            src = font_file(family, weight, root)
            if os.path.isfile(src):
                faces.append((family, weight, src) + font_face_asset(family, weight))
            else:
                missing.append(src)
    widgets = [(f"{UI_ROOT}/{folder}", name, parent) for folder, name, parent in WIDGETS]
    for path, _, _ in widgets:
        assert path.startswith(UI_ROOT + "/"), path
    return {
        "faces": faces,
        "missing_fonts": missing,
        "theme": (THEME_PATH, THEME_NAME, THEME_CLASS),
        "widgets": widgets,
    }


def result_line(ok: bool, count: int = 0, reason: str = "") -> str:
    return f"IH_UI_WIDGETS=OK {count} assets" if ok else f"IH_UI_WIDGETS=FAIL {reason}"


# --- editor --------------------------------------------------------------------------------

def log(msg):
    if unreal is not None:
        unreal.log(f"[ith_ui_widgets] {msg}")
    else:
        print(f"[ith_ui_widgets] {msg}")


def _eal():
    return unreal.EditorAssetLibrary


def _asset_tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


def _load(path, name):
    full = f"{path}/{name}"
    return _eal().load_asset(full) if _eal().does_asset_exist(full) else None


def import_font_faces(faces):
    """Step 1. Returns {(family, weight): FontFace}."""
    tasks = []
    for family, weight, src, folder, name in faces:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", src)
        task.set_editor_property("destination_path", folder)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        task.set_editor_property("factory", unreal.FontFileImportFactory())
        tasks.append(task)
    if tasks:
        _asset_tools().import_asset_tasks(tasks)
    out = {}
    for family, weight, _src, folder, name in faces:
        asset = _load(folder, name)
        if asset is None or not isinstance(asset, unreal.FontFace):
            log(f"WARNING {folder}/{name} did not import as a FontFace ({type(asset).__name__ if asset else 'missing'})")
            continue
        out[(family, weight)] = asset
    log(f"font faces: {len(out)} of {len(faces)}")
    return out


def make_composite_fonts(faces):
    """Step 2 (best effort). Returns {family: Font} for the fonts it could fill."""
    made = {}
    for family, weights in FONT_FAMILIES.items():
        entries = [(w, faces[(family, w)]) for w in weights if (family, w) in faces]
        if not entries:
            continue
        folder, name = font_asset(family)
        try:
            typeface_entries = []
            for weight, face in entries:
                data = unreal.FontData()
                data.set_editor_property("font_face_asset", face)
                entry = unreal.TypefaceEntry()
                entry.set_editor_property("name", weight)
                entry.set_editor_property("font", data)
                typeface_entries.append(entry)
            typeface = unreal.Typeface()
            typeface.set_editor_property("fonts", typeface_entries)
            composite = unreal.CompositeFont()
            composite.set_editor_property("default_typeface", typeface)
        except Exception as exc:  # FCompositeFont / FFontData not exposed to Python
            log(f"{name}: composite fonts can't be filled from Python here ({exc}); "
                "the theme builds them at runtime from the Font Faces")
            return {}
        font = _load(folder, name)
        if font is None:
            font = _asset_tools().create_asset(name, folder, unreal.Font, unreal.FontFactory())
        if font is None:
            log(f"WARNING could not create {folder}/{name}")
            continue
        try:
            font.set_editor_property("font_cache_type", unreal.FontCacheType.RUNTIME)
            font.set_editor_property("composite_font", composite)
        except Exception as exc:
            log(f"{name}: could not set the composite ({exc}); removing it, the runtime composite takes over")
            _eal().delete_asset(f"{folder}/{name}")
            continue
        _eal().save_loaded_asset(font)
        made[family] = font
    log(f"composite fonts: {len(made)}")
    return made


def make_theme(fonts):
    """Step 3. Returns the theme asset (or None)."""
    theme_class = unreal.load_class(None, THEME_CLASS)
    if theme_class is None:
        raise RuntimeError(f"{THEME_CLASS} not found (is the ItsHistoryUI module built?)")
    theme = _load(THEME_PATH, THEME_NAME)
    if theme is None:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", theme_class)
        theme = _asset_tools().create_asset(THEME_NAME, THEME_PATH, theme_class, factory)
    if theme is None:
        raise RuntimeError(f"could not create {THEME_PATH}/{THEME_NAME}")
    try:
        theme.call_method("ResetColoursToCodeDefaults")
    except Exception as exc:
        log(f"theme colours left as they are ({exc})")
    for prop, (family, typeface) in THEME_FONTS.items():
        font = fonts.get(family)
        if font is None:
            continue
        try:
            info = theme.get_editor_property(prop)
            info.set_editor_property("font_object", font)
            info.set_editor_property("typeface_font_name", typeface)
            theme.set_editor_property(prop, info)
        except Exception as exc:
            log(f"theme {prop}: {exc}")
    _eal().save_loaded_asset(theme)
    log(f"theme: {THEME_PATH}/{THEME_NAME}")
    return theme


def make_widget(folder, name, parent_path):
    """Step 4, one Widget Blueprint. Returns the asset (or None)."""
    parent = unreal.load_class(None, parent_path)
    if parent is None:
        raise RuntimeError(f"{parent_path} not found (is the ItsHistoryUI module built?)")
    bp = _load(folder, name)
    if bp is None:
        factory = unreal.WidgetBlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        # An empty tree: the C++ class builds its own layout. (Newer editors can
        # add a default root panel; the C++ treats an empty root panel as no tree.)
        try:
            factory.set_editor_property("root_widget_class", None)
        except Exception:
            pass
        bp = _asset_tools().create_asset(name, folder, unreal.WidgetBlueprint, factory)
        if bp is None:
            raise RuntimeError(f"could not create {folder}/{name}")
        log(f"created {folder}/{name} ({parent_path})")
    else:
        try:
            current = bp.get_editor_property("parent_class")
        except Exception:
            current = None
        if current is not None and current != parent:
            try:
                unreal.BlueprintEditorLibrary.reparent_blueprint(bp, parent)
                log(f"re-parented {folder}/{name} to {parent_path}")
            except Exception as exc:
                log(f"WARNING {folder}/{name} has parent {current.get_name()}, could not re-parent ({exc})")
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    _eal().save_loaded_asset(bp)
    return bp


def main():
    try:
        # The TTFs are not in git (fetched and sha256-checked from upstream; see fonts.json).
        sys.path.insert(0, os.path.join(REPO, "SourceArt", "UI", "Tools"))
        import fetch_fonts  # noqa: E402
        ok, n, why = fetch_fonts.fetch(FONT_SOURCE)
        log(f"fonts: {n} present" + ("" if ok else f" (fetch failed: {why}; missing ones fall back to Roboto)"))
        p = plan()
        if p["missing_fonts"]:
            log("missing font files (fonts fall back to Roboto): " + ", ".join(p["missing_fonts"]))
        count = 0
        faces = import_font_faces(p["faces"])
        count += len(faces)
        fonts = make_composite_fonts(faces)
        count += len(fonts)
        make_theme(fonts)
        count += 1
        for path, name, parent in p["widgets"]:
            make_widget(path, name, parent)
            count += 1
        line = result_line(True, count)
    except Exception as exc:  # report, don't hang the runner
        line = result_line(False, reason=str(exc).replace("\n", " "))
    print(line)
    log(line)
    return line


if __name__ == "__main__" and unreal is not None:
    main()
