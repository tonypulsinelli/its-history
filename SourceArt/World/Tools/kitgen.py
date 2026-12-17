#!/usr/bin/env python3
"""kitgen -- placeholder modular-kit meshes for "It's History" (Apoth/TP).

Reads Data/World/kit.json and writes one binary glTF (.glb) per kit module
(plus one per listed variant) into SourceArt/World/Generated/Meshes/ (gitignored).

Only the Python standard library and numpy are used; the .glb container is
written by hand with struct/json.

Geometry
--------
Every part is a convex solid described as an intersection of half-spaces.
Chamfers are made by adding one extra half-space per convex edge (a plane
that bisects the two faces and cuts a leg of `bevel` cm along each face), so
boxes, prisms, pyramids and hip ends all get the same chunky 4 cm (8 cm on
roofs) bevels from a single code path. Edges whose faces meet at less than
MIN_BEVEL_ANGLE are not bevelled (facets of a faceted curve), and faces
labelled in `no_bevel` (e.g. the +/-Y ends of a wall that tiles along Y) keep
sharp edges so neighbouring modules join without a groove.

Kit coordinates (as in kit.json): Unreal units = centimetres, left-handed,
X out of the facade, Y along the facade (to the right), Z up, pivot at the
bottom-left-back corner, so every module occupies [0,sx] x [0,sy] x [0,sz].

UE -> glTF conversion (documented in README.md as well)
-------------------------------------------------------
glTF 2.0 is right-handed, Y up, metres. We write

    gltf.x = ue.X * 0.01
    gltf.y = ue.Z * 0.01
    gltf.z = ue.Y * 0.01

i.e. swap Y and Z and scale cm -> m. Swapping two axes is a mirror
(determinant -1), which is exactly the left-handed -> right-handed change, so
no extra negation is needed. This is the same mapping Unreal's own glTF
importer/exporter uses (glTF (x, y, z) <-> UE (x, z, y), metres <-> cm), so a
module imported into UE comes back with its pivot at the bottom-left-back
corner and the facade facing +X. Normals use the same swap (no scale).
Because the mirror flips handedness, triangle winding is computed *after*
conversion: each triangle is ordered counter-clockwise around its outward
glTF normal, as glTF requires for front faces.

Vertex attributes
-----------------
POSITION, NORMAL (flat shaded), TEXCOORD_0 and COLOR_0.
* TEXCOORD_0: object-space box projection, 1 UV unit = 100 cm, chosen by the
  face's dominant UE axis: X faces (U=Y, V=-Z), Y faces (U=X, V=-Z),
  Z faces (U=X, V=Y). V runs down the wall so upright textures stay upright.
* COLOR_0 (RGBA float, linear): R = edge-ness (1 on chamfer faces, 0 on flat
  faces) for edge-wear masks; G = height in the module, Z/size_z (0 at the
  pivot, 1 at the top) for ground-up grime/damp; B = per-part random (WLD-09):
  a stable value in [0.02, 0.98], constant over one solid (one m.add() call),
  written for the slots in PART_RANDOM_SLOTS (Foliage: one leaf clump = one
  solid, so M_ITH_Foliage colours and drops leaves clump by clump); 0 on every
  other slot; A = 1.

One glTF primitive per material slot; the material is named after the slot
(Wall, Trim, Roof, Glass, Metal, Sign, Ground) so the Unreal importer creates
matching material slot names.

Usage
-----
    python3 SourceArt/World/Tools/kitgen.py [--kit PATH] [--tokens PATH] [--out DIR]
"""
from __future__ import annotations

import argparse
import itertools
import json
import math
import os
import struct
import sys
import zlib
from typing import Dict, Iterable, List, Optional, Sequence, Tuple

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
WORLDART = os.path.dirname(HERE)
DATA_DIR = os.path.join(WORLDART, "..", "..", "Data", "World")
DEFAULT_OUT = os.path.join(WORLDART, "Generated", "Meshes")

CM_TO_M = 0.01
PART_RANDOM_SLOTS = ("Foliage",)   # slots whose solids get a per-part random in COLOR_0.B
MIN_BEVEL_ANGLE = math.radians(20.0)
EPS = 1e-6
GENERATOR = "ItsHistory kitgen 1.0 (A game by Apoth/TP)"

# Preview colours for glTF viewers only (UE replaces these with MI_ITH_*).
SLOT_PREVIEW = {
    "Wall": ("siding", "cream", 0.0, 0.85),
    "Trim": ("trim", "white", 0.0, 0.6),
    "Roof": ("roof", "slate", 0.0, 0.8),
    "Glass": ("glass", "day", 0.0, 0.1),
    "Metal": ("accent_80s", "chrome", 1.0, 0.25),
    "Sign": ("accent_80s", "awning_red", 0.0, 0.5),
    "Ground": ("ground", "grass", 0.0, 0.95),
}


# --------------------------------------------------------------------------
# Coordinate conversion
# --------------------------------------------------------------------------
def ue_to_gltf_points(p: np.ndarray) -> np.ndarray:
    """UE cm, Z-up, left-handed  ->  glTF m, Y-up, right-handed."""
    p = np.asarray(p, dtype=np.float64)
    return p[..., [0, 2, 1]] * CM_TO_M


def ue_to_gltf_dirs(n: np.ndarray) -> np.ndarray:
    n = np.asarray(n, dtype=np.float64)
    return n[..., [0, 2, 1]]


def gltf_to_ue_points(p: np.ndarray) -> np.ndarray:
    p = np.asarray(p, dtype=np.float64)
    return p[..., [0, 2, 1]] / CM_TO_M


