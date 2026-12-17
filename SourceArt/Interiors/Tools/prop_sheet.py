#!/usr/bin/env python3
"""prop_sheet -- contact sheet of propgen's meshes, rendered without Unreal (A game by Apoth/TP).

Owner: Interiors (INT), INT-02. A tiny orthographic 3/4 software rasteriser (numpy, flat
shading, z-buffer, 2x supersampling) over the .glb files themselves, so it checks what
Unreal will import. Each prop is scaled to fill its cell; the label gives id and w x d x h.

    python3 SourceArt/Interiors/Tools/prop_sheet.py [--meshes DIR] [--out PNG] [--cols N]
        [--cell PX] [--only id1,id2] [--pages DIR]

PNG is written with zlib; labels use Pillow when it is installed (else no labels).
"""
from __future__ import annotations

import argparse
import json
import math
import os
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import propgen  # noqa: E402

BG = np.array([0.93, 0.91, 0.87])
LABEL_H = 18


def to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def camera():
    """glTF space (x front, y up, z = UE Y). Camera front-left-above, looking at the prop."""
    c = np.array([1.0, 0.62, -0.72])
    c /= np.linalg.norm(c)
    f = -c
    up = np.array([0.0, 1.0, 0.0])
    right = np.cross(f, up)
    right /= np.linalg.norm(right)
    upv = np.cross(right, f)
    return c, right, upv


def render_prop(path, size, ss=2):
    """RGB float image (size x size) of one .glb."""
    doc, binary = propgen.read_glb(path)
    c, right, upv = camera()
    light = np.array([0.45, 0.85, -0.25])
    light /= np.linalg.norm(light)
    tris, cols = [], []
    for prim in doc["meshes"][0]["primitives"]:
        a = doc["accessors"][prim["attributes"]["POSITION"]]
        v = doc["bufferViews"][a["bufferView"]]
        pos = np.frombuffer(binary, np.float32, a["count"] * 3, v["byteOffset"]).reshape(-1, 3).astype(np.float64)
        ia = doc["accessors"][prim["indices"]]
        iv = doc["bufferViews"][ia["bufferView"]]
        idx = np.frombuffer(binary, np.uint32, ia["count"], iv["byteOffset"])
        t = pos[idx].reshape(-1, 3, 3)
        mat = doc["materials"][prim["material"]]
        base = np.array(mat["pbrMetallicRoughness"]["baseColorFactor"][:3])
        emissive = "emissiveFactor" in mat
        metal = mat["pbrMetallicRoughness"].get("metallicFactor", 0) > 0.5
        n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        ln = np.linalg.norm(n, axis=1, keepdims=True)
        n = n / np.maximum(ln, 1e-12)
        lam = np.clip(n @ light, 0, 1)
        if emissive:
            shade = 0.9 + 0.1 * lam
        else:
            shade = 0.38 + 0.62 * lam + (0.15 * np.clip(n @ c, 0, 1) if metal else 0)
        tris.append(t)
        cols.append(base[None, :] * shade[:, None])
    T = np.concatenate(tris)
    C = np.concatenate(cols)
    N = size * ss
    sx = T @ right
    sy = T @ upv
    sz = T @ c
    lo = np.array([sx.min(), sy.min()])
    hi = np.array([sx.max(), sy.max()])
    span = max(hi[0] - lo[0], hi[1] - lo[1]) * 1.08
    cx, cy = (lo + hi) / 2
    px = (sx - cx) / span * N + N / 2
    py = N / 2 - (sy - cy) / span * N
    img = np.tile(BG, (N, N, 1))
    zb = np.full((N, N), -1e9)
    # back-face cull (orthographic: faces whose normal points away)
    nz = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]) @ c
    for i in np.nonzero(nz > 0)[0]:
        x0, x1, x2 = px[i]
        y0, y1, y2 = py[i]
        xa, xb = int(max(0, math.floor(min(x0, x1, x2)))), int(min(N - 1, math.ceil(max(x0, x1, x2))))
        ya, yb = int(max(0, math.floor(min(y0, y1, y2)))), int(min(N - 1, math.ceil(max(y0, y1, y2))))
        if xb < xa or yb < ya:
            continue
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-12:
            continue
        gx, gy = np.meshgrid(np.arange(xa, xb + 1) + 0.5, np.arange(ya, yb + 1) + 0.5)
        w0 = ((y1 - y2) * (gx - x2) + (x2 - x1) * (gy - y2)) / den
        w1 = ((y2 - y0) * (gx - x2) + (x0 - x2) * (gy - y2)) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        if not inside.any():
            continue
        z = w0 * sz[i, 0] + w1 * sz[i, 1] + w2 * sz[i, 2]
        sub = zb[ya:yb + 1, xa:xb + 1]
        m = inside & (z > sub)
        sub[m] = z[m]
        img[ya:yb + 1, xa:xb + 1][m] = C[i]
    img = img.reshape(size, ss, size, ss, 3).mean(axis=(1, 3))
    return img


