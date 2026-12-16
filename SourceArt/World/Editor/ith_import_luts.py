"""ith_import_luts -- import the per-life colour-grade LUTs into Unreal and
(optionally) apply a grade to a PostProcessVolume (A game by Apoth/TP).

*** UNTESTED IN UE: written against the UE 5.4+ Python API in a cloud
*** container that cannot run Unreal. Check the Output Log on first run.

Prerequisite: python3 SourceArt/World/Tools/lutgen.py  (writes SourceArt/World/Generated/LUTs)

Run from the editor Output Log (Python mode):
    py "<repo>/SourceArt/World/Editor/ith_import_luts.py"              # import all
    py "<repo>/SourceArt/World/Editor/ith_import_luts.py" sunprint     # import all, then
                                                                # apply 'sunprint' to the
                                                                # selected PostProcessVolume(s)
headless:
    UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript
        -script="<repo>/SourceArt/World/Editor/ith_import_luts.py"

Texture settings (UE colour-grading LUT convention)
  * LODGroup         = TEXTUREGROUP_ColorLookupTable
  * MipGenSettings   = NoMipmaps
  * sRGB             = TRUE. The LUT is indexed with the gamma-encoded colour
                       and the engine's own neutral LUT (RGBTable16x1) is an
                       sRGB texture: sampling with sRGB decode returns the
                       linear colour the post-process chain continues with.
                       With sRGB off a neutral LUT would brighten the image.
                       (The brief suggested "no sRGB"; we follow the engine
                       convention -- flip SRGB_ON if your engine build
                       disagrees, and check the neutral LUT is invisible.)
  * Compression      = TC_EditorIcon ("UserInterface2D": uncompressed BGRA8),
                       because block compression visibly bands a 16^3 LUT.
  * Address X/Y      = Clamp, Filter = Bilinear.
Assets: /Game/ItsHistory/World/LUTs/T_LUT_ITH_<id>
"""
from __future__ import annotations

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ith_common as C  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:
    unreal = None

SRGB_ON = True


def read_manifest():
    path = os.path.join(C.LUT_DIR, "grades_manifest.json")
    if not os.path.exists(path):
        raise RuntimeError(f"{path} missing -- run python3 SourceArt/World/Tools/lutgen.py first")
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)["grades"]


def read_sidecar(grade_id: str) -> dict:
    with open(os.path.join(C.LUT_DIR, f"PP_ITH_{grade_id}.json"), "r", encoding="utf-8") as f:
        return json.load(f)


def _enum(enum_cls, *names):
    for n in names:
        if hasattr(enum_cls, n):
            return getattr(enum_cls, n)
    raise AttributeError(f"{enum_cls} has none of {names}")


def configure_lut_texture(tex) -> None:
    tex.set_editor_property("lod_group", _enum(unreal.TextureGroup, "TEXTUREGROUP_COLOR_LOOKUP_TABLE"))
    tex.set_editor_property("mip_gen_settings", _enum(unreal.TextureMipGenSettings, "TMGS_NO_MIPMAPS"))
    tex.set_editor_property("srgb", SRGB_ON)
    tex.set_editor_property("compression_settings",
                            _enum(unreal.TextureCompressionSettings, "TC_EDITOR_ICON", "TC_DEFAULT"))
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)


def import_luts(save: bool = True):
    grades = read_manifest()
    C.ensure_directory(C.LUT_PATH)
    tasks = []
    for g in grades:
        png = os.path.join(C.LUT_DIR, g["lut_png"])
        name = "T_" + os.path.splitext(g["lut_png"])[0]
        tasks.append((name, C.make_import_task(png, C.LUT_PATH, name)))
    C.run_import_tasks([t for _, t in tasks])
    done = []
    for name, _ in tasks:
        tex = C.load_asset_or_none(C.asset_path(C.LUT_PATH, name))
        if tex is None:
            C.warn(f"{name} not found after import")
            continue
        configure_lut_texture(tex)
        if save:
            unreal.EditorAssetLibrary.save_loaded_asset(tex)
        done.append(name)
    C.log(f"ith_import_luts: {len(done)}/{len(tasks)} LUT textures imported")
    return done


# UE C++ FPostProcessSettings name -> Python property name
_PY_NAMES = {
    "bOverride_ColorGradingLUT": "override_color_grading_lut",
    "ColorGradingLUT": "color_grading_lut",
    "bOverride_ColorGradingIntensity": "override_color_grading_intensity",
    "ColorGradingIntensity": "color_grading_intensity",
    "bOverride_VignetteIntensity": "override_vignette_intensity",
    "VignetteIntensity": "vignette_intensity",
    "bOverride_FilmGrainIntensity": "override_film_grain_intensity",
    "FilmGrainIntensity": "film_grain_intensity",
}


def apply_grade_to_volume(volume, grade_id: str) -> None:
    """Copy a grade's LUT + sidecar settings onto a PostProcessVolume actor."""
    side = read_sidecar(grade_id)
    settings = volume.get_editor_property("settings")
    for key, value in side["settings"].items():
        py = _PY_NAMES.get(key)
        if py is None:
            C.warn(f"no python name for {key}; skipped")
            continue
        if key == "ColorGradingLUT":
            value = C.load_asset_or_none(value)
            if value is None:
                C.warn(f"LUT texture {side['lut_texture']} missing -- import first")
                continue
        try:
            settings.set_editor_property(py, value)
        except Exception as exc:  # property renamed in this engine version
            C.warn(f"could not set {py}: {exc}")
    volume.set_editor_property("settings", settings)
    C.log(f"applied grade '{grade_id}' to {volume.get_actor_label()}")


def apply_grade_to_selection(grade_id: str) -> int:
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_selected_level_actors()
    vols = [a for a in actors if isinstance(a, unreal.PostProcessVolume)]
    if not vols:
        C.warn("select a PostProcessVolume to apply a grade")
    for v in vols:
        apply_grade_to_volume(v, grade_id)
    return len(vols)


if __name__ == "__main__":
    if unreal is None:
        print("ith_import_luts must run inside Unreal Editor; manifest has",
              [g["id"] for g in read_manifest()])
    else:
        import_luts()
        args = C.script_args()
        if args:
            apply_grade_to_selection(args[0])