def srgb_hex_to_linear(hexstr: str) -> List[float]:
    h = hexstr.lstrip("#")
    out = []
    for i in range(3):
        c = int(h[2 * i:2 * i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return out


# --------------------------------------------------------------------------
# Convex solids as half-space intersections
# --------------------------------------------------------------------------
class Solid:
    """Intersection of half-spaces n.p <= d, each with a label."""

    def __init__(self, normals: Sequence[Sequence[float]], offsets: Sequence[float],
                 labels: Sequence[str]):
        n = np.asarray(normals, dtype=np.float64)
        lens = np.linalg.norm(n, axis=1)
        self.N = n / lens[:, None]
        self.D = np.asarray(offsets, dtype=np.float64) / lens
        self.labels = list(labels)


def box_solid(lo, hi) -> Solid:
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    if not (x1 > x0 and y1 > y0 and z1 > z0):
        raise ValueError(f"degenerate box {lo} {hi}")
    return Solid(
        [(-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0), (0, 0, -1), (0, 0, 1)],
        [-x0, x1, -y0, y1, -z0, z1],
        ["-x", "+x", "-y", "+y", "-z", "+z"])


_AXES = {"x": (0, 1, 2), "y": (1, 0, 2), "z": (2, 0, 1)}


def prism_solid(axis: str, poly: Sequence[Tuple[float, float]], a: float, b: float) -> Solid:
    """Extrude a convex 2D polygon along `axis` from a to b.

    Polygon coordinates are the two remaining UE axes in order:
    axis x -> (Y, Z), axis y -> (X, Z), axis z -> (X, Y).
    """
    ai, ui, vi = _AXES[axis]
    pts = np.asarray(poly, dtype=np.float64)
    # orient CCW in (u, v)
    area = 0.0
    for i in range(len(pts)):
        p, q = pts[i], pts[(i + 1) % len(pts)]
        area += p[0] * q[1] - q[0] * p[1]
    if area < 0:
        pts = pts[::-1]
    normals, offsets, labels = [], [], []
    for i in range(len(pts)):
        p, q = pts[i], pts[(i + 1) % len(pts)]
        e = q - p
        if np.hypot(*e) < 1e-9:
            continue
        n2 = np.array([e[1], -e[0]])  # outward for CCW
        n3 = [0.0, 0.0, 0.0]
        n3[ui], n3[vi] = n2[0], n2[1]
        normals.append(n3)
        offsets.append(float(n2 @ p))
        labels.append(f"e{i}")
    lo = [0.0, 0.0, 0.0]
    hi = [0.0, 0.0, 0.0]
    lo[ai] = -1.0
    hi[ai] = 1.0
    normals += [lo, hi]
    offsets += [-a, b]
    labels += [f"-{axis}", f"+{axis}"]
    return Solid(normals, offsets, labels)


def plane_through(points: Sequence[Sequence[float]], inside: Sequence[float]):
    """Plane through 3 points, oriented so `inside` satisfies n.p <= d."""
    p0, p1, p2 = (np.asarray(p, dtype=np.float64) for p in points)
    n = np.cross(p1 - p0, p2 - p0)
    d = float(n @ p0)
    if n @ np.asarray(inside, dtype=np.float64) > d:
        n, d = -n, -d
    return n, d


def pyramid_solid(cx: float, cy: float, z0: float, z1: float, radius: float,
                  sides: int, phase: float = 0.0) -> Solid:
    """Regular pyramid, base polygon circumradius `radius` at z0, apex at z1."""
    apex = (cx, cy, z1)
    inside = (cx, cy, z0 + 0.25 * (z1 - z0))
    normals, offsets, labels = [], [], []
    ring = [(cx + radius * math.cos(phase + 2 * math.pi * k / sides),
             cy + radius * math.sin(phase + 2 * math.pi * k / sides), z0) for k in range(sides)]
    for k in range(sides):
        n, d = plane_through([ring[k], ring[(k + 1) % sides], apex], inside)
        normals.append(n)
        offsets.append(d)
        labels.append(f"s{k}")
    normals.append((0, 0, -1))
    offsets.append(-z0)
    labels.append("-z")
    return Solid(normals, offsets, labels)


def _vertices(N: np.ndarray, D: np.ndarray) -> np.ndarray:
    k = len(N)
    tri = np.array(list(itertools.combinations(range(k), 3)), dtype=np.int64)
    A = N[tri]  # (T,3,3)
    b = D[tri]  # (T,3)
    det = np.linalg.det(A)
    ok = np.abs(det) > 1e-9
    A, b = A[ok], b[ok]
    P = np.linalg.solve(A, b[..., None])[..., 0]
    inside = np.all(P @ N.T <= D[None, :] + 1e-6, axis=1)
    P = P[inside]
    if len(P) == 0:
        return P
    key = np.round(P / 1e-5).astype(np.int64)
    _, idx = np.unique(key, axis=0, return_index=True)
    return P[np.sort(idx)]


def _faces(N, D, V, edge_flags):
    faces = []
    on = np.abs(V @ N.T - D[None, :]) < 1e-5  # (m,k)
    for i in range(len(N)):
        pts = V[on[:, i]]
        if len(pts) < 3:
            continue
        n = N[i]
        c = pts.mean(axis=0)
        u = pts[0] - c
        if np.linalg.norm(u) < 1e-9:
            u = pts[1] - c
        u /= np.linalg.norm(u)
        v = np.cross(n, u)
        ang = np.arctan2((pts - c) @ v, (pts - c) @ u)
        pts = pts[np.argsort(ang)]
        # drop collinear points
        keep = []
        m = len(pts)
        for j in range(m):
            a_, b_, c_ = pts[j - 1], pts[j], pts[(j + 1) % m]
            if np.linalg.norm(np.cross(b_ - a_, c_ - b_)) > 1e-7:
                keep.append(b_)
        if len(keep) < 3:
            continue
        faces.append((np.array(keep), n.copy(), bool(edge_flags[i])))
    return faces


def solid_faces(solid: Solid, bevel: float = 0.0, no_bevel: Iterable[str] = ()):
    """Return [(polygon points (k,3), outward normal, is_edge_face)]."""
    N, D = solid.N, solid.D
    V = _vertices(N, D)
    if len(V) < 4:
        raise ValueError("empty or degenerate solid")
    flags = [False] * len(N)
    if bevel > 0:
        widths = [float((V @ n).max() - (V @ n).min()) for n in N]
        bevel = min(bevel, 0.4 * min(widths))
        nb = set(no_bevel)
        on = np.abs(V @ N.T - D[None, :]) < 1e-5
        shared = on.T.astype(np.int32) @ on.astype(np.int32)
        extra_n, extra_d = [], []
        for i in range(len(N)):
            for j in range(i + 1, len(N)):
                if shared[i, j] < 2:
                    continue
                if solid.labels[i] in nb or solid.labels[j] in nb:
                    continue
                cosang = float(N[i] @ N[j])
                if cosang > math.cos(MIN_BEVEL_ANGLE):
                    continue
                s = N[i] + N[j]
                sl = np.linalg.norm(s)
                if sl < 1e-9:
                    continue
                m = s / sl
                delta = bevel * math.sqrt(max(0.0, (1.0 - cosang) / 2.0))
                extra_n.append(m)
                extra_d.append((D[i] + D[j]) / sl - delta)
        if extra_n:
            N = np.vstack([N, np.array(extra_n)])
            D = np.concatenate([D, np.array(extra_d)])
            flags += [True] * len(extra_n)
            V = _vertices(N, D)
    return _faces(N, D, V, flags)


# --------------------------------------------------------------------------
# Mesh building
# --------------------------------------------------------------------------
class ModuleMesh:
    def __init__(self, name: str, size: Sequence[float]):
        self.name = name
        self.size = [float(s) for s in size]
        # slot -> list of (tri (3,3) UE points, UE normal, edge flag, part) where part is
        # COLOR_0.B (per-solid random, 0..1). Callers that build their own 3-tuples
        # (tri, normal, edge) still work: part defaults to 0.0.
        self.slots: Dict[str, List] = {}
        self.slot_order: List[str] = []
        self.part_count: Dict[str, int] = {}

    def part_random(self, slot: str) -> float:
        """Stable per-solid random for COLOR_0.B: hash of (mesh name, slot, solid index), never Python hash()."""
        k = self.part_count.get(slot, 0)
        self.part_count[slot] = k + 1
        x = (zlib.crc32(f"{self.name}|{slot}".encode("utf-8")) + k * 2654435761) & 0xFFFFFFFF
        x ^= x >> 15
        x = (x * 2246822519) & 0xFFFFFFFF
        x ^= x >> 13
        x = (x * 3266489917) & 0xFFFFFFFF
        x ^= x >> 16
        return round(0.02 + 0.96 * x / 4294967296.0, 6)

    # -- primitive helpers -------------------------------------------------
    def add(self, slot: str, solid: Solid, bevel: float = 4.0, no_bevel: Iterable[str] = (),
            part: Optional[float] = None):
        """Add a convex solid. `part` = explicit COLOR_0.B for it (else the per-part random for
        PART_RANDOM_SLOTS, 0 elsewhere)."""
        if slot not in self.slots:
            self.slots[slot] = []
            self.slot_order.append(slot)
        if part is None:
            part = self.part_random(slot) if slot in PART_RANDOM_SLOTS else 0.0
        for poly, n, edge in solid_faces(solid, bevel, no_bevel):
            for k in range(1, len(poly) - 1):
                self.slots[slot].append((np.array([poly[0], poly[k], poly[k + 1]]), n, edge, float(part)))

    def box(self, slot, lo, hi, bevel=4.0, no_bevel=()):
        self.add(slot, box_solid(lo, hi), bevel, no_bevel)

    def prism(self, slot, axis, poly, a, b, bevel=4.0, no_bevel=()):
        self.add(slot, prism_solid(axis, poly, a, b), bevel, no_bevel)

    # -- export --------------------------------------------------------------
    def bounds(self):
        allp = np.concatenate([np.concatenate([t[0] for t in tris]) for tris in self.slots.values()])
        return allp.min(axis=0), allp.max(axis=0)

    def triangle_count(self):
        return sum(len(t) for t in self.slots.values())

    def primitive_arrays(self, slot: str):
        """Flat-shaded arrays for one slot, already converted to glTF space."""
        tris = self.slots[slot]
        pos, nrm, uv, col = [], [], [], []
        sz = max(self.size[2], 1e-6)
        for t in tris:
            tri, n, edge = t[0], t[1], t[2]
            part = t[3] if len(t) > 3 else 0.0
            g = ue_to_gltf_points(tri)
            gn = ue_to_gltf_dirs(n)
            if np.cross(g[1] - g[0], g[2] - g[0]) @ gn < 0:
                tri = tri[[0, 2, 1]]
                g = g[[0, 2, 1]]
            ax = int(np.argmax(np.abs(n)))
            for p_ue, p_g in zip(tri, g):
                pos.append(p_g)
                nrm.append(gn)
                if ax == 0:
                    uv.append((p_ue[1] / 100.0, -p_ue[2] / 100.0))
                elif ax == 1:
                    uv.append((p_ue[0] / 100.0, -p_ue[2] / 100.0))
                else:
                    uv.append((p_ue[0] / 100.0, p_ue[1] / 100.0))
                h = min(1.0, max(0.0, p_ue[2] / sz))
                col.append((1.0 if edge else 0.0, h, part, 1.0))
        pos = np.asarray(pos, dtype=np.float32)
        nrm = np.asarray(nrm, dtype=np.float32)
        nrm /= np.linalg.norm(nrm, axis=1, keepdims=True)
        return (pos, nrm, np.asarray(uv, dtype=np.float32), np.asarray(col, dtype=np.float32),
                np.arange(len(pos), dtype=np.uint32))


# --------------------------------------------------------------------------
# glb writer
# --------------------------------------------------------------------------
GLB_MAGIC = 0x46546C67
CHUNK_JSON = 0x4E4F534A
CHUNK_BIN = 0x004E4942


def write_glb(mesh: ModuleMesh, path: str, palette: Optional[dict] = None, extras: Optional[dict] = None):
    bin_parts: List[bytes] = []
    offset = 0
    buffer_views, accessors = [], []

    def add_view(data: bytes, target: int) -> int:
        nonlocal offset
        pad = (-offset) % 4
        if pad:
            bin_parts.append(b"\x00" * pad)
            offset += pad
        buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data), "target": target})
        bin_parts.append(data)
        offset += len(data)
        return len(buffer_views) - 1

    def add_accessor(arr: np.ndarray, kind: str, target: int, minmax: bool = False) -> int:
        comp = 5125 if arr.dtype == np.uint32 else 5126
        view = add_view(np.ascontiguousarray(arr).tobytes(), target)
        acc = {"bufferView": view, "byteOffset": 0, "componentType": comp,
               "count": int(arr.shape[0]), "type": kind}
        if minmax:
            acc["min"] = [float(v) for v in arr.min(axis=0)]
            acc["max"] = [float(v) for v in arr.max(axis=0)]
        accessors.append(acc)
        return len(accessors) - 1

    materials, primitives = [], []
    for slot in mesh.slot_order:
        pos, nrm, uv, col, idx = mesh.primitive_arrays(slot)
        attrs = {
            "POSITION": add_accessor(pos, "VEC3", 34962, minmax=True),
            "NORMAL": add_accessor(nrm, "VEC3", 34962),
            "TEXCOORD_0": add_accessor(uv, "VEC2", 34962),
            "COLOR_0": add_accessor(col, "VEC4", 34962),
        }
        ind = add_accessor(idx, "SCALAR", 34963)
        accessors[ind]["min"] = [int(idx.min())]
        accessors[ind]["max"] = [int(idx.max())]
        base = [0.8, 0.8, 0.8]
        metal, rough = 0.0, 0.8
        if palette and slot in SLOT_PREVIEW:
            grp, key, metal, rough = SLOT_PREVIEW[slot]
            try:
                base = srgb_hex_to_linear(palette[grp][key])
            except KeyError:
                pass
        materials.append({"name": slot, "pbrMetallicRoughness": {
            "baseColorFactor": [round(c, 6) for c in base] + [1.0],
            "metallicFactor": metal, "roughnessFactor": rough}})
        primitives.append({"attributes": attrs, "indices": ind, "material": len(materials) - 1, "mode": 4})

    binary = b"".join(bin_parts)
    binary += b"\x00" * ((-len(binary)) % 4)
    node_extras = {"ith_size_cm": mesh.size, "ith_pivot": "bottom-left-back",
                   "ith_axes": "glTF(x,y,z) = UE(X,Z,Y) * 0.01", "credit": "A game by Apoth/TP"}
    if extras:
        node_extras.update(extras)
    doc = {
        "asset": {"version": "2.0", "generator": GENERATOR, "copyright": "Apoth/TP"},
        "scene": 0,
        "scenes": [{"name": mesh.name, "nodes": [0]}],
        "nodes": [{"name": mesh.name, "mesh": 0, "extras": node_extras}],
        "meshes": [{"name": mesh.name, "primitives": primitives}],
        "materials": materials,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(binary)}],
    }
    js = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    js += b" " * ((-len(js)) % 4)
    total = 12 + 8 + len(js) + 8 + len(binary)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", GLB_MAGIC, 2, total))
        f.write(struct.pack("<II", len(js), CHUNK_JSON))
        f.write(js)
        f.write(struct.pack("<II", len(binary), CHUNK_BIN))
        f.write(binary)


