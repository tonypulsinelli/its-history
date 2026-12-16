#!/usr/bin/env python3
"""lutgen -- per-life colour-grade LUTs for "It's History" (Apoth/TP).

Reads Data/World/grades.json (+ art_tokens.json for the preview) and writes
into SourceArt/World/Generated/LUTs/ (gitignored):

  LUT_ITH_<id>.png        Unreal colour LUT: 256x16 RGB strip of 16 slices of
                          16x16. Slice b (blue = b/15) starts at x = 16*b;
                          inside a slice x -> red = r/15, y -> green = g/15.
                          This is the layout of Unreal's neutral
                          "RGBTable16x1" LUT, so the neutral file is identical
                          to it.
  PP_ITH_<id>.json        Sidecar of non-LUT post-process settings (grain,
                          vignette ...) using UE FPostProcessSettings names.
  grades_manifest.json    Index of everything above.
  grade_preview.png       Contact sheet: each LUT applied to a swatch of the
                          art_tokens palette (LUT only; vignette/grain are not
                          shown because they are not LUT effects).

Ids: neutral, every entry of grades[], and the memory grade (echo).

What a UE LUT maps
------------------
Unreal looks the LUT up with the *display-referred, sRGB-encoded* colour
(after the filmic tonemapper) and the texture is sampled with sRGB decode on,
so a LUT is a map from sRGB-encoded RGB to sRGB-encoded RGB. All maths below
works on that domain; where an operation is defined on light (white balance,
contrast) we decode to linear first and re-encode afterwards.

Grade pipeline (order matters; every step is an identity for the neutral grade)
-----------------------------------------------------------------------------
 1. decode sRGB -> linear
 2. white balance (linear): multiply by K(T) / K(6500) where K is the
    black-body colour (Kang et al. 2002 Planckian-locus fit -> CIE XYZ ->
    linear Rec.709), normalised so its Rec.709
    luminance is 1 (white balance shifts hue, not exposure). Lower Kelvin =
    warmer picture. NOTE: this is the *light colour* reading of
    "temperature"; Unreal's own WhiteTemp works the other way round (it is the
    temperature the camera assumes is white, so 5000 there makes the picture
    *cooler*). The LUT bakes the warm/cool shift, so the sidecar never sets
    WhiteTemp -- do not set it again in UE or the shift is cancelled/doubled.
 3. contrast (linear, log-space pivot): y = 0.18 * (x / 0.18) ** contrast --
    a slope change in log2 exposure around 18 % mid-grey, the same pivot UE's
    own ColorContrast uses; black stays black, mid-grey stays put.
 4. encode linear -> sRGB, clip to [0,1]
    (steps 5-6 deliberately do not clip, so luma stays exact and every
    output channel stays monotonic in its input channel; step 7 clips
    negatives before the gamma power, step 8 clips the result)
 5. saturation (display space, Rec.709 luma weights 0.2126/0.7152/0.0722):
    y = L + s * (x - L)
 6. split toning by luma (display space): add the tint's chroma at the
    pixel's luma, y += strength * w(L) * L * (tint / luma(tint) - 1).
    The offset has zero luma (adds hue, not brightness) and keeps every
    channel monotonic. w_shadow = 1 - smoothstep(0, 0.55, L),
    w_highlight = smoothstep(0.45, 1, L).
 7. lift / gamma / gain per channel (display space, ASC-CDL-like):
    y = (gain * (lift + x * (1 - lift))) ** (1 / gamma)
    lift raises black without moving white, gain scales, gamma > 1 brightens
    the mids.
 8. clip to [0,1], quantise to 8 bit.

Usage
-----
    python3 SourceArt/World/Tools/lutgen.py [--grades PATH] [--tokens PATH] [--out DIR]
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
from typing import Dict, List

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
WORLDART = os.path.dirname(HERE)
DATA_DIR = os.path.join(WORLDART, "..", "..", "Data", "World")
DEFAULT_OUT = os.path.join(WORLDART, "Generated", "LUTs")

LUT_SIZE = 16
REC709 = np.array([0.2126, 0.7152, 0.0722])
MID_GREY = 0.18
GRADE_KEYS = ["lift", "gamma", "gain", "saturation", "contrast", "temperature", "shadow_tint",
              "shadow_tint_strength", "highlight_tint", "highlight_tint_strength", "grain", "vignette"]


# --------------------------------------------------------------------------
# colour helpers
# --------------------------------------------------------------------------
def srgb_to_linear(c):
    c = np.asarray(c, dtype=np.float64)
    return np.where(c <= 0.04045, c / 12.92, np.power((np.maximum(c, 0) + 0.055) / 1.055, 2.4))


def linear_to_srgb(c):
    c = np.clip(np.asarray(c, dtype=np.float64), 0.0, None)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def hex_to_srgb(h: str) -> np.ndarray:
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)])


XYZ_TO_LINEAR_SRGB = np.array([[3.2404542, -1.5371385, -0.4985314],
                               [-0.9692660, 1.8760108, 0.0415560],
                               [0.0556434, -0.2040259, 1.0572252]])


def kelvin_to_xy(kelvin: float):
    """CIE 1931 xy of the Planckian locus (Kang et al. 2002 cubic fit, 1667-25000 K)."""
    t = min(max(float(kelvin), 1667.0), 25000.0)
    if t <= 4000:
        x = -0.2661239e9 / t ** 3 - 0.2343589e6 / t ** 2 + 0.8776956e3 / t + 0.179910
    else:
        x = -3.0258469e9 / t ** 3 + 2.1070379e6 / t ** 2 + 0.2226347e3 / t + 0.240390
    if t <= 2222:
        y = -1.1063814 * x ** 3 - 1.34811020 * x ** 2 + 2.18555832 * x - 0.20219683
    elif t <= 4000:
        y = -0.9549476 * x ** 3 - 1.37418593 * x ** 2 + 2.09137015 * x - 0.16748867
    else:
        y = 3.0817580 * x ** 3 - 5.87338670 * x ** 2 + 3.75112997 * x - 0.37001483
    return x, y


def kelvin_to_linear_rgb(kelvin: float) -> np.ndarray:
    """Approximate black-body colour as linear Rec.709/sRGB primaries, Y = 1."""
    x, y = kelvin_to_xy(kelvin)
    xyz = np.array([x / y, 1.0, (1.0 - x - y) / y])
    return XYZ_TO_LINEAR_SRGB @ xyz


def white_balance_gains(kelvin: float) -> np.ndarray:
    """Linear per-channel gains; exactly [1,1,1] at 6500 K, luminance-neutral."""
    if abs(kelvin - 6500.0) < 1e-9:
        return np.ones(3)
    k = kelvin_to_linear_rgb(kelvin) / kelvin_to_linear_rgb(6500.0)
    return k / float(k @ REC709)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


# --------------------------------------------------------------------------
# grades
# --------------------------------------------------------------------------
def load_json(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def resolve_grades(grades_doc: dict) -> List[dict]:
    """neutral + grades[] + memory grade; missing keys inherit from neutral."""
    neutral = dict(grades_doc["neutral"])
    out = [dict(neutral, id="neutral", label="Neutral", mood="Model Town base look (identity LUT)")]
    for g in grades_doc.get("grades", []):
        out.append({**neutral, **g})
    mem = grades_doc.get("memory_grade")
    if mem:
        out.append({**neutral, **mem, "is_memory_grade": True})
    for g in out:
        missing = [k for k in GRADE_KEYS if k not in g]
        if missing:
            raise ValueError(f"grade {g.get('id')} missing {missing}")
    return out


def apply_grade(rgb: np.ndarray, g: dict) -> np.ndarray:
    """rgb: (..., 3) sRGB-encoded floats in [0,1] -> graded, same domain."""
    x = np.asarray(rgb, dtype=np.float64)
    lin = srgb_to_linear(x)
    lin = lin * white_balance_gains(float(g["temperature"]))
    c = float(g["contrast"])
    if c != 1.0:
        lin = MID_GREY * np.power(np.maximum(lin, 0.0) / MID_GREY, c)
    y = np.clip(linear_to_srgb(lin), 0.0, 1.0)

    s = float(g["saturation"])
    if s != 1.0:
        L = (y @ REC709)[..., None]
        y = L + s * (y - L)  # no clip yet: keeps luma exact for step 6

    for key, w_fn in (("shadow", lambda L: 1.0 - smoothstep(0.0, 0.55, L)),
                      ("highlight", lambda L: smoothstep(0.45, 1.0, L))):
        strength = float(g[f"{key}_tint_strength"])
        if strength <= 0:
            continue
        tint = hex_to_srgb(g[f"{key}_tint"])
        tl = float(tint @ REC709)
        if tl < 1e-4:
            continue
        L = (y @ REC709)[..., None]
        # luma-neutral hue offset: (tint scaled to the pixel's luma) - grey
        offset = L * (tint / tl - 1.0)
        y = y + strength * w_fn(L) * offset

    lift = np.asarray(g["lift"], dtype=np.float64)
    gamma = np.asarray(g["gamma"], dtype=np.float64)
    gain = np.asarray(g["gain"], dtype=np.float64)
    if np.any(lift != 0) or np.any(gamma != 1) or np.any(gain != 1):
        y = gain * (lift + y * (1.0 - lift))
        y = np.power(np.clip(y, 0.0, None), 1.0 / gamma)
    return np.clip(y, 0.0, 1.0)


# --------------------------------------------------------------------------
# LUT layout
# --------------------------------------------------------------------------
def neutral_lut_coords(n: int = LUT_SIZE) -> np.ndarray:
    """(n, n*n, 3) float array: the identity LUT in UE strip layout."""
    x = np.arange(n * n)
    y = np.arange(n)
    X, Y = np.meshgrid(x, y)
    r = (X % n) / (n - 1)
    gch = Y / (n - 1)
    b = (X // n) / (n - 1)
    return np.stack([r, gch, b], axis=-1)


def make_lut(g: dict, n: int = LUT_SIZE) -> np.ndarray:
    """uint8 (n, n*n, 3) LUT image."""
    out = apply_grade(neutral_lut_coords(n), g)
    return np.clip(np.round(out * 255.0), 0, 255).astype(np.uint8)


def lut_to_cube(img: np.ndarray) -> np.ndarray:
    """(n, n*n, 3) strip -> cube[b, g, r, 3] floats 0..1."""
    n = img.shape[0]
    a = img.astype(np.float64) / 255.0
    return a.reshape(n, n, n, 3).transpose(1, 0, 2, 3)  # [g, b, r] -> [b, g, r]


def apply_lut(rgb: np.ndarray, img: np.ndarray) -> np.ndarray:
    """Trilinear LUT lookup like the GPU does (sRGB in -> sRGB out)."""
    cube = lut_to_cube(img)
    n = cube.shape[0]
    p = np.clip(np.asarray(rgb, dtype=np.float64), 0, 1) * (n - 1)
    i0 = np.floor(p).astype(int)
    i0 = np.clip(i0, 0, n - 2)
    f = p - i0
    r0, g0, b0 = i0[..., 0], i0[..., 1], i0[..., 2]
    fr, fg, fb = f[..., 0:1], f[..., 1:2], f[..., 2:3]
    out = 0
    for db, wb in ((0, 1 - fb), (1, fb)):
        for dg, wg in ((0, 1 - fg), (1, fg)):
            for dr, wr in ((0, 1 - fr), (1, fr)):
                out = out + cube[b0 + db, g0 + dg, r0 + dr] * (wb * wg * wr)
    return out


# --------------------------------------------------------------------------
# sidecar
# --------------------------------------------------------------------------
def post_process_sidecar(g: dict, lut_asset: str) -> dict:
    """Non-LUT settings, keyed by UE FPostProcessSettings property names."""
    grain = float(g["grain"])
    vign = float(g["vignette"])
    return {
        "_doc": "Generated by SourceArt/World/Tools/lutgen.py from grades.json. Keys are UE FPostProcessSettings "
                "property names (C++); in UE Python use snake_case (bOverride_X -> override_x). White balance "
                "is baked into the LUT, so WhiteTemp is intentionally NOT set.",
        "id": g["id"],
        "label": g.get("label", g["id"]),
        "mood": g.get("mood", ""),
        "is_memory_grade": bool(g.get("is_memory_grade", False)),
        "lut_texture": lut_asset,
        "settings": {
            "bOverride_ColorGradingLUT": True,
            "ColorGradingLUT": lut_asset,
            "bOverride_ColorGradingIntensity": True,
            "ColorGradingIntensity": 1.0,
            "bOverride_VignetteIntensity": True,
            "VignetteIntensity": vign,
            "bOverride_FilmGrainIntensity": True,
            "FilmGrainIntensity": grain,
        },
        "notes": ["Echo: keeping Echo-amber objects in full colour needs a stencil/custom-depth mask in a "
                  "post material; the LUT alone desaturates everything."] if g.get("is_memory_grade") else [],
    }


# --------------------------------------------------------------------------
# preview
# --------------------------------------------------------------------------
def _font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def build_swatch(tokens: dict, width: int = 640) -> np.ndarray:
    """Procedural test card: palette chips per group, a toy street, ramps."""
    pal = tokens["palette"]
    groups = list(pal.items())
    chip_h = 22
    rows = len(groups)
    ramp_h = 18
    scene_h = 120
    h = scene_h + rows * chip_h + 3 * ramp_h
    img = np.zeros((h, width, 3))
    # toy street scene (sky, houses, roofs, lawn, street) from tokens
    sky = hex_to_srgb(pal["sky"]["day"])
    haze = hex_to_srgb(pal["sky"]["haze"])
    t = np.linspace(0, 1, scene_h)[:, None, None]
    img[:scene_h] = sky * (1 - t) + haze * t
    ground_y = 88
    img[ground_y:scene_h] = hex_to_srgb(pal["ground"]["grass"])
    img[106:scene_h] = hex_to_srgb(pal["street"]["asphalt"])
    img[112:114, ::24] = hex_to_srgb(pal["street"]["line_paint"])
    sidings = list(pal["siding"].values())
    roofs = list(pal["roof"].values())
    trims = list(pal["trim"].values())
    for i in range(8):
        x0 = 12 + i * 78
        wall = hex_to_srgb(sidings[i % len(sidings)])
        roof = hex_to_srgb(roofs[i % len(roofs)])
        trim = hex_to_srgb(trims[i % len(trims)])
        img[46:ground_y, x0:x0 + 60] = wall
        for k in range(22):  # gable
            img[24 + k, x0 + 30 - k - 6:x0 + 30 + k + 6] = roof
        img[44:48, x0 - 4:x0 + 64] = trim
        img[56:70, x0 + 8:x0 + 22] = hex_to_srgb(pal["glass"]["day"])
        img[56:70, x0 + 38:x0 + 52] = hex_to_srgb(pal["glass"]["night_lit"] if i % 3 == 0 else pal["glass"]["day"])
        img[70:ground_y, x0 + 26:x0 + 36] = trim
    # tree blobs
    for i, key in enumerate(["summer", "spring", "autumn_a", "autumn_b"]):
        cx = 70 + i * 156
        yy, xx = np.mgrid[0:scene_h, 0:width]
        blob = (xx - cx) ** 2 + ((yy - 66) * 1.3) ** 2 < 14 ** 2
        img[:scene_h][blob] = hex_to_srgb(pal["foliage"][key])
        img[78:ground_y + 2, cx - 2:cx + 2] = hex_to_srgb(pal["foliage"]["bark"])
    # chips
    y = scene_h
    for _, colours in groups:
        vals = list(colours.values())
        w = width / len(vals)
        for j, hx in enumerate(vals):
            img[y:y + chip_h, int(j * w):int((j + 1) * w)] = hex_to_srgb(hx)
        y += chip_h
    # ramps: grey, hue, skin-ish warm
    ramp = np.linspace(0, 1, width)
    img[y:y + ramp_h] = ramp[None, :, None]
    y += ramp_h
    hue = np.linspace(0, 6, width, endpoint=False)
    hr = np.clip(np.abs(hue - 3) - 1, 0, 1)
    hg = np.clip(2 - np.abs(hue - 2), 0, 1)
    hb = np.clip(2 - np.abs(hue - 4), 0, 1)
    img[y:y + ramp_h] = np.stack([hr, hg, hb], -1)[None]
    y += ramp_h
    warm = hex_to_srgb(pal["siding"]["clay"])
    img[y:y + ramp_h] = (ramp[:, None] * warm)[None]
    return img


def grade_preview(grades: List[dict], luts: Dict[str, np.ndarray], tokens: dict, path: str):
    swatch = build_swatch(tokens)
    sh, sw, _ = swatch.shape
    label_w = 230
    pad = 10
    head = 60
    W = label_w + 2 * sw + 3 * pad
    H = head + len(grades) * (sh + pad) + pad + 22
    sheet = Image.new("RGB", (W, H), (32, 30, 34))
    dr = ImageDraw.Draw(sheet)
    dr.text((pad, 10), "It's History -- per-life colour grades (LUT only, as UE samples it)",
            fill=(240, 232, 214), font=_font(18))
    dr.text((label_w + pad, 38), "left: graded through the 16^3 LUT", fill=(170, 165, 150), font=_font(12))
    dr.text((label_w + sw + 2 * pad, 38), "right: split = neutral | graded", fill=(170, 165, 150), font=_font(12))
    for i, g in enumerate(grades):
        y = head + i * (sh + pad)
        graded = apply_lut(swatch, luts[g["id"]])
        split = swatch.copy()
        split[:, sw // 2:] = graded[:, sw // 2:]
        for k, arr in enumerate((graded, split)):
            im = Image.fromarray(np.clip(np.round(arr * 255), 0, 255).astype(np.uint8))
            sheet.paste(im, (label_w + pad + k * (sw + pad), y))
        dr.line([(label_w + pad + sw + pad + sw // 2, y), (label_w + pad + sw + pad + sw // 2, y + sh)],
                fill=(255, 255, 255), width=1)
        dr.text((pad, y + 4), g.get("label", g["id"]), fill=(250, 240, 220), font=_font(20))
        dr.text((pad, y + 30), g["id"] + (" (memory)" if g.get("is_memory_grade") else ""),
                fill=(232, 163, 61), font=_font(12))
        mood = g.get("mood", "")
        words, line, ly = mood.split(), "", y + 50
        for wd in words:
            if len(line) + len(wd) > 30:
                dr.text((pad, ly), line, fill=(190, 185, 170), font=_font(12))
                ly += 14
                line = ""
            line += wd + " "
        if line:
            dr.text((pad, ly), line, fill=(190, 185, 170), font=_font(12))
        dr.text((pad, ly + 20), f"T {g['temperature']}K  sat {g['saturation']}  con {g['contrast']}",
                fill=(150, 145, 135), font=_font(11))
        dr.text((pad, ly + 34), f"grain {g['grain']}  vignette {g['vignette']} (sidecar)",
                fill=(150, 145, 135), font=_font(11))
    dr.text((pad, H - 20), "A game by Apoth/TP", fill=(140, 135, 125), font=_font(12))
    sheet.save(path)


# --------------------------------------------------------------------------
def generate(grades_path: str, tokens_path: str, out_dir: str, lut_content_path: str = "/Game/ItsHistory/World/LUTs",
             verbose: bool = True) -> dict:
    grades = resolve_grades(load_json(grades_path))
    tokens = load_json(tokens_path)
    os.makedirs(out_dir, exist_ok=True)
    luts = {}
    manifest = {"_doc": "Generated by SourceArt/World/Tools/lutgen.py -- do not edit.", "lut_size": LUT_SIZE,
                "layout": "256x16 strip, slice=blue, x-in-slice=red, y=green (UE RGBTable16x1)", "grades": []}
    for g in grades:
        img = make_lut(g)
        luts[g["id"]] = img
        name = f"LUT_ITH_{g['id']}"
        Image.fromarray(img, "RGB").save(os.path.join(out_dir, name + ".png"))
        asset = f"{lut_content_path}/T_{name}"
        side = post_process_sidecar(g, asset)
        with open(os.path.join(out_dir, f"PP_ITH_{g['id']}.json"), "w", encoding="utf-8") as f:
            json.dump(side, f, indent=2)
        manifest["grades"].append({"id": g["id"], "label": g.get("label"), "lut_png": name + ".png",
                                   "sidecar": f"PP_ITH_{g['id']}.json", "ue_texture": asset,
                                   "is_memory_grade": bool(g.get("is_memory_grade"))})
        if verbose:
            print(f"  {name}.png  + PP_ITH_{g['id']}.json")
    with open(os.path.join(out_dir, "grades_manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
    grade_preview(grades, luts, tokens, os.path.join(out_dir, "grade_preview.png"))
    if verbose:
        print("  grade_preview.png")
    return manifest


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--grades", default=os.path.join(DATA_DIR, "grades.json"))
    ap.add_argument("--tokens", default=os.path.join(DATA_DIR, "art_tokens.json"))
    ap.add_argument("--out", default=DEFAULT_OUT)
    ap.add_argument("-q", "--quiet", action="store_true")
    a = ap.parse_args(argv)
    man = generate(a.grades, a.tokens, a.out, verbose=not a.quiet)
    print(f"lutgen: wrote {len(man['grades'])} LUTs to {a.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
