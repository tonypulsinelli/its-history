#!/usr/bin/env python3
"""kitpreview -- contact sheet of the generated kit meshes (for humans).

Reads every .glb written by kitgen.py (so it also proves the files load),
converts back to UE axes and draws each module from the front-right, above,
with flat Lambert shading in its preview slot colour. Chamfer faces (COLOR_0
R = 1) are tinted warm so the edge-wear mask can be checked by eye.

    python3 SourceArt/World/Tools/kitpreview.py [--meshes DIR] [--out PNG]
"""
from __future__ import annotations

import argparse
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
WORLDART = os.path.dirname(HERE)
DEFAULT_MESHES = os.path.join(WORLDART, "Generated", "Meshes")

_COMP = {5126: ("<f4", 4), 5125: ("<u4", 4), 5123: ("<u2", 2), 5121: ("<u1", 1)}
_NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read_glb(path):
    """Return (json_doc, bin_bytes). Raises ValueError on a malformed container."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 20:
        raise ValueError("too short")
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2 or length != len(data):
        raise ValueError("bad glb header")
    jlen, jtype = struct.unpack_from("<II", data, 12)
    if jtype != 0x4E4F534A or jlen % 4:
        raise ValueError("bad JSON chunk")
    doc = json.loads(data[20:20 + jlen].decode("utf-8"))
    off = 20 + jlen
    blen, btype = struct.unpack_from("<II", data, off)
    if btype != 0x004E4942 or blen % 4 or off + 8 + blen != len(data):
        raise ValueError("bad BIN chunk")
    return doc, data[off + 8:off + 8 + blen]


def accessor_array(doc, binary, idx):
    acc = doc["accessors"][idx]
    view = doc["bufferViews"][acc["bufferView"]]
    dt, size = _COMP[acc["componentType"]]
    n = _NCOMP[acc["type"]]
    start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    count = acc["count"]
    arr = np.frombuffer(binary, dtype=dt, count=count * n, offset=start)
    return arr.reshape(count, n) if n > 1 else arr


def load_mesh_ue(path):
    """[(slot, tris UE cm (k,3,3), edge (k,), baseColor)] for one glb."""
    doc, binary = read_glb(path)
    out = []
    for prim in doc["meshes"][0]["primitives"]:
        mat = doc["materials"][prim["material"]]
        pos = accessor_array(doc, binary, prim["attributes"]["POSITION"]).astype(np.float64)
        col = accessor_array(doc, binary, prim["attributes"]["COLOR_0"])
        ind = accessor_array(doc, binary, prim["indices"]).astype(np.int64)
        ue = pos[:, [0, 2, 1]] * 100.0
        tris = ue[ind.reshape(-1, 3)]
        edge = col[ind.reshape(-1, 3)][:, 0, 0] > 0.5
        base = mat["pbrMetallicRoughness"]["baseColorFactor"][:3]
        out.append((mat["name"], tris, edge, base))
    return doc, out


def lin_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def render(path, cell=220):
    doc, prims = load_mesh_ue(path)
    size = doc["nodes"][0]["extras"]["ith_size_cm"]
    yaw, pitch = math.radians(35), math.radians(28)
    # view from front (+X) right (+Y) above (+Z); screen right = mostly +Y
    fwd = np.array([-math.cos(pitch) * math.cos(yaw), -math.cos(pitch) * math.sin(yaw), -math.sin(pitch)])
    right = np.array([-math.sin(yaw), math.cos(yaw), 0.0])
    up = np.cross(right, fwd)
    light = np.array([0.55, -0.35, 0.76])
    light /= np.linalg.norm(light)
    allp = np.concatenate([p[1].reshape(-1, 3) for p in prims])
    centre = 0.5 * (allp.min(0) + allp.max(0))
    sx = (allp - centre) @ right
    sy = (allp - centre) @ up
    scale = 0.84 * cell / max(sx.max() - sx.min(), sy.max() - sy.min(), 1e-6)
    ox = cell / 2 - scale * 0.5 * (sx.max() + sx.min())
    oy = cell / 2 + scale * 0.5 * (sy.max() + sy.min())
    img = Image.new("RGB", (cell, cell), (238, 233, 220))
    dr = ImageDraw.Draw(img)
    polys = []
    for slot, tris, edge, base in prims:
        n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        # glTF winding is CCW in right-handed space; in UE (mirrored) it is CW,
        # so the outward normal is the negated cross product here.
        n = -n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        vis = (n @ fwd) < 0
        shade = 0.35 + 0.65 * np.clip(n @ light, 0, 1)
        for t, s, e, v in zip(tris, shade, edge, vis):
            if not v:
                continue
            c = np.array(base) * s
            if e:
                c = c * 0.6 + np.array([0.9, 0.45, 0.15]) * 0.4 * s
            rgb = tuple(int(255 * x) for x in lin_to_srgb(c))
            depth = float(((t - centre) @ fwd).mean())
            pts = [(ox + scale * ((p - centre) @ right), oy - scale * ((p - centre) @ up)) for p in t]
            polys.append((depth, pts, rgb))
    polys.sort(key=lambda x: -x[0])
    for _, pts, rgb in polys:
        dr.polygon(pts, fill=rgb, outline=rgb)
    return img, size


def contact_sheet(mesh_dir, out_path, cell=220, cols=7):
    files = sorted(f for f in os.listdir(mesh_dir) if f.endswith(".glb"))
    rows = math.ceil(len(files) / cols)
    label_h = 30
    sheet = Image.new("RGB", (cols * cell, rows * (cell + label_h) + 40), (250, 247, 240))
    dr = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.load_default(size=12)
        big = ImageFont.load_default(size=18)
    except TypeError:  # Pillow < 10.1
        font = big = ImageFont.load_default()
    dr.text((10, 10), "It's History -- placeholder kit (kitgen)  |  orange = chamfer/edge-wear faces  |  A game by Apoth/TP",
            fill=(40, 40, 50), font=big)
    for i, f in enumerate(files):
        img, size = render(os.path.join(mesh_dir, f), cell)
        x, y = (i % cols) * cell, 40 + (i // cols) * (cell + label_h)
        sheet.paste(img, (x, y))
        dr.text((x + 4, y + cell + 2), f[:-4], fill=(30, 30, 30), font=font)
        dr.text((x + 4, y + cell + 15), "x".join(str(int(s)) for s in size) + " cm", fill=(110, 110, 110), font=font)
    sheet.save(out_path)
    return out_path


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--meshes", default=DEFAULT_MESHES)
    ap.add_argument("--out", default=None)
    a = ap.parse_args(argv)
    out = a.out or os.path.join(a.meshes, "kit_preview.png")
    print("kitpreview:", contact_sheet(a.meshes, out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