# --------------------------------------------------------------------------
# Module builders
# --------------------------------------------------------------------------
BEVEL = 4.0
BEVEL_ROOF = 8.0
TILE_Y = ("-y", "+y")          # pieces that continue into the neighbour along Y
TILE_XY = ("-x", "+x", "-y", "+y")


def arc(cx, cy, r, a0, a1, n):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def wall_with_openings(m: ModuleMesh, x0, x1, W, H, openings, slot="Wall", z0=0.0):
    """Unbevelled wall slab spanning Y [0,W], Z [z0,H] with rectangular holes.

    openings: list of (y0, y1, zlo, zhi), non-overlapping in Y.
    """
    ops = sorted(openings)
    y = 0.0
    for (oy0, oy1, oz0, oz1) in ops:
        if oy0 > y:
            m.box(slot, (x0, y, z0), (x1, oy0, H), 0)
        if oz0 > z0:
            m.box(slot, (x0, oy0, z0), (x1, oy1, oz0), 0)
        if oz1 < H:
            m.box(slot, (x0, oy0, oz1), (x1, oy1, H), 0)
        y = oy1
    if y < W:
        m.box(slot, (x0, y, z0), (x1, W, H), 0)


def casing(m, y0, y1, z0, z1, w, x0, x1, slot="Trim", sill=True, sill_x0=None, head=True):
    """Trim frame around an opening (outside the opening)."""
    m.box(slot, (x0, y0 - w, z0), (x1, y0, z1), BEVEL)
    m.box(slot, (x0, y1, z0), (x1, y1 + w, z1), BEVEL)
    if head:
        m.box(slot, (x0, y0 - w - 4, z1), (x1, y1 + w + 4, z1 + w + 2), BEVEL)
    if sill:
        sx0 = x0 if sill_x0 is None else sill_x0
        m.box(slot, (sx0, y0 - w - 6, z0 - w), (x1, y1 + w + 6, z0), BEVEL)


