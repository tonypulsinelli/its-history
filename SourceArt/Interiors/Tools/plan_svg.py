"""plan_svg -- top-down plans of House A in its three Wear looks, from the dresser's proof JSON
(a game by Apoth/TP). Owner: Interiors (INT). No dependencies: writes an SVG.

  python3 SourceArt/Interiors/Tools/plan_svg.py out.svg

Columns: kept, worn, derelict. Rows: ground floor, upstairs. Furniture is drawn at its real
footprint and labelled; clutter as small marks; dust sheets pale; knocked-over things dashed;
Echo objects (from the player's past lives) ringed in Echo amber; readable records in ink blue.
"""
from __future__ import annotations

import html
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "Editor"))
import ith_int_blockout as B  # noqa: E402

SCALE = 0.9          # px per cm
PAD = 40
CELL_W = 600 * SCALE + 2 * PAD
CELL_H = 600 * SCALE + 2 * PAD + 30
ECHO = "#E8A33D"
INK = "#2F7FD1"
PENCIL = "#8B867C"
TITLE = {"kept": "Kept: a young family (Wear 12)", "worn": "Worn: the widow, forty years on (Wear 46)",
         "derelict": "Derelict: years after her death (Wear 71)"}


def hexmix(hexstr, params):
    r, g, b = (max(0, min(255, round(c * 255))) for c in
               [x ** (1 / 2.2) for x in B.aged(hexstr, params)])
    return f"#{r:02x}{g:02x}{b:02x}"


def corners(x, y, w, d, yaw):
    """Footprint corners in cm: w across the front, d along the facing (yaw)."""
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    out = []
    for u, v in ((-w / 2, -d / 2), (w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2)):
        out.append((x + v * c - u * s, y + v * s + u * c))
    return out


def to_px(ox, oy, x, y):
    # plan: +X right, +Y up (north), house body x -300..300, y -200..400
    return ox + PAD + (x + 300) * SCALE, oy + PAD + 30 + (400 - y) * SCALE


