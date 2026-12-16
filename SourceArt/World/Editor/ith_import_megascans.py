"""ith_import_megascans -- get the claimed Megascans surfaces into the project
for the scanned masters (WLD-06; A game by Apoth/TP).

*** UNTESTED IN UE: written in a cloud container that cannot run Unreal,
*** against the UE 5.8 Python API calls already proven by
*** Game/Scripts/ith_world_house.py. Read the log and the report on first run.

Never downloads anything. Two sources, both local:

  a) Already in the project: the Fab plugin (UE editor > Fab > add to project)
     puts Megascans under /Game/Fab/Megascans/... and earlier runs of this
     script put them under /Game/ItsHistory/World/Textures/Megascans/<Slug>/.
     The asset registry is scanned under both roots (surfaces.json
     search_roots); a texture belongs to a surface when the surface name's
     words appear, in order, in its folder or asset name, and its map comes
     from the name's suffix (BaseColor/Albedo/_B/_D, Normal/_N, Roughness,
     AO, Displacement/Height, Cavity, Opacity, and packed ORDp/ARD/ORM:
     AO in R, Roughness in G, Displacement in B).
  b) Downloaded zips (or folders unpacked from them) in $ITH_MEGASCANS_DIR
     (default <home>/Downloads/ItsHistoryMegascans), e.g.
     painted_wooden_facade_<id>_8k.zip with *_BaseColor.*, *_Normal.*, ...
     Each needed zip is unpacked to a temp folder and its maps imported to
     /Game/ItsHistory/World/Textures/Megascans/<Slug>/T_ITH_<Slug>_<Map>:
     BaseColor sRGB; Normal as a normal map (green flipped: Megascans source
     normals are OpenGL, set ITH_MEGASCANS_FLIP_GREEN=0 if yours are not);
     Roughness/AO/Height/Cavity/Opacity linear (sRGB off) with Grayscale
     compression. Max size 4096 (surfaces.json max_texture_size).

Result: {role: {map: {"path": object path, "channel": None|"r"|"g"|"b"}}} for
every role whose textures were found (fallbacks resolved), plus a report
written to <Project>/Saved/ITH/megascans_report.json and the log.

Run alone:  py "<repo>/SourceArt/World/Editor/ith_import_megascans.py"
Env: ITH_MEGASCANS_DIR, ITH_MEGASCANS_REIMPORT=1 (re-import zips over our
copies), ITH_MEGASCANS_FLIP_GREEN=0.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ith_common as C  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:
    unreal = None

MAPS = ("BaseColor", "Normal", "Roughness", "AO", "Height", "Cavity", "Opacity")
OPTIONAL_MAPS = {"AO", "Cavity"}           # constants stand in when a scan lacks them
PACKED = {"AO": "r", "Roughness": "g", "Height": "b"}
# last meaningful name segment -> list of (map, channel or None, priority)
_CODES = {
    "basecolor": [("BaseColor", None, 3)], "albedo": [("BaseColor", None, 3)], "diffuse": [("BaseColor", None, 2)],
    "color": [("BaseColor", None, 1)], "colour": [("BaseColor", None, 1)], "bc": [("BaseColor", None, 2)],
    "b": [("BaseColor", None, 1)], "d": [("BaseColor", None, 1)],
    "normal": [("Normal", None, 3)], "nrm": [("Normal", None, 2)], "n": [("Normal", None, 1)],
    "normalbump": [("Normal", None, 1)], "normaldx": [("Normal", None, 3)],
    "roughness": [("Roughness", None, 3)], "rough": [("Roughness", None, 2)], "r": [("Roughness", None, 1)],
    "ao": [("AO", None, 3)], "ambientocclusion": [("AO", None, 3)], "occlusion": [("AO", None, 2)],
    "displacement": [("Height", None, 3)], "height": [("Height", None, 3)], "disp": [("Height", None, 2)],
    "h": [("Height", None, 1)],
    "cavity": [("Cavity", None, 3)], "cav": [("Cavity", None, 2)],
    "opacity": [("Opacity", None, 3)], "alpha": [("Opacity", None, 2)], "o": [("Opacity", None, 1)],
}
for _k in ("ordp", "ord", "ard", "orm", "ordm"):
    _CODES[_k] = [(m, ch, 2) for m, ch in PACKED.items()]
_SKIP_SEG = re.compile(r"^(\d+k|lod\d*|\d+|var\d+|preview|lowres|highres|tex|texture)$")
IMAGE_EXT = {".png": 3, ".tga": 2, ".jpg": 2, ".jpeg": 2, ".tif": 2, ".tiff": 2, ".exr": 1}


def load_surfaces() -> dict:
    return C.load_data("surfaces")


def pascal(s: str) -> str:
    return "".join(p[:1].upper() + p[1:] for p in re.split(r"[_\s]+", s) if p)


def tokens(text: str) -> list:
    """Lower-case words of a path or file name: splits on non-alphanumerics and camelCase;
    numbers lose leading zeros ('Leak_02' and 'leak 2' match)."""
    out = []
    for part in re.split(r"[^A-Za-z0-9]+", text):
        for w in re.findall(r"[A-Z]+(?=[A-Z][a-z])|[A-Z]?[a-z]+|[A-Z]+|\d+", part):
            w = w.lower()
            out.append(str(int(w)) if w.isdigit() else w)
    return out


def _contains_run(hay: list, needle: list) -> bool:
    n = len(needle)
    return n > 0 and any(hay[i:i + n] == needle for i in range(len(hay) - n + 1))


def match_asset(text: str, surfaces: dict):
    """Asset slug whose name appears (words in order) in text, longest name wins; or a Fab uid / quixel id in text."""
    low = text.lower()
    toks = tokens(text)
    best, best_len = None, 0
    for slug, a in surfaces["assets"].items():
        if a.get("fab_uid") and a["fab_uid"].lower() in low:
            return slug
        qid = a.get("quixel_id")
        if qid and qid.lower() in toks:
            return slug
        nt = tokens(a["name"])
        if _contains_run(toks, nt) and len(nt) > best_len:
            best, best_len = slug, len(nt)
    return best


def classify_map(name: str) -> list:
    """File or asset name -> [(map, channel, priority)]; [] if not a map we use."""
    base = os.path.basename(name)
    stem, ext = os.path.splitext(base)
    if ext.lower() not in IMAGE_EXT:
        stem = base.split(".")[0]   # asset names and object paths ("T_x.T_x") carry no image extension
    segs = [s for s in re.split(r"[_\-\s.]+", stem) if s]
    for i, seg in enumerate(reversed(segs)):
        s = seg.lower()
        if _SKIP_SEG.match(s):
            continue
        hits = _CODES.get(s, [])
        if len(s) == 1 and i > 0:
            return []  # one-letter codes only as the very last segment
        return list(hits)
    return []


def texture_settings(map_name: str, flip_green: bool = True, max_size: int = 4096) -> dict:
    """Import settings for one canonical map (names of unreal enum members)."""
    if map_name == "BaseColor":
        return {"srgb": True, "compression": "TC_DEFAULT", "flip_green": False, "lod_group": "TEXTUREGROUP_WORLD",
                "max_size": max_size}
    if map_name == "Normal":
        return {"srgb": False, "compression": "TC_NORMALMAP", "flip_green": bool(flip_green),
                "lod_group": "TEXTUREGROUP_WORLD_NORMAL_MAP", "max_size": max_size}
    if map_name in ("Roughness", "AO", "Height", "Cavity", "Opacity"):
        return {"srgb": False, "compression": "TC_GRAYSCALE", "flip_green": False,
                "lod_group": "TEXTUREGROUP_WORLD", "max_size": max_size}
    raise ValueError(map_name)


def sampler_type_name(compression: str, srgb: bool, virtual: bool = False) -> str:
    """MaterialSamplerType member that matches a texture's settings (a mismatch fails to compile)."""
    c = (compression or "TC_DEFAULT").split(".")[-1].upper()
    if c == "TC_NORMALMAP":
        t = "NORMAL"
    elif c in ("TC_GRAYSCALE", "TC_ALPHA", "TC_SINGLEFLOAT", "TC_HALFFLOAT"):
        t = "GRAYSCALE" if (srgb and c in ("TC_GRAYSCALE", "TC_ALPHA")) else "LINEAR_GRAYSCALE"
    elif c == "TC_MASKS":
        t = "MASKS"
    else:
        t = "COLOR" if srgb else "LINEAR_COLOR"
    return ("SAMPLERTYPE_VIRTUAL_" if virtual else "SAMPLERTYPE_") + t