def sash_frame(m, y0, y1, z0, z1, w, x0, x1, slot="Trim"):
    """Frame inside an opening (around the pane)."""
    m.box(slot, (x0, y0, z0), (x1, y0 + w, z1), 2)
    m.box(slot, (x0, y1 - w, z0), (x1, y1, z1), 2)
    m.box(slot, (x0, y0 + w, z0), (x1, y1 - w, z0 + w), 2)
    m.box(slot, (x0, y0 + w, z1 - w), (x1, y1 - w, z1), 2)


def wall_bands(m, sx, sy, sz, face):
    """Base board and frieze that run continuously along Y."""
    m.box("Trim", (0, 0, 0), (sx, sy, 16), BEVEL, TILE_Y)
    m.box("Trim", (0, 0, sz - 14), (sx, sy, sz), BEVEL, TILE_Y)


def b_plinth(m, sx, sy, sz, v):
    m.box("Wall", (0, 0, 0), (sx, sy, sz), BEVEL)


def b_wall_solid(m, sx, sy, sz, v):
    face = sx - 4
    m.box("Wall", (0, 0, 16), (face, sy, sz - 14), 0)
    wall_bands(m, sx, sy, sz, face)


def _window(m, sx, sy, sz, oy0, oy1, oz0, oz1, rails=(), mullions=()):
    face = sx - 4
    wall_with_openings(m, 0, face, sy, sz - 14, [(oy0, oy1, oz0, oz1)], z0=16)
    wall_bands(m, sx, sy, sz, face)
    m.box("Glass", (7, oy0, oz0), (9, oy1, oz1), 0)
    sash_frame(m, oy0, oy1, oz0, oz1, 6, 9, 12)
    for (za, zb) in rails:
        m.box("Trim", (9, oy0 + 6, za), (12, oy1 - 6, zb), 2)
    for (ya, yb) in mullions:
        m.box("Trim", (9, ya, oz0 + 6), (12, yb, oz1 - 6), 2)
    casing(m, oy0, oy1, oz0, oz1, 12, face - 2, sx, sill_x0=8)


def b_wall_window(m, sx, sy, sz, v):
    v = v or "double_hung"
    if v == "double_hung":
        _window(m, sx, sy, sz, 90, 210, 90, 240, rails=[(161, 169)])
    elif v == "picture":
        _window(m, sx, sy, sz, 60, 240, 90, 240)
    elif v == "bay":
        # A true bay projects out of the facade; the 20 cm module depth cannot
        # hold one, so the placeholder is a wide triple light (see README).
        _window(m, sx, sy, sz, 50, 250, 80, 240, mullions=[(113, 121), (179, 187)],
                rails=[(196, 202)])
    else:
        raise ValueError(v)


def _door_leaf(m, y0, y1, z1, glass, knob_y):
    if not glass:
        m.box("Trim", (6, y0, 0), (10, y1, z1), 2)
        m.box("Trim", (10, y0 + 10, 118), (12, y1 - 10, z1 - 14), 2)
        m.box("Trim", (10, y0 + 10, 18), (12, y1 - 10, 104), 2)
    else:
        m.box("Trim", (6, y0, 0), (10, y1, 120), 2)
        m.box("Trim", (10, y0 + 10, 18), (12, y1 - 10, 104), 2)
        m.box("Trim", (6, y0, 120), (10, y0 + 12, z1), 2)
        m.box("Trim", (6, y1 - 12, 120), (10, y1, z1), 2)
        m.box("Trim", (6, y0 + 12, z1 - 12), (10, y1 - 12, z1), 2)
        m.box("Glass", (7, y0 + 12, 120), (9, y1 - 12, z1 - 12), 0)
    m.box("Trim", (10, knob_y - 3, 98), (15, knob_y + 3, 104), 1.5)


def b_wall_door(m, sx, sy, sz, v):
    v = v or "panel"
    face = sx - 4
    oy0, oy1 = (90, 210) if v == "double" else (105, 195)
    oz1 = 260
    wall_with_openings(m, 0, face, sy, sz - 14, [(oy0, oy1, 0, oz1)], z0=16)
    # base board stops at the door casing
    m.box("Trim", (0, 0, 0), (sx, oy0 - 12, 16), BEVEL, ("-y",))
    m.box("Trim", (0, oy1 + 12, 0), (sx, sy, 16), BEVEL, ("+y",))
    m.box("Trim", (0, 0, sz - 14), (sx, sy, sz), BEVEL, TILE_Y)
    m.box("Wall", (0, oy0, 0), (face, oy1, 16), 0)  # floor under the door
    # leaves and transom
    if v == "double":
        mid = 0.5 * (oy0 + oy1)
        _door_leaf(m, oy0, mid - 1, 220, True, mid - 12)
        _door_leaf(m, mid + 1, oy1, 220, True, mid + 12)
    else:
        _door_leaf(m, oy0, oy1, 220, v == "half_glass", oy1 - 12)
    m.box("Trim", (6, oy0, 220), (14, oy1, 228), 2)
    m.box("Glass", (7, oy0, 228), (9, oy1, oz1), 0)
    casing(m, oy0, oy1, 0, oz1, 12, face - 2, sx, sill=False)


