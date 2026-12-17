"""plan_svg -- top-down plans of a building recipe in its three Wear looks, from the dresser's
proof JSON (a game by Apoth/TP). Owner: Interiors (INT). No dependencies: writes an SVG.

  python3 SourceArt/Interiors/Tools/plan_svg.py out.svg                     # House A (INT-01)
  python3 SourceArt/Interiors/Tools/plan_svg.py --recipe diner out.svg      # storefront, diner, school (INT-04)
  python3 SourceArt/Interiors/Tools/plan_svg.py --recipe workshop out.svg   # workshop, town_hall, farmhouse (INT-09)

Reads Data/Interiors/proof/<recipe>_{kept,worn,derelict}.json (its_history_interiors_dress --write).
Columns: kept, worn, derelict. Rows: ground floor, upstairs (one row for a one-storey recipe). Furniture is drawn at its real
footprint and labelled; clutter as small marks; dust sheets pale; knocked-over things dashed;
Echo objects (from the player's past lives) ringed in Echo amber; readable records in ink blue.
"""
from __future__ import annotations

import html
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "Editor"))
import ith_int_blockout as B  # noqa: E402

SCALE = 0.9          # px per cm (House A; bigger recipes are drawn smaller, see LAYOUT)
PAD = 40
ECHO = "#E8A33D"
INK = "#2F7FD1"
PENCIL = "#8B867C"
WALL = 20            # outer wall, cm: the plan shows the body, the rooms are its interior
TITLES = {
    "house_a": {"kept": "Kept: a young family (Wear 12)", "worn": "Worn: the widow, forty years on (Wear 46)",
                "derelict": "Derelict: years after her death (Wear 71)"},
    "storefront": {"kept": "Kept: the Corner Store, open (Wear 10)",
                   "worn": "Worn: as the Newspaper, open (Wear 44)",
                   "derelict": "Derelict: as the Clinic, closed for years (Wear 72)"},
    "diner": {"kept": "Kept: the Diner, open (Wear 8)", "worn": "Worn: thirty years on (Wear 38)",
              "derelict": "Derelict: closed for years (Wear 68)"},
    "school": {"kept": "Kept: a full school (Wear 15)", "worn": "Worn: fewer children (Wear 48)",
               "derelict": "Derelict: closed (Wear 76)"},
    "workshop": {"kept": "Kept: the Lumber Mill, open (Wear 14)", "worn": "Worn: as the Auto Shop, open (Wear 47)",
                 "derelict": "Derelict: the mill, shut for years (Wear 73)"},
    "town_hall": {"kept": "Kept: the clerks and the mayor at work (Wear 10)", "worn": "Worn: forty years of notices (Wear 42)",
                  "derelict": "Derelict: shut (Wear 74)"},
    "farmhouse": {"kept": "Kept: Hollow Creek Farms in season (Wear 14)", "worn": "Worn: the old manager (Wear 40)",
                  "derelict": "Derelict: the co-op gone (Wear 70)"},
}
FOOTER = {"house_a": "House A interior, INT-01", "storefront": "Storefront interior (Corner Store, Newspaper, Clinic), INT-04",
          "diner": "Diner interior, INT-04", "school": "School interior, INT-04",
          "workshop": "Workshop interior (Lumber Mill, Auto Shop), INT-09", "town_hall": "Town Hall interior, INT-09",
          "farmhouse": "Farmhouse interior (Hollow Creek Farms), INT-09"}
LOOKS = ("kept", "worn", "derelict")
# (px per cm, legend spacing) by recipe
LAYOUT = {"house_a": (0.9, 300), "storefront": (0.55, 300), "diner": (0.55, 300), "school": (0.42, 300),
          "workshop": (0.5, 300), "town_hall": (0.5, 300), "farmhouse": (0.55, 300)}