def write_png(path, rgb8):
    h, w, _ = rgb8.shape
    raw = b"".join(b"\x00" + rgb8[y].tobytes() for y in range(h))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def sheet(entries, mesh_dir, cols, cell, title=None):
    rows = (len(entries) + cols - 1) // cols
    top = 28 if title else 0
    H, W = rows * (cell + LABEL_H) + top, cols * cell
    canvas = np.tile(BG, (H, W, 1))
    for k, e in enumerate(entries):
        r, c = divmod(k, cols)
        img = render_prop(os.path.join(mesh_dir, e["file"]), cell)
        y0 = top + r * (cell + LABEL_H)
        canvas[y0:y0 + cell, c * cell:(c + 1) * cell] = img
    rgb8 = (to_srgb(canvas) * 255 + 0.5).astype(np.uint8)
    try:
        from PIL import Image, ImageDraw
        im = Image.fromarray(rgb8)
        d = ImageDraw.Draw(im)
        if title:
            d.text((8, 8), title, fill=(40, 34, 28))
        for k, e in enumerate(entries):
            r, c = divmod(k, cols)
            y0 = top + r * (cell + LABEL_H) + cell
            w, dd, h = e["size"]
            d.text((c * cell + 4, y0 + 3), f"{e['id']} {w:g}x{dd:g}x{h:g} {e['tris']}t", fill=(40, 34, 28))
            d.line([(c * cell, y0 + LABEL_H - 1), ((c + 1) * cell, y0 + LABEL_H - 1)], fill=(200, 194, 184))
        rgb8 = np.asarray(im)
    except ImportError:
        pass
    return rgb8


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--meshes", default=propgen.DEFAULT_OUT)
    ap.add_argument("--out", default=os.path.join(propgen.DEFAULT_OUT, "props_contact_sheet.png"))
    ap.add_argument("--cols", type=int, default=16)
    ap.add_argument("--cell", type=int, default=200)
    ap.add_argument("--only", default="")
    ap.add_argument("--pages", default="", help="also write pages of 30 props at 300 px into this folder")
    a = ap.parse_args(argv)
    with open(os.path.join(a.meshes, propgen.MANIFEST), encoding="utf-8") as f:
        entries = json.load(f)["props"]
    if a.only:
        want = a.only.split(",")
        entries = [e for e in entries if e["id"] in want or e["group"] in want]
    if a.pages:
        os.makedirs(a.pages, exist_ok=True)
        for p in range(0, len(entries), 30):
            write_png(os.path.join(a.pages, f"page_{p // 30:02d}.png"), sheet(entries[p:p + 30], a.meshes, 6, 300))
    out = sheet(entries, a.meshes, a.cols, a.cell,
                title=f"It's History (a game by Apoth/TP) - Interiors props by propgen.py: {len(entries)} meshes")
    os.makedirs(os.path.dirname(os.path.abspath(a.out)) + os.sep, exist_ok=True)
    write_png(a.out, out)
    print(f"prop_sheet: {len(entries)} props -> {a.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