def b_shopfront(m, sx, sy, sz, v):
    face = sx - 4
    m.box("Wall", (0, 0, 0), (face + 2, 16, sz), 0, TILE_Y)
    m.box("Wall", (0, sy - 16, 0), (face + 2, sy, sz), 0, TILE_Y)
    m.box("Wall", (0, 16, 0), (face + 2, sy - 16, 50), BEVEL, ("-y", "+y", "-z", "-x"))
    m.box("Wall", (0, 16, 316), (face, sy - 16, sz), 0)
    m.box("Glass", (8, 16, 50), (10, sy - 16, 300), 0)
    metal = [((6, 16, 50), (14, sy - 16, 58)),
             ((6, 16, 248), (14, sy - 16, 256)),
             ((6, 16, 292), (14, sy - 16, 300)),
             ((6, 16, 58), (14, 24, 292)),
             ((6, sy - 24, 58), (14, sy - 16, 292)),
             ((6, 147, 58), (14, 153, 248))]
    for lo, hi in metal:
        m.box("Metal", lo, hi, 2)
    m.box("Trim", (0, 0, 300), (sx, sy, 316), BEVEL, TILE_Y)


def b_lancet(m, sx, sy, sz, v):
    face = sx - 6
    oy0, oy1, oz0, spring, apex = 100.0, 200.0, 150.0, 430.0, 530.0
    mid = 0.5 * (oy0 + oy1)
    m.box("Wall", (0, 0, 30), (face, oy0, sz), 0)
    m.box("Wall", (0, oy1, 30), (face, sy, sz), 0)
    m.box("Wall", (0, oy0, 30), (face, oy1, oz0), 0)
    m.box("Wall", (0, oy0, apex), (face, oy1, sz), 0)
    m.prism("Wall", "x", [(oy0, spring), (mid, apex), (oy0, apex)], 0, face, 0)
    m.prism("Wall", "x", [(oy1, spring), (oy1, apex), (mid, apex)], 0, face, 0)
    m.prism("Glass", "x", [(oy0, oz0), (oy1, oz0), (oy1, spring), (mid, apex), (oy0, spring)], 10, 12, 0)
    # tracery mullion and transom
    m.box("Trim", (12, mid - 3, oz0), (16, mid + 3, apex - 20), 2)
    m.box("Trim", (12, oy0, 300), (16, oy1, 306), 2)
    # frame: jambs + sloped arch boards (offset 12 cm outward)
    w = 12.0
    m.box("Trim", (face - 4, oy0 - w, oz0), (sx, oy0, spring + 6), BEVEL)
    m.box("Trim", (face - 4, oy1, oz0), (sx, oy1 + w, spring + 6), BEVEL)
    d = np.array([mid - oy0, apex - spring])
    d /= np.linalg.norm(d)
    nrm = np.array([-d[1], d[0]]) * w           # outward from the left arch edge
    t = (mid - (oy0 + nrm[0])) / d[0]
    top = spring + nrm[1] + t * d[1]
    m.prism("Trim", "x", [(oy0, spring), (mid, apex), (mid, top), (oy0 + nrm[0], spring + nrm[1])],
            face - 4, sx, BEVEL)
    m.prism("Trim", "x", [(oy1, spring), (oy1 - nrm[0], spring + nrm[1]), (mid, top), (mid, apex)],
            face - 4, sx, BEVEL)
    m.box("Trim", (face - 8, oy0 - 16, oz0 - 10), (sx, oy1 + 16, oz0), BEVEL)
    # plinth course and string course run along Y
    m.box("Trim", (0, 0, 0), (sx, sy, 30), BEVEL, TILE_Y)
    m.box("Trim", (0, 0, 570), (sx, sy, 584), BEVEL, TILE_Y)


def b_band(m, sx, sy, sz, v):
    face = sx - 4
    m.box("Wall", (0, 0, 0), (face, sy, 96), 0)
    m.box("Wall", (0, 0, 232), (face, sy, sz), 0)
    m.box("Glass", (7, 0, 110), (9, sy, 222), 0)
    nose = [(0, 96), (15, 96), (19, 99), (20, 103), (19, 107), (15, 110), (0, 110)]
    m.prism("Metal", "y", nose, 0, sy, 0)
    m.prism("Metal", "y", [(x, z + 126) for x, z in nose], 0, sy, 0)
    m.box("Metal", (face, 0, 58), (face + 2, sy, 64), 0, TILE_Y)
    m.box("Metal", (face, 0, 70), (face + 2, sy, 73), 0, TILE_Y)
    for yc in (75.0, 225.0):
        m.box("Metal", (6, yc - 3, 110), (12, yc + 3, 222), 2)


def b_corner_round(m, sx, sy, sz, v):
    # Quarter cylinder, axis at the back-right corner (X=0, Y=150): the curved
    # face sweeps from the back-left (0,0) round to the front-right (150,150).
    def quarter(r):
        pts = [(0.0, sy)]
        pts += [(r * math.cos(math.radians(a)), sy + r * math.sin(math.radians(a)))
                for a in np.linspace(-90, 0, 13)]
        return pts
    m.prism("Wall", "z", quarter(146), 0, 96, 0)
    ends = ("e0", "e13")  # flat ends that meet the neighbouring walls stay sharp
    m.prism("Metal", "z", quarter(150), 96, 110, 3, ends)
    m.prism("Wall", "z", quarter(146), 110, 222, 0)
    m.prism("Metal", "z", quarter(150), 222, 232, 3, ends)
    m.prism("Wall", "z", quarter(146), 232, sz, 0)


def b_floor(m, sx, sy, sz, v):
    m.box("Trim", (0, 0, 0), (sx, sy, sz), BEVEL)


def b_roof_gable(m, sx, sy, sz, v):
    half = sx / 2.0
    slope = sz / half
    t = 30.0  # vertical slab thickness
    m.prism("Roof", "y", [(0, 0), (t / slope, 0), (half, sz - t), (half, sz)], 0, sy, BEVEL_ROOF, TILE_Y)
    m.prism("Roof", "y", [(sx, 0), (half, sz), (half, sz - t), (sx - t / slope, 0)], 0, sy, BEVEL_ROOF, TILE_Y)
    m.box("Trim", (half - 14, 0, sz - 16), (half + 14, sy, sz), BEVEL_ROOF, TILE_Y)
    m.box("Trim", (0, 0, 0), (10, sy, 18), BEVEL, TILE_Y)
    m.box("Trim", (sx - 10, 0, 0), (sx, sy, 18), BEVEL, TILE_Y)


def b_gable_end(m, sx, sy, sz, v):
    half = sy / 2.0
    slope = sz / half
    m.prism("Wall", "x", [(0, 0), (sy, 0), (half, sz)], 0, sx - 4, 0)
    bt = 14.0
    m.prism("Trim", "x", [(0, 0), (bt / slope, 0), (half, sz - bt), (half, sz)], 0, sx, BEVEL)
    m.prism("Trim", "x", [(sy, 0), (half, sz), (half, sz - bt), (sy - bt / slope, 0)], 0, sx, BEVEL)
    m.box("Trim", (0, half - 8, sz - 14), (sx, half + 8, sz), BEVEL)
    vent = [(half + 22 * math.cos(math.radians(22.5 + 45 * k)), 78 + 22 * math.sin(math.radians(22.5 + 45 * k)))
            for k in range(8)]
    m.prism("Trim", "x", vent, sx - 4, sx - 1, 1.5)