# INT-04 groups and room kinds the House A blockout palette (Editor/ith_int_blockout.py) doesn't know.
EXTRA_PALETTE = {
    "coffee_cup": "#F2EEE4", "ceiling_tube": "#EFEADC", "shop_counter": "#8A6440", "register": "#5A5A60",
    "back_shelf": "#B08A5A", "shop_gondola": "#B8BCBE", "wall_shelf": "#B8BCBE", "cooler": "#9FB8C4",
    "chest_freezer": "#E9E6DC", "bread_rack": "#A8A8A0", "magazine_rack": "#C85A54", "magazine_rack_home": "#A8784A", "wall_shelf_home": "#C8A06A", "candy_rack": "#D9493A",
    "gumball": "#C0302A", "window_display": "#C9B79A", "waiting_chairs": "#5E7A8C", "low_table": "#9A7048",
    "exam_couch": "#6E8A80", "privacy_screen": "#D8D4C6", "office_desk": "#8C8A84", "office_chair": "#3E4A52",
    "filing_cabinet": "#7E8A86", "beam_scale": "#BFC4C6", "trolley": "#BFC4C6", "wall_cabinet": "#E8E4D8",
    "eye_chart": "#F4F0E6", "layout_table": "#D8CFB8", "teleprinter": "#7A7468", "typewriter": "#3A3632",
    "cork_board": "#B88A5A", "stock_rack": "#8C949A", "sack_truck": "#B83A2E", "mop": "#6E8A9A",
    "booth_bench": "#B8322E", "diner_table": "#E6DED0", "diner_counter": "#D8D2C4", "counter_stool": "#C0302A",
    "back_bar": "#A8B0B4", "coffee_machine": "#3A3632", "pie_case": "#D9E4E6", "milkshake_mixer": "#7FB8B0",
    "jukebox": "#D88A3A", "menu_board": "#2E2E2E", "griddle": "#5A5A60", "fryer": "#8C949A",
    "diner_range": "#5A5A60", "prep_table": "#BFC4C6", "dish_sink": "#BFC4C6", "reach_in": "#D0D4D4",
    "ticket_rail": "#BFC4C6", "pupil_desk": "#B08A5A", "pupil_chair": "#4E7A5A", "chair_upturned": "#4E7A5A",
    "teacher_desk": "#7A5434", "teacher_chair": "#8A6440", "chalkboard": "#2E5040", "frieze": "#D9A43A",
    "times_tables": "#E8DFC4", "wall_chart": "#E8DFC4", "wall_map": "#B8C8A0", "radiator": "#C8C4BA",
    "cupboard": "#8A6E4A", "stage": "#7A5A3A", "piano": "#3A2A22", "hall_bench": "#A07A50",
    "wall_bars": "#C8A878", "gym_mats": "#3E6A9A", "vaulting_box": "#A07A50", "trophy_cabinet": "#6E4A2E",
    "honour_board": "#5E3E26", "lockers": "#5E7A8C", "coat_pegs": "#8A6440", "fountain": "#D0D4D4",
    "notice_board": "#B88A5A", "staff_table": "#9A7048", "pigeonholes": "#8A6E4A",
    "stock": "#D8862E", "stock_display": "#D8862E", "counter_bits": "#E0A060", "clinic_kit": "#5E7A8C",
    "files": "#E0C878", "paper_bundle": "#D9D3C4", "copy_stack": "#EFEADC", "menu": "#B8322E",
    "condiments": "#E8E0D0", "pie": "#D8A060", "coffee_pot": "#5A3A22", "pans": "#8C949A",
    "school_books": "#3E6A9A", "chalk": "#F4F0E6", "apple": "#C0302A", "globe": "#5E8CB8",
    "marking": "#D9D3C4", "ball": "#D9493A", "echo_carving": "#C9B48A",
    # INT-09: workshop, town hall, farmhouse
    "workbench": "#B08A5A", "tool_wall": "#B89A6A", "saw_table": "#7E8A86", "log_pile": "#6E5238",
    "sawhorse": "#B08A5A", "lathe": "#4E5E5A", "plank_stack": "#C8A878", "car_lift": "#3E6A8A",
    "tyre_stack": "#2E2E2E", "oil_drums": "#3E5A4A", "engine_hoist": "#C8642E", "tool_chest": "#B0302A",
    "shop_stove": "#2A2622", "safe": "#3E4A3E", "council_table": "#5E3E26", "council_chair": "#6A2420",
    "mayor_chair": "#6A2420", "mayor_desk": "#5E3E26", "ballot_box": "#7A5434", "notice_rack": "#8A6440",
    "clerk_counter": "#6E4A2E", "plan_chest": "#7A5434", "archive_shelf": "#8A6A48", "lobby_bench": "#6E4A2E",
    "town_model": "#7A9A5A", "portrait_founder": "#C9A24A", "farm_range": "#2A2622", "farm_table": "#D8C098",
    "farm_bench": "#C8A878", "farm_dresser": "#8A5E3A", "boot_rack": "#3E5A3A", "feed_sacks": "#C8B48A",
    "grain_bin": "#9A7A58", "sack_scale": "#4E6A5A", "milk_churns": "#C8CACA",
    "sawdust": "#D8B888", "offcuts": "#D0A878", "oil_stain": "#2A2622", "rags": "#8A7A6A", "hand_tools": "#8A8E8A",
    "oil_cans": "#8A6A3A", "car_parts": "#C8C8C4", "notices": "#EDE6D0", "notices_floor": "#C9BFA6",
    "ledgers": "#4A2E2A", "dust": "#A8A49A", "water_jug": "#D0E0E4", "gavel": "#5E3E26", "stamps": "#3E3A6A",
    "echo_register": "#C9B48A", "eggs": "#E8D8B8", "mud": "#5A4630", "straw": "#D8B860",
}
EXTRA_FLOOR = {"shop": "#B8AE98", "storeroom": "#A8A090", "back_hall": "#A8A090", "diner": "#D8D2C4",
               "diner_kitchen": "#C8C4BA", "washroom": "#D6DCDA", "classroom": "#9A7A58", "hall": "#B08A5A",
               "corridor": "#B8AE98", "staff_room": "#9A7A58",
               # INT-09
               "workshop": "#9A968C", "works_office": "#A89A84", "parts_store": "#9A968C", "lobby": "#C8BCA4",
               "council_office": "#9A7A58", "records_room": "#8A7458", "council_chamber": "#7A5A3A",
               "upper_hall": "#B8AE98", "archive_store": "#8A7E6A", "mayor_office": "#7A5A3A",
               "committee_room": "#9A7A58", "farm_office": "#9A7A58", "mud_room": "#8A8478",
               "feed_store": "#A8987A", "box_room": "#A8A090"}