def resolution_k(name: str) -> int:
    m = re.search(r"(?<![a-z0-9])(\d+)k(?![a-z])", name.lower())
    return int(m.group(1)) if m else 0


def pick_members(members: list) -> dict:
    """Image file names inside one zip/folder -> {map: (file, channel)} keeping the best candidate per map."""
    best = {}
    for m in members:
        ext = os.path.splitext(m)[1].lower()
        if ext not in IMAGE_EXT or "preview" in m.lower():
            continue
        for mp, ch, prio in classify_map(m):
            key = (prio, IMAGE_EXT[ext], ch is None)
            if mp not in best or key > best[mp][0]:
                best[mp] = (key, m, ch)
    return {mp: (m, ch) for mp, (_, m, ch) in best.items()}


def plan_containers(containers: list, surfaces: dict, max_size: int = 4096) -> dict:
    """containers: [(name, [member file names], extra_text)] for zips/folders in the drop folder.
    -> {slug: {"container": name, "files": {map: (member, channel)}}}; one container per asset,
    preferring the resolution nearest at/above max_size and then the most maps."""
    cap_k = max(1, max_size // 1024)
    out = {}
    for name, members, extra in containers:
        slug = match_asset(os.path.basename(name), surfaces) or (match_asset(extra, surfaces) if extra else None)
        if slug is None:
            continue
        files = pick_members(members)
        if not files:
            continue
        r = resolution_k(os.path.basename(name)) or max([resolution_k(m) for m in members] + [0])
        key = (len(files), 1 if r >= cap_k else 0, -r if r >= cap_k else r)
        if slug not in out or key > out[slug]["_key"]:
            out[slug] = {"container": name, "files": files, "_key": key}
    for v in out.values():
        v.pop("_key")
    return out


def plan_project(texture_paths: list, surfaces: dict, own_root: str = None) -> dict:
    """Texture package paths already in the project -> {slug: {map: {"path", "channel"}}}.
    Our own imports (own_root) win over Fab content map by map."""
    own_root = own_root or surfaces["content_path"]
    found, prio = {}, {}
    for path in sorted(texture_paths):
        # the asset's own folder first: a category folder higher up ("Surfaces/Soil/...") must not claim it
        slug = match_asset("/".join(path.split("/")[-2:]), surfaces) or match_asset(path, surfaces)
        if slug is None:
            continue
        name = path.rsplit("/", 1)[-1].split(".")[0]
        for mp, ch, p in classify_map(name):
            key = (1 if path.startswith(own_root + "/") else 0, p, ch is None)
            if key > prio.get((slug, mp), (-1,)):
                prio[(slug, mp)] = key
                found.setdefault(slug, {})[mp] = {"path": path, "channel": ch}
    return found


def role_ok(role: dict, maps: dict) -> bool:
    need = [m for m in role["maps"] if m not in OPTIONAL_MAPS]
    if role.get("maps_any"):
        return any(m in maps for m in role["maps"])
    return all(m in maps for m in need)


def resolve_roles(surfaces: dict, by_asset: dict) -> dict:
    """{slug: {map: src}} -> {role: {"maps": {map: src}, "from": role actually used}} for roles that resolve."""
    direct = {}
    for r, spec in surfaces["roles"].items():
        maps = by_asset.get(spec["asset"], {})
        if role_ok(spec, maps):
            direct[r] = {m: maps[m] for m in spec["maps"] if m in maps}
    out = {}
    for r, spec in surfaces["roles"].items():
        seen, cur = set(), r
        while cur and cur not in direct and cur not in seen:
            seen.add(cur)
            cur = surfaces["roles"][cur].get("fallback")
        if cur in direct:
            out[r] = {"maps": direct[cur], "from": cur}
    return out


def report(surfaces: dict, by_asset: dict, resolved: dict, sources: dict) -> dict:
    rep = {"credit": "A game by Apoth/TP", "assets": {}, "roles": {}, "masters": {}}
    for slug, a in surfaces["assets"].items():
        have = sorted(by_asset.get(slug, {}))
        rep["assets"][slug] = {"name": a["name"], "fab_url": a.get("fab_url"), "maps": have,
                               "source": sources.get(slug, "missing" if not have else "project")}
    for r in surfaces["roles"]:
        rep["roles"][r] = resolved[r]["from"] if r in resolved else None
    for m, spec in surfaces["masters"].items():
        miss = [r for r in spec["required"] if r not in resolved]
        rep["masters"][m] = {"scanned": not miss, "missing_required": miss,
                             "missing_optional": [r for r in spec["optional"] if r not in resolved]}
    return rep


def default_drop_dir() -> str:
    return os.environ.get("ITH_MEGASCANS_DIR") or os.path.join(os.path.expanduser("~"), "Downloads", "ItsHistoryMegascans")


def _zip_extra_text(zf) -> str:
    """Names from a Megascans json inside the zip (its files are named by scan id, not by name)."""
    for info in zf.infolist():
        if info.filename.lower().endswith(".json") and info.file_size < 2_000_000:
            try:
                data = json.loads(zf.read(info).decode("utf-8", "replace"))
            except Exception:  # noqa: BLE001
                continue
            if isinstance(data, dict):
                return " ".join(str(data.get(k, "")) for k in ("name", "id", "slug"))
    return ""


def scan_drop_dir(folder: str) -> list:
    """[(container path, [members], extra text)] for every zip and sub-folder in the drop folder."""
    out = []
    if not os.path.isdir(folder):
        return out
    for entry in sorted(os.listdir(folder)):
        p = os.path.join(folder, entry)
        if entry.lower().endswith(".zip") and os.path.isfile(p):
            try:
                with zipfile.ZipFile(p) as zf:
                    out.append((p, [i.filename for i in zf.infolist() if not i.is_dir()], _zip_extra_text(zf)))
            except zipfile.BadZipFile:
                C.warn(f"not a zip: {p}")
        elif os.path.isdir(p):
            members = []
            for root, _, files in os.walk(p):
                members += [os.path.relpath(os.path.join(root, f), p) for f in files]
            out.append((p, members, ""))
    return out


# ---- editor-only -------------------------------------------------------------
def _enum(cls_name, member):
    return getattr(getattr(unreal, cls_name), member)


def _prop(obj, name):
    try:
        return getattr(obj, name)
    except Exception:  # noqa: BLE001
        pass
    try:
        return obj.get_editor_property(name)
    except Exception:  # noqa: BLE001
        return None


def _class_name(ad) -> str:
    for attr in ("asset_class_path", "asset_class"):
        v = _prop(ad, attr)
        if v is None:
            continue
        name = _prop(v, "asset_name")
        return str(name if name is not None else v)
    return ""


def project_textures(roots: list) -> list:
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    paths = []
    for root in roots:
        if not unreal.EditorAssetLibrary.does_directory_exist(root):
            continue
        try:
            ar.scan_paths_synchronous([root], True)
        except Exception:  # noqa: BLE001
            pass
        for ad in ar.get_assets_by_path(root, recursive=True) or []:
            if _class_name(ad).endswith("Texture2D"):
                paths.append(str(_prop(ad, "package_name")))
    return paths


def apply_settings(tex, st: dict) -> None:
    for prop, value in (("srgb", st["srgb"]),
                        ("compression_settings", _enum("TextureCompressionSettings", st["compression"])),
                        ("flip_green_channel", st["flip_green"]),
                        ("lod_group", _enum("TextureGroup", st["lod_group"])),
                        ("max_texture_size", int(st["max_size"]))):
        try:
            tex.set_editor_property(prop, value)
        except Exception as ex:  # noqa: BLE001
            C.warn(f"{tex.get_name()}: could not set {prop}: {ex}")


def import_container(slug: str, plan: dict, surfaces: dict) -> dict:
    """Unpack (if a zip) and import one asset's maps. Returns {map: {"path", "channel"}}."""
    dest = f"{surfaces['content_path']}/{slug}"
    C.ensure_directory(dest)
    flip = os.environ.get("ITH_MEGASCANS_FLIP_GREEN", "1") != "0"
    max_size = int(surfaces.get("max_texture_size", 4096))
    reimport = os.environ.get("ITH_MEGASCANS_REIMPORT") == "1"
    src = plan["container"]
    tmp = tempfile.mkdtemp(prefix="ith_megascans_")
    done, out = {}, {}   # member -> asset path (a packed file serves several maps)
    try:
        for mp, (member, ch) in sorted(plan["files"].items()):
            if member not in done:
                name = f"T_ITH_{slug}_{mp if ch is None else member_tag(member)}"
                path = C.asset_path(dest, name)
                if reimport or not unreal.EditorAssetLibrary.does_asset_exist(path):
                    if src.lower().endswith(".zip"):
                        local = os.path.join(tmp, os.path.basename(member))  # basename only: nothing escapes tmp
                        with zipfile.ZipFile(src) as zf, zf.open(member) as fi, open(local, "wb") as fo:
                            shutil.copyfileobj(fi, fo)
                    else:
                        local = os.path.join(src, member)
                    C.run_import_tasks([C.make_import_task(local, dest, name)])
                    tex = C.load_asset_or_none(path)
                    if tex is None:
                        C.warn(f"{slug}: import of {member} failed")
                        continue
                    settings = texture_settings(mp if ch is None else "Roughness", flip, max_size)
                    if ch is not None:
                        settings["compression"] = "TC_MASKS"   # packed: keep all three channels
                    apply_settings(tex, settings)
                    unreal.EditorAssetLibrary.save_loaded_asset(tex)
                    C.log(f"imported {slug} {mp} <- {os.path.basename(member)}")
                done[member] = path
            out[mp] = {"path": done[member], "channel": ch}
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return out


def member_tag(member: str) -> str:
    segs = [s for s in re.split(r"[_\-\s.]+", os.path.splitext(os.path.basename(member))[0]) if s]
    return segs[-1] if segs else "Packed"


def write_report(rep: dict) -> str:
    try:
        saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    except Exception:  # noqa: BLE001
        saved = tempfile.gettempdir()
    folder = os.path.join(saved, "ITH")
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, "megascans_report.json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(rep, f, indent=2)
    return path


def run(drop_dir: str = None) -> dict:
    """Find or import every surface; returns resolved roles {role: {map: src}} and writes the report."""
    surfaces = load_surfaces()
    found = plan_project(project_textures(surfaces["search_roots"]), surfaces)
    sources = {s: "project" for s in found}
    need = [s for s in surfaces["assets"]
            if not all(role_ok(r, found.get(s, {})) for r in surfaces["roles"].values() if r["asset"] == s)]
    drop_dir = drop_dir or default_drop_dir()
    if need:
        plans = plan_containers(scan_drop_dir(drop_dir), surfaces, int(surfaces.get("max_texture_size", 4096)))
        for slug in need:
            if slug in plans:
                got = import_container(slug, plans[slug], surfaces)
                merged = dict(found.get(slug, {}))
                merged.update(got)
                found[slug] = merged
                sources[slug] = os.path.basename(plans[slug]["container"])
    resolved = resolve_roles(surfaces, found)
    rep = report(surfaces, found, resolved, sources)
    rep["drop_dir"] = drop_dir
    path = write_report(rep)
    missing = [s for s, a in rep["assets"].items() if not a["maps"]]
    C.log(f"ith_import_megascans: {len(surfaces['assets']) - len(missing)}/{len(surfaces['assets'])} surfaces found, "
          f"missing {missing}; masters {json.dumps(rep['masters'])}; report {path}")
    return {r: v["maps"] for r, v in resolved.items()}


if __name__ == "__main__":
    if unreal is None:
        s = load_surfaces()
        for name, members, extra in scan_drop_dir(default_drop_dir()):
            print(name, match_asset(os.path.basename(name), s) or match_asset(extra, s), pick_members(members))
    else:
        run()