def b_roof_hip(m, sx, sy, sz, v):
    # Hip END: two side slopes (facing -X/+X) and a hipped slope facing -Y;
    # the +Y end is open and joins SM_Roof_Gable_1x1. See README.
    hx = sx / 2.0
    s_x = sz / hx
    s_y = sz / (sy / 2.0)
    roof = Solid([(0, 0, -1), (0, 1, 0), (-s_x, 0, 1), (s_x, 0, 1), (0, -s_y, 1)],
                 [0, sy, 0, s_x * sx, 0],
                 ["-z", "+y", "sl", "sr", "sh"])
    m.add("Roof", roof, BEVEL_ROOF, ("+y", "-z"))
    m.box("Trim", (hx - 14, sy / 2.0 - 8, sz - 16), (hx + 14, sy, sz), BEVEL_ROOF, ("+y",))
    m.box("Trim", (0, 0, 0), (sx, 10, 18), BEVEL)
    m.box("Trim", (0, 10, 0), (10, sy, 18), BEVEL, ("+y",))
    m.box("Trim", (sx - 10, 10, 0), (sx, sy, 18), BEVEL, ("+y",))


def b_roof_flat(m, sx, sy, sz, v):
    m.box("Roof", (0, 0, 0), (sx, sy, sz - 6), BEVEL_ROOF, ("-x", "+x", "-y", "+y"))
    m.box("Roof", (50, 60, sz - 6), (120, 130, sz), BEVEL)
    m.box("Roof", (180, 190, sz - 6), (230, 240, sz), BEVEL)


def b_parapet(m, sx, sy, sz, v):
    m.box("Wall", (0, 0, 0), (sx - 2, sy, sz - 12), 0)
    m.box("Trim", (0, 0, sz - 12), (sx, sy, sz), BEVEL, TILE_Y)


def b_signband(m, sx, sy, sz, v):
    m.box("Sign", (0, 0, 10), (sx - 2, sy, sz - 10), 0, TILE_Y)
    m.box("Trim", (0, 0, 0), (sx, sy, 10), BEVEL, TILE_Y)
    m.box("Trim", (0, 0, sz - 10), (sx, sy, sz), BEVEL, TILE_Y)


def b_awning(m, sx, sy, sz, v):
    v = v or "striped"
    top, drop, val = sz, 34.0, 6.0
    xe = sx - val
    slope = (top - drop) / xe
    th = 8.0
    canvas = [(0, top - th), (0, top), (xe, drop), (xe, drop - th)]
    if v == "striped":
        n = 6
        for i in range(n):
            y0, y1 = sy * i / n, sy * (i + 1) / n
            m.prism("Sign", "y", canvas, y0, y1, 2)
            m.box("Sign", (xe, y0, 0), (sx, y1, drop), 2)
    elif v == "solid":
        m.prism("Sign", "y", canvas, 0, sy, BEVEL, TILE_Y)
        m.box("Sign", (xe, 0, 0), (sx, sy, drop), BEVEL, TILE_Y)
    # metal frame (all variants)
    m.box("Metal", (0, 0, top - 16), (6, sy, top), 2, TILE_Y)
    arm = [(0, top - th - 4), (0, top - th), (xe, drop - th), (xe, drop - th - 4)]
    for yc in (8.0, sy / 2.0, sy - 8.0):
        m.prism("Metal", "y", arm, yc - 2, yc + 2, 1)
    if v == "none_frame":
        m.box("Metal", (xe, 0, drop - th - 4), (sx, sy, drop - th), 1, TILE_Y)
        m.box("Metal", (xe + 2, 4, 0), (sx, 8, drop - th - 4), 1)
        m.box("Metal", (xe + 2, sy - 8, 0), (sx, sy - 4, drop - th - 4), 1)