PALETTE = {**B.PALETTE, **EXTRA_PALETTE}
FLOOR_COLOUR = {**B.FLOOR_COLOUR, **EXTRA_FLOOR}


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


def load_proof(recipe, look):
    with open(os.path.join(B.PROOF, f"{recipe}_{look}.json"), encoding="utf-8") as f:
        return json.load(f)


def floor_z(recipe):
    """Floor top per floor from storeys.csv (House A's when a recipe has no rows)."""
    out = {0: B.FLOOR_Z[0], 1: B.FLOOR_Z[1]}
    for s in B.read_csv("storeys.csv"):
        if s["house"] == recipe:
            out[int(s["floor"])] = float(s["z"])
    return out


def render(out_path, recipe="house_a"):
    rooms = [r for r in B.read_csv("rooms.csv") if r["house"] == recipe]
    keep = [k for k in B.read_csv("keepout.csv") if k["house"] == recipe]
    props = {p["id"]: p for p in B.read_csv("props.csv")}
    if not rooms:
        raise SystemExit(f"no rooms for recipe {recipe!r} in rooms.csv")
    scale, legend_step = LAYOUT.get(recipe, (0.5, 300))
    # the body: the rooms' bounds plus the outer walls (House A: x -300..300, y -200..400)
    bx0 = min(float(r["x0"]) for r in rooms) - WALL
    bx1 = max(float(r["x1"]) for r in rooms) + WALL
    by0 = min(float(r["y0"]) for r in rooms) - WALL
    by1 = max(float(r["y1"]) for r in rooms) + WALL
    cell_w = (bx1 - bx0) * scale + 2 * PAD
    cell_h = (by1 - by0) * scale + 2 * PAD + 30
    floors = sorted({int(r["floor"]) for r in rooms})
    fz = floor_z(recipe)
    titles = TITLES.get(recipe, {look: look.capitalize() for look in LOOKS})

    def to_px(ox, oy, x, y):
        # plan: +X right, +Y up (north)
        return ox + PAD + (x - bx0) * scale, oy + PAD + 30 + (by1 - y) * scale

    W, H = 3 * cell_w, len(floors) * cell_h + 70
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W:.0f}" height="{H:.0f}" '
           f'viewBox="0 0 {W:.0f} {H:.0f}" font-family="Inter, Arial, sans-serif">',
           f'<rect width="100%" height="100%" fill="#F4EFE4"/>']
    for li, look in enumerate(LOOKS):
        data = load_proof(recipe, look)
        params = data["params"]
        for row, fl in enumerate(floors):
            ox, oy = li * cell_w, row * cell_h
            svg.append(f'<text x="{ox + PAD}" y="{oy + PAD + 8}" font-size="15" font-weight="700" fill="#2B2620">'
                       f'{html.escape(titles[look])} · {"ground floor" if fl == 0 else "upstairs"}</text>')
            for r in rooms:
                if int(r["floor"]) != fl:
                    continue
                x0, y0 = to_px(ox, oy, float(r["x0"]), float(r["y1"]))
                x1, y1 = to_px(ox, oy, float(r["x1"]), float(r["y0"]))
                floor = hexmix(FLOOR_COLOUR.get(r["kind"], "#C8B89A"), params)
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
                if p["kind"] == "clutter" and (float(p["z"]) - fz[fl] > 150 or d <= 2):
                    # cobwebs, stains, peel: up on walls and ceilings, a small mark in plan
                    cx, cy = to_px(ox, oy, p["x"], p["y"])
                    svg.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="2.5" fill="#6E5E46" fill-opacity="0.6"/>')
                    continue
                if p.get("tilt"):
                    d = float(pr["h"])  # lying on its side
                pts = " ".join(f"{a:.1f},{b:.1f}" for a, b in (to_px(ox, oy, x, y) for x, y in corners(p["x"], p["y"], w, d, p["yaw"])))
                colour = INK if p["kind"] == "record" else hexmix(PALETTE.get(p["group"], "#9A8A74"), params)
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
                if p["kind"] == "furniture" and pr["flat"] != "1" and w * d > 1500 and float(p["z"]) - fz[fl] < 100:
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
            svg.append(f'<text x="{ox + PAD}" y="{oy + cell_h - 12:.0f}" font-size="11" fill="{PENCIL}">'
                       f'{n["furniture"]} furniture · {n["clutter"]} clutter · {n["record"]} records'
                       f'{" · " + str(data["taken"]) + " pieces carried off" if fl == 0 and data["taken"] else ""}</text>')
    ly = len(floors) * cell_h + 30
    legend = [("#E2DDD2", "#2B2620", "under a dust sheet"), ("#C8B07A", "#8E3B2E", "knocked over (dashed)"),
              ("#C9B48A", ECHO, "Echo: from one of your past lives"), (INK, "#2B2620", "readable record (diary, letters, deed)")]
    x = PAD
    for fill, stroke, text in legend:
        svg.append(f'<rect x="{x}" y="{ly - 11}" width="16" height="12" fill="{fill}" stroke="{stroke}" stroke-width="2"/>')
        svg.append(f'<text x="{x + 22}" y="{ly}" font-size="12" fill="#2B2620">{html.escape(text)}</text>')
        x += legend_step
    svg.append(f'<text x="{W - PAD}" y="{ly}" font-size="12" text-anchor="end" fill="{PENCIL}">'
               f'It\'s History · {html.escape(FOOTER.get(recipe, recipe + " interior"))} · A game by Apoth/TP</text>')
    svg.append("</svg>")
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(svg))
    return out_path


def main(argv):
    recipe, out = "house_a", None
    args = list(argv)
    while args:
        a = args.pop(0)
        if a == "--recipe" and args:
            recipe = args.pop(0)
        elif out is None:
            out = a
        else:
            raise SystemExit("usage: plan_svg.py [--recipe RECIPE] [out.svg]")
    return render(out or f"{recipe}_looks.svg", recipe)


if __name__ == "__main__":
    print(main(sys.argv[1:]))