def render(out_path):
    rooms = [r for r in B.read_csv("rooms.csv") if r["house"] == "house_a"]
    keep = [k for k in B.read_csv("keepout.csv") if k["house"] == "house_a"]
    props = {p["id"]: p for p in B.read_csv("props.csv")}
    W, H = 3 * CELL_W, 2 * CELL_H + 70
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W:.0f}" height="{H:.0f}" '
           f'viewBox="0 0 {W:.0f} {H:.0f}" font-family="Inter, Arial, sans-serif">',
           f'<rect width="100%" height="100%" fill="#F4EFE4"/>']
    for li, look in enumerate(B.LOOKS):
        data = B.load_proof(look)
        params = data["params"]
        for fl in (0, 1):
            ox, oy = li * CELL_W, fl * CELL_H
            svg.append(f'<text x="{ox + PAD}" y="{oy + PAD + 8}" font-size="15" font-weight="700" fill="#2B2620">'
                       f'{html.escape(TITLE[look])} · {"ground floor" if fl == 0 else "upstairs"}</text>')
            for r in rooms:
                if int(r["floor"]) != fl:
                    continue
                x0, y0 = to_px(ox, oy, float(r["x0"]), float(r["y1"]))
                x1, y1 = to_px(ox, oy, float(r["x1"]), float(r["y0"]))
                floor = hexmix(B.FLOOR_COLOUR.get(r["kind"], "#C8B89A"), params)
                svg.append(f'<rect x="{x0:.1f}" y="{y0:.1f}" width="{x1 - x0:.1f}" height="{y1 - y0:.1f}" '
                           f'fill="{floor}" fill-opacity="0.35" stroke="#2B2620" stroke-width="3"/>')
                svg.append(f'<text x="{x0 + 4:.1f}" y="{y1 - 5:.1f}" font-size="11" fill="{PENCIL}">'
                           f'{html.escape(r["label"])}</text>')
            for k in keep:
                if int(k["floor"]) != fl or not k["id"].startswith(("stair", "void")):
                    continue
                x0, y0 = to_px(ox, oy, float(k["x0"]), float(k["y1"]))
                x1, y1 = to_px(ox, oy, float(k["x1"]), float(k["y0"]))
                svg.append(f'<rect x="{x0:.1f}" y="{y0:.1f}" width="{x1 - x0:.1f}" height="{y1 - y0:.1f}" '
                           f'fill="none" stroke="{PENCIL}" stroke-dasharray="4 3"/>')
            # furniture first (big to small), then clutter and records on top
            items = [p for p in data["placements"] if p["floor"] == fl]
            items.sort(key=lambda p: (p["kind"] != "furniture", -float(props[p["prop"]]["w"]) * float(props[p["prop"]]["d"])))
            for p in items:
                pr = props[p["prop"]]
                w, d = float(pr["w"]), float(pr["d"])
                if p["kind"] == "clutter" and (float(p["z"]) - B.FLOOR_Z[fl] > 150 or d <= 2):
                    # cobwebs, stains, peel: up on walls and ceilings, a small mark in plan
                    cx, cy = to_px(ox, oy, p["x"], p["y"])
                    svg.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="2.5" fill="#6E5E46" fill-opacity="0.6"/>')
                    continue
                if p.get("tilt"):
                    d = float(pr["h"])  # lying on its side
                pts = " ".join(f"{a:.1f},{b:.1f}" for a, b in (to_px(ox, oy, x, y) for x, y in corners(p["x"], p["y"], w, d, p["yaw"])))
                colour = INK if p["kind"] == "record" else hexmix(B.PALETTE.get(p["group"], "#9A8A74"), params)
                if p.get("covered"):
                    colour = "#E2DDD2"
                stroke, dash, sw = "#2B2620", "", 0.8
                if p.get("tilt"):
                    stroke, dash, sw = "#8E3B2E", ' stroke-dasharray="3 2"', 1.4
                if p.get("echo"):
                    stroke, sw = ECHO, 3
                opacity = 0.55 if pr["flat"] == "1" else 0.92
                svg.append(f'<polygon points="{pts}" fill="{colour}" fill-opacity="{opacity}" stroke="{stroke}" '
                           f'stroke-width="{sw}"{dash}/>')
                if p["kind"] == "furniture" and pr["flat"] != "1" and w * d > 1500 and float(p["z"]) - B.FLOOR_Z[fl] < 100:
                    cx, cy = to_px(ox, oy, p["x"], p["y"])
                    label = pr["label"].split(" with ")[0].split(" (")[0]
                    if p.get("covered"):
                        label += " (sheet)"
                    if p.get("tilt"):
                        label += " (over)"
                    svg.append(f'<text x="{cx:.1f}" y="{cy + 3:.1f}" font-size="8.5" text-anchor="middle" fill="#1E1A16">'
                               f'{html.escape(label[:26])}</text>')
            n = {k: 0 for k in ("furniture", "clutter", "record")}
            for p in items:
                n[p["kind"]] += 1
            svg.append(f'<text x="{ox + PAD}" y="{oy + CELL_H - 12:.0f}" font-size="11" fill="{PENCIL}">'
                       f'{n["furniture"]} furniture · {n["clutter"]} clutter · {n["record"]} records'
                       f'{" · " + str(data["taken"]) + " pieces carried off" if fl == 0 and data["taken"] else ""}</text>')
    ly = 2 * CELL_H + 30
    legend = [("#E2DDD2", "#2B2620", "under a dust sheet"), ("#C8B07A", "#8E3B2E", "knocked over (dashed)"),
              ("#C9B48A", ECHO, "Echo: from one of your past lives"), (INK, "#2B2620", "readable record (diary, letters, deed)")]
    x = PAD
    for fill, stroke, text in legend:
        svg.append(f'<rect x="{x}" y="{ly - 11}" width="16" height="12" fill="{fill}" stroke="{stroke}" stroke-width="2"/>')
        svg.append(f'<text x="{x + 22}" y="{ly}" font-size="12" fill="#2B2620">{html.escape(text)}</text>')
        x += 300
    svg.append(f'<text x="{W - PAD}" y="{ly}" font-size="12" text-anchor="end" fill="{PENCIL}">'
               f'It\'s History · House A interior, INT-01 · A game by Apoth/TP</text>')
    svg.append("</svg>")
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(svg))
    return out_path


if __name__ == "__main__":
    print(render(sys.argv[1] if len(sys.argv) > 1 else "house_a_looks.svg"))