def b_porch(m, sx, sy, sz, v):
    deck_x = sx - 40.0  # deck depth; the last 40 cm are the steps
    m.box("Wall", (0, 4, 0), (deck_x - 6, sy - 4, 36), 0)
    m.box("Trim", (0, 0, 36), (deck_x, sy, 48), BEVEL, ("-x",))
    # steps (concrete) centred on the stair gap
    m.box("Wall", (deck_x, 110, 0), (deck_x + 20, 190, 32), BEVEL)
    m.box("Wall", (deck_x + 20, 110, 0), (sx, 190, 16), BEVEL)
    posts = [4.0, 98.0, 202.0, sy - 16.0]
    for py in posts:
        m.box("Trim", (deck_x - 16, py, 48), (deck_x - 4, py + 12, 276), BEVEL)
    m.box("Trim", (deck_x - 20, 0, 276), (deck_x, sy, 288), BEVEL)
    m.box("Trim", (0, 0, 288), (deck_x + 12, sy, sz), BEVEL, ("-x",))
    for (ya, yb) in ((16.0, 98.0), (214.0, sy - 16.0)):
        m.box("Trim", (deck_x - 14, ya, 116), (deck_x - 6, yb, 124), 2)
        m.box("Trim", (deck_x - 14, ya, 58), (deck_x - 6, yb, 64), 2)
        n = int((yb - ya) // 16)
        for k in range(n):
            yc = ya + (yb - ya) * (k + 0.5) / n
            m.box("Trim", (deck_x - 12, yc - 2.5, 64), (deck_x - 8, yc + 2.5, 116), 1)


def b_steps(m, sx, sy, sz, v):
    h = sz / 3.0
    for i in range(3):
        m.box("Wall", (0, 0, i * h), (sx * (3 - i) / 3.0, sy, (i + 1) * h), BEVEL)


def b_chimney(m, sx, sy, sz, v):
    m.box("Wall", (6, 6, 0), (sx - 6, sy - 6, sz - 22), BEVEL)
    m.box("Wall", (0, 0, sz - 22), (sx, sy, sz - 8), BEVEL)
    m.box("Wall", (sx / 2 - 12, sy / 2 - 12, sz - 8), (sx / 2 + 12, sy / 2 + 12, sz), 2)


def b_steeple(m, sx, sy, sz, v):
    c = sx / 2.0
    m.box("Trim", (0, 0, 0), (sx, sy, 30), BEVEL)
    m.box("Wall", (30, 30, 30), (sx - 30, sy - 30, 500), BEVEL)
    m.box("Trim", (20, 20, 500), (sx - 20, sy - 20, 520), BEVEL)
    m.box("Wall", (50, 50, 520), (sx - 50, sy - 50, 640), BEVEL)
    m.box("Trim", (40, 40, 640), (sx - 40, sy - 40, 656), BEVEL)
    # belfry louvres on all four faces
    m.box("Trim", (sx - 50, c - 40, 540), (sx - 44, c + 40, 620), 2)
    m.box("Trim", (44, c - 40, 540), (50, c + 40, 620), 2)
    m.box("Trim", (c - 40, sy - 50, 540), (c + 40, sy - 44, 620), 2)
    m.box("Trim", (c - 40, 44, 540), (c + 40, 50, 620), 2)
    # clock face on the facade
    clock = [(c + 42 * math.cos(math.radians(22.5 + 45 * k)), 400 + 42 * math.sin(math.radians(22.5 + 45 * k)))
             for k in range(8)]
    m.prism("Trim", "x", clock, sx - 30, sx - 25, 2)
    # octagonal spire
    m.add("Roof", pyramid_solid(c, c, 656, 884, 112, 8, math.radians(22.5)), BEVEL_ROOF, ("-z",))
    # finial cross reaches the module top
    m.box("Trim", (c - 4, c - 4, 860), (c + 4, c + 4, sz), 1.5)
    m.box("Trim", (c - 4, c - 14, 878), (c + 4, c + 14, 884), 1.5)


def b_portico(m, sx, sy, sz, v):
    m.box("Wall", (0, 0, 0), (sx, sy, 30), BEVEL, ("-x",))
    cols = [60.0, 220.0, 380.0, 540.0]
    xc = sx - 40.0
    for yc in cols:
        m.box("Trim", (xc - 22, yc - 22, 30), (xc + 22, yc + 22, 46), BEVEL)
        m.box("Trim", (xc - 17, yc - 17, 46), (xc + 17, yc + 17, 344), BEVEL)
        m.box("Trim", (xc - 22, yc - 22, 344), (xc + 22, yc + 22, 360), BEVEL)
    m.box("Wall", (0, 0, 360), (sx, sy, 400), BEVEL, ("-x",))
    m.prism("Wall", "x", [(0, 400), (sy, 400), (sy / 2, sz)], 0, sx - 6, BEVEL, ("-x",))
    m.box("Trim", (sx - 8, 0, 396), (sx, sy, 404), 2)
    m.box("Trim", (sx - 24, sy / 2 - 12, sz - 14), (sx, sy / 2 + 12, sz), 2)


def b_roofsign(m, sx, sy, sz, v):
    for yc in (50.0, sy - 50.0):
        m.box("Metal", (10, yc - 10, 0), (30, yc + 10, 60), 2)
    m.box("Metal", (4, 0, 56), (sx - 4, sy, 64), 2)
    m.box("Sign", (8, 0, 64), (32, sy, 200), BEVEL)
    m.box("Metal", (0, 0, 200), (sx, sy, sz), 2)
    for z in (100.0, 150.0):
        m.box("Sign", (32, 60, z), (36, sy - 60, z + 6), 1)
    m.box("Sign", (32, 30, 90), (36, 36, 170), 1)
    m.box("Sign", (32, sy - 36, 90), (36, sy - 30, 170), 1)


def b_headstone(m, sx, sy, sz, v):
    v = v or "round"
    c = sy / 2.0
    if v == "round":
        m.box("Wall", (0, 0, 0), (sx, sy, 10), BEVEL)
        r = 24.0
        poly = [(c - r, 10.0), (c + r, 10.0)] + arc(c, sz - r, r, 0, 180, 12)
        m.prism("Wall", "x", poly, 4, sx - 4, 3)
    elif v == "square":
        m.box("Wall", (0, 0, 0), (sx, sy, 10), BEVEL)
        m.box("Wall", (4, 6, 10), (sx - 4, sy - 6, sz), 3)
    elif v == "cross":
        m.box("Wall", (0, 0, 0), (sx, sy, 16), BEVEL)
        m.box("Wall", (4, c - 6, 16), (sx - 4, c + 6, sz), 3)
        m.box("Wall", (4, 6, 56), (sx - 4, sy - 6, 68), 3)
    elif v == "flat_marker":
        m.box("Wall", (0, 0, 0), (sx, sy, 8), 2)
    elif v == "obelisk":
        m.box("Wall", (0, 10, 0), (sx, sy - 10, 14), BEVEL)
        xc = sx / 2.0
        b0, b1, z0, z1, zt = 8.0, 5.0, 14.0, 78.0, sz
        k = (b0 - b1) / (z1 - z0)
        kp = b1 / (zt - z1)
        nrm, off, lab = [(0, 0, -1)], [-z0], ["-z"]
        for (ax, sgn, ctr) in ((0, 1, xc), (0, -1, xc), (1, 1, c), (1, -1, c)):
            n = [0.0, 0.0, 0.0]
            n[ax] = sgn
            nz = k
            n[2] = nz
            nrm.append(tuple(n))
            off.append(sgn * ctr + b0 + nz * z0)
            lab.append(f"s{ax}{sgn}")
            n2 = [0.0, 0.0, 0.0]
            n2[ax] = sgn
            n2[2] = kp
            nrm.append(tuple(n2))
            off.append(sgn * ctr + kp * zt)
            lab.append(f"p{ax}{sgn}")
        m.add("Wall", Solid(nrm, off, lab), 2, ("-z",))
    else:
        raise ValueError(v)


def b_fence_iron(m, sx, sy, sz, v):
    m.box("Metal", (0, 0, 0), (sx, 8, sz), 1.5)
    m.box("Metal", (2, 0, 10), (sx - 2, sy, 16), 1, TILE_Y)
    m.box("Metal", (2, 0, 116), (sx - 2, sy, 122), 1, TILE_Y)
    n = 19
    for k in range(n):
        yc = 8 + (sy - 8) * (k + 0.5) / n
        m.box("Metal", (3, yc - 1.5, 0), (7, yc + 1.5, sz - 12), 1)
        m.add("Metal", pyramid_solid(5, yc, sz - 12, sz - 1, 3.5, 4, math.radians(45)), 0)


def b_gate_iron(m, sx, sy, sz, v):
    for (y0, y1) in ((0.0, 40.0), (sy - 40.0, sy)):
        m.box("Wall", (0, y0, 0), (sx, y1, sz - 20), BEVEL)
        m.box("Wall", (0, y0 - (2 if y0 > 0 else 0), sz - 20), (sx, y1, sz), BEVEL)
    a, b = 42.0, sy - 42.0
    m.box("Metal", (2, a, 12), (sx - 2, b, 18), 1)
    m.box("Metal", (2, a, 150), (sx - 2, b, 156), 1)
    m.box("Metal", (3, a, 0), (7, a + 6, 200), 1)
    m.box("Metal", (3, b - 6, 0), (7, b, 200), 1)
    m.box("Metal", (3, sy / 2 - 3, 0), (7, sy / 2 + 3, 230), 1)
    n = 16
    for k in range(n):
        t = (k + 0.5) / n
        yc = a + 6 + (b - a - 12) * t
        h = 190 + 40 * math.sin(math.pi * t)
        m.box("Metal", (4, yc - 1.25, 0), (6, yc + 1.25, h), 0.8)


def b_fence_picket(m, sx, sy, sz, v):
    m.box("Trim", (0, 0, 28), (4, sy, 36), 1.5, TILE_Y)
    m.box("Trim", (0, 0, 68), (4, sy, 76), 1.5, TILE_Y)
    n = 20
    for k in range(n):
        y0 = 3 + sy * k / n
        y1 = y0 + 9
        m.prism("Trim", "x", [(y0, 0), (y1, 0), (y1, sz - 8), (0.5 * (y0 + y1), sz), (y0, sz - 8)], 4, sx, 1.5)


def b_mailbox(m, sx, sy, sz, v):
    m.box("Trim", (11, 7, 0), (19, 15, 90), 2)
    r = 12.0
    body = [(0.0, 90.0), (24.0, 90.0)] + arc(12, sz - r, r, 0, 180, 10)
    m.prism("Metal", "x", body, 0, sx, 2)
    m.box("Metal", (12, 24, 98), (15, sy, 114), 1)


def b_mausoleum(m, sx, sy, sz, v):
    m.box("Wall", (0, 0, 0), (sx, sy, 30), BEVEL)
    m.box("Wall", (20, 30, 30), (280, 270, 250), BEVEL)
    for (y0, y1) in ((40, 64), (236, 260)):
        m.box("Trim", (280, y0, 30), (292, y1, 250), BEVEL)
    m.box("Trim", (280, 120, 30), (284, 180, 190), 2)
    m.box("Trim", (276, 112, 190), (290, 188, 202), 2)
    m.box("Trim", (10, 20, 250), (290, 280, 272), BEVEL)
    m.prism("Roof", "x", [(20, 272), (280, 272), (150, 346)], 10, 290, BEVEL_ROOF)
    m.box("Trim", (270, 140, 334), (290, 160, sz), 2)


BUILDERS = {
    "SM_Plinth_1x1": b_plinth,
    "SM_Wall_Solid_1x1": b_wall_solid,
    "SM_Wall_Window_1x1": b_wall_window,
    "SM_Wall_Door_1x1": b_wall_door,
    "SM_Wall_Shopfront_1x1": b_shopfront,
    "SM_Wall_Lancet_1x1": b_lancet,
    "SM_Wall_Band_1x1": b_band,
    "SM_Corner_Round": b_corner_round,
    "SM_Floor_1x1": b_floor,
    "SM_Roof_Gable_1x1": b_roof_gable,
    "SM_Roof_GableEnd_1x1": b_gable_end,
    "SM_Roof_Hip_Corner": b_roof_hip,
    "SM_Roof_Flat_1x1": b_roof_flat,
    "SM_Parapet_1x1": b_parapet,
    "SM_SignBand_1x1": b_signband,
    "SM_Awning_1x1": b_awning,
    "SM_Porch_1x1": b_porch,
    "SM_Steps_1x1": b_steps,
    "SM_Chimney": b_chimney,
    "SM_Steeple": b_steeple,
    "SM_Portico": b_portico,
    "SM_RoofSign_Diner": b_roofsign,
    "SM_Headstone": b_headstone,
    "SM_Fence_Iron_1x1": b_fence_iron,
    "SM_Gate_Iron": b_gate_iron,
    "SM_Fence_Picket_1x1": b_fence_picket,
    "SM_Mailbox": b_mailbox,
    "SM_Mausoleum": b_mausoleum,
}


def generic_builder(m, sx, sy, sz, v, slots):
    """Fallback for modules added to kit.json before a builder exists."""
    m.box(slots[0], (0, 0, 0), (sx, sy, sz), BEVEL)
    for i, s in enumerate(slots[1:]):
        h = min(10.0, sz / (2 * len(slots)))
        m.box(s, (0, 0, sz - h * (i + 1)), (sx, sy, sz - h * i), 0)


def variant_mesh_name(module_id: str, variant: str) -> str:
    return module_id + "_" + "".join(p.capitalize() for p in variant.split("_"))


def build_module(module: dict, variant: Optional[str] = None) -> ModuleMesh:
    mid = module["id"]
    sx, sy, sz = (float(s) for s in module["size"])
    name = mid if variant is None else variant_mesh_name(mid, variant)
    m = ModuleMesh(name, (sx, sy, sz))
    fn = BUILDERS.get(mid)
    if fn is None:
        generic_builder(m, sx, sy, sz, variant, module["slots"])
    else:
        fn(m, sx, sy, sz, variant)
    # keep primitive order = kit slot order (stable material indices)
    order = [s for s in module["slots"] if s in m.slots] + [s for s in m.slot_order if s not in module["slots"]]
    m.slot_order = order
    return m


def load_json(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def merge_module_files(kit: dict, base_dir: str) -> dict:
    """kit.json may list "module_files" (same folder). Their "modules" and "material_slots" are appended,
    so each kit family (buildings, build-mode pieces, street dressing) keeps its own file."""
    for fname in kit.get("module_files", []):
        extra = load_json(os.path.join(base_dir, fname))
        kit["modules"] = kit["modules"] + extra.get("modules", [])
        for slot, spec in extra.get("material_slots", {}).items():
            kit.setdefault("material_slots", {}).setdefault(slot, spec)
    return kit


def load_kit(kit_path: str) -> dict:
    return merge_module_files(load_json(kit_path), os.path.dirname(os.path.abspath(kit_path)))


def register_builder_modules() -> None:
    """Builders for module_files live in sibling files kit_<family>.py, each exposing BUILDERS."""
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import importlib
    for fname in sorted(os.listdir(HERE)):
        if fname.startswith("kit_") and fname.endswith(".py"):
            mod = importlib.import_module(fname[:-3])
            for k, fn in getattr(mod, "BUILDERS", {}).items():
                if k in BUILDERS:
                    raise ValueError(f"{fname}: builder {k} already registered")
                BUILDERS[k] = fn
            for slot, spec in getattr(mod, "SLOT_PREVIEW", {}).items():  # preview colours for new slots
                SLOT_PREVIEW.setdefault(slot, spec)


def generate(kit_path: str, tokens_path: Optional[str], out_dir: str, verbose: bool = True) -> dict:
    kit = load_kit(kit_path)
    palette = load_json(tokens_path)["palette"] if tokens_path and os.path.exists(tokens_path) else None
    os.makedirs(out_dir, exist_ok=True)
    manifest = {"_doc": "Generated by SourceArt/World/Tools/kitgen.py -- do not edit. Units: cm, UE axes.",
                "axes": "glTF(x,y,z) = UE(X,Z,Y) * 0.01", "meshes": []}
    for module in kit["modules"]:
        variants = module.get("variants") or []
        jobs = [(module["id"], None)]
        # base mesh = first variant; every variant also gets its own mesh
        if variants:
            jobs = [(module["id"], variants[0])] + [(variant_mesh_name(module["id"], v), v) for v in variants]
        for name, var in jobs:
            m = build_module(module, var)
            m.name = name
            path = os.path.join(out_dir, name + ".glb")
            write_glb(m, path, palette, {"ith_module": module["id"], "ith_variant": var})
            lo, hi = m.bounds()
            entry = {"name": name, "module": module["id"], "variant": var, "file": name + ".glb",
                     "size_cm": m.size, "slots": m.slot_order, "triangles": m.triangle_count(),
                     "bounds_min_cm": [round(float(v), 3) for v in lo],
                     "bounds_max_cm": [round(float(v), 3) for v in hi]}
            manifest["meshes"].append(entry)
            if verbose:
                print(f"  {name:34s} {m.triangle_count():5d} tris  slots={','.join(m.slot_order)}")
    with open(os.path.join(out_dir, "kit_manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=1)
    return manifest


register_builder_modules()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--kit", default=os.path.join(DATA_DIR, "kit.json"))
    ap.add_argument("--tokens", default=os.path.join(DATA_DIR, "art_tokens.json"))
    ap.add_argument("--out", default=DEFAULT_OUT)
    ap.add_argument("-q", "--quiet", action="store_true")
    args = ap.parse_args(argv)
    man = generate(args.kit, args.tokens, args.out, verbose=not args.quiet)
    print(f"kitgen: wrote {len(man['meshes'])} meshes to {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
