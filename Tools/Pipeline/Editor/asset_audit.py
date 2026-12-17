"""PIP-04 editor asset audit, engine-free core (It's History, a game by Apoth/TP). Owner: Pipeline.

Game/Scripts/ith_pipeline_audit.py collects records from the Unreal asset registry (no asset is
loaded, saved or dirtied) and hands them to audit() here, so the rules are tested on Linux.

A record is a dict: package (/Game/...), cls (asset class name), tags (registry tag -> string),
deps (hard package dependencies). Findings:
  BROKEN-REF   a /Game package hard-references a /Game package that doesn't exist
  TEX-BIG      texture larger than max_tex (default 4096) on a side
  TEX-NPOT     texture side not a power of two (no mips, no streaming)
  MESH-HEAVY   static mesh over tri_budget triangles with Nanite off
  NOT-COOKED   top-level content folder outside /Game/ItsHistory that nothing in /Game/ItsHistory
               hard-references: a packaged game only has it if code soft-loads it AND it is in
               DirectoriesToAlwaysCook
Unknown tags never produce a finding; they are counted under "unknown" so gaps are visible.
"""
import json
import re

GAME = "/Game/"
OWN = "/Game/ItsHistory/"
DIM = re.compile(r"^\s*(\d+)\s*x\s*(\d+)")


def folder_of(pkg):
    """ItsHistory/<Studio> for the game's folders, else the top-level folder under /Game."""
    parts = pkg[len(GAME):].split("/")
    if parts[0] == "ItsHistory" and len(parts) > 2:
        return "ItsHistory/" + parts[1]
    return parts[0] if len(parts) > 1 else "(root)"


def _int(v):
    try:
        return int(float(str(v).replace(",", "")))
    except (TypeError, ValueError):
        return None


def _true(v):
    return str(v).strip().lower() in ("true", "1", "yes")


def _pow2(n):
    return n > 0 and (n & (n - 1)) == 0


def audit(records, max_tex=4096, tri_budget=100000):
    existing = {r["package"] for r in records}
    findings, unknown = [], {"tex_dims": 0, "mesh_tris": 0, "mesh_nanite": 0}
    folders = {}
    referenced_from_own = set()

    def add(code, pkg, msg):
        findings.append({"code": code, "folder": folder_of(pkg), "package": pkg, "msg": msg})

    for r in records:
        pkg, cls, tags = r["package"], r.get("cls", ""), r.get("tags") or {}
        f = folders.setdefault(folder_of(pkg), {"assets": 0, "classes": {}})
        f["assets"] += 1
        f["classes"][cls] = f["classes"].get(cls, 0) + 1
        for d in r.get("deps") or ():
            if not d.startswith(GAME):
                continue
            if d not in existing:
                add("BROKEN-REF", pkg, "hard-references missing " + d)
            elif pkg.startswith(OWN):
                referenced_from_own.add(folder_of(d))
        if cls.startswith("Texture2D") or cls == "Texture2D":
            m = DIM.match(str(tags.get("Dimensions", "")))
            if not m:
                unknown["tex_dims"] += 1
                continue
            w, h = int(m.group(1)), int(m.group(2))
            if max(w, h) > max_tex:
                add("TEX-BIG", pkg, f"{w}x{h} (over {max_tex})")
            if not (_pow2(w) and _pow2(h)):
                add("TEX-NPOT", pkg, f"{w}x{h} is not a power of two: no mips or streaming")
        elif cls == "StaticMesh":
            tris = _int(tags.get("Triangles"))
            if tris is None:
                unknown["mesh_tris"] += 1
                continue
            nan = tags.get("NaniteEnabled", tags.get("bNaniteEnabled"))
            if nan is None:
                unknown["mesh_nanite"] += 1
                continue
            if tris > tri_budget and not _true(nan):
                add("MESH-HEAVY", pkg, f"{tris} triangles with Nanite off (budget {tri_budget})")

    for name in sorted(folders):
        if name.startswith("ItsHistory/") or name == "(root)":
            continue
        if name not in referenced_from_own:
            findings.append({"code": "NOT-COOKED", "folder": name, "package": GAME + name,
                             "msg": f"{folders[name]['assets']} assets, none hard-referenced from /Game/ItsHistory"})
    findings.sort(key=lambda x: (x["code"], x["folder"], x["package"]))
    return {"assets": len(records), "folders": folders, "findings": findings, "unknown": unknown,
            "max_tex": max_tex, "tri_budget": tri_budget}


def render_md(rep, limit=40):
    out = ["# Asset audit (PIP-04)", "",
           f"{rep['assets']} assets. Texture limit {rep['max_tex']}, mesh budget {rep['tri_budget']} triangles without Nanite.",
           "Read from the asset registry only: nothing was loaded or saved. Material compiles are not checked.", "",
           "| Folder | Assets | Findings |", "|---|---:|---:|"]
    per = {}
    for f in rep["findings"]:
        per[f["folder"]] = per.get(f["folder"], 0) + 1
    for name in sorted(rep["folders"]):
        out.append(f"| {name} | {rep['folders'][name]['assets']} | {per.get(name, 0)} |")
    codes = {}
    for f in rep["findings"]:
        codes.setdefault(f["code"], []).append(f)
    for code in sorted(codes):
        items = codes[code]
        out += ["", f"## {code} ({len(items)})", ""]
        for f in items[:limit]:
            out.append(f"- `{f['package']}`: {f['msg']}")
        if len(items) > limit:
            out.append(f"- ... and {len(items) - limit} more (see asset-audit.json)")
    u = rep["unknown"]
    if any(u.values()):
        out += ["", "Not checked (registry tag missing): " + ", ".join(f"{k}={v}" for k, v in u.items() if v)]
    return "\n".join(out) + "\n"


def write(rep, json_path, md_path):
    with open(json_path, "w", encoding="utf-8") as f:
        json.dump(rep, f, indent=1)
    with open(md_path, "w", encoding="utf-8") as f:
        f.write(render_md(rep))
