#!/usr/bin/env python3
"""Packaged-build summary for It's History (a game by Apoth/TP). Owner: Pipeline (PIP-01).

Runs on Tony's PC from the runner's tools\\ folder with Unreal's bundled Python (package.ps1 calls
it), or anywhere on a copied package.log. Standard library only.

    package_report.py --log logs/package.log [--smoke-log ...] [--archive packaged] [--shots dir]
                      [--config Development] [--minutes 42] [--exit 0]
                      [--json summary.json] [--history package-history.csv]
    package_report.py --selftest

Prints a short summary (exit, minutes, sizes, warnings and errors by log category, the most
common warnings, smoke-run result) and, with --history, appends one row per run and reports
growth against the previous successful run (a package that grows over 20% is flagged).
"""
import argparse
import collections
import csv
import json
import os
import re
import sys
import tempfile
from datetime import datetime

PHASE = re.compile(r"\*{5,}\s+(\w+) COMMAND (STARTED|COMPLETED)")
EXITCODE = re.compile(r"AutomationTool exit(?:ing|ed) with ExitCode=(-?\d+)")
CATEGORY = re.compile(r"\b(Log\w+|UATHelper|Cook\w*): (Warning|Error):\s*(.*)")
COMPILE = re.compile(r"\b(error|warning) (C\d{4}|LNK\d{4})\b")
SHOT_LINE = re.compile(r"IH_SHOTS (?:shot|saved|done)", re.IGNORECASE)
CRASH = re.compile(r"Fatal error|Critical error|Unhandled Exception|Assertion failed", re.IGNORECASE)
TOOK = re.compile(r"Took ([\d.]+)s to run (\S+)")
CONTAINER_EXT = (".pak", ".utoc", ".ucas")
HISTORY_FIELDS = ["when", "config", "exit", "minutes", "archive_mb", "containers_mb",
                  "warnings", "errors", "smoke_pictures", "smoke_errors"]
GROWTH_FLAG = 1.20


def read(path):
    if not path or not os.path.exists(path):
        return ""
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def parse_uat(text):
    phases, cats, top = [], collections.Counter(), collections.Counter()
    exit_code, compile_errors = None, 0
    phase, cook_seconds = None, None
    for line in text.splitlines():
        m = PHASE.search(line)
        if m:
            phases.append(f"{m.group(1).lower()} {m.group(2).lower()}")
            phase = m.group(1).lower() if m.group(2) == "STARTED" else None
            continue
        m = TOOK.search(line)
        if m and phase == "cook":
            # UAT prints how long the cook commandlet ran; that is the cook-time budget's number.
            cook_seconds = (cook_seconds or 0.0) + float(m.group(1))
            continue
        m = EXITCODE.search(line)
        if m:
            exit_code = int(m.group(1))
            continue
        m = CATEGORY.search(line)
        if m:
            cats[(m.group(1), m.group(2).lower())] += 1
            if m.group(2) == "Warning":
                # Paths and numbers vary per asset; fold them so the same warning groups together.
                msg = re.sub(r"/Game/\S+|[A-Z]:\\\S+|\d+", "#", m.group(3))[:140]
                top[f"{m.group(1)}: {msg}"] += 1
            continue
        m = COMPILE.search(line)
        if m and m.group(1) == "error":
            compile_errors += 1
    return {
        "uat_exit": exit_code,
        "cook_minutes": round(cook_seconds / 60.0, 1) if cook_seconds is not None else None,
        "success": "BUILD SUCCESSFUL" in text and exit_code in (0, None),
        "phases": phases,
        "warnings": sum(n for (c, k), n in cats.items() if k == "warning"),
        "errors": sum(n for (c, k), n in cats.items() if k == "error") + compile_errors,
        "by_category": {f"{c} {k}": n for (c, k), n in sorted(cats.items())},
        "top_warnings": top.most_common(10),
    }


def dir_sizes(root):
    total = containers = 0
    if root and os.path.isdir(root):
        for d, _, files in os.walk(root):
            for f in files:
                n = os.path.getsize(os.path.join(d, f))
                total += n
                if f.lower().endswith(CONTAINER_EXT):
                    containers += n
    return round(total / 1048576, 1), round(containers / 1048576, 1)


def content_counts(root):
    """Asset packages (.uasset/.umap) per content folder: ItsHistory/<Studio> for the game's own folders,
    the top-level folder name for anything else (Megascans, Fab, Characters, ...)."""
    counts = {}
    if root and os.path.isdir(root):
        for d, _, files in os.walk(root):
            n = sum(1 for f in files if f.lower().endswith((".uasset", ".umap")))
            if not n:
                continue
            parts = os.path.relpath(d, root).replace("\\", "/").split("/")
            if parts[0] == ".":
                key = "(root)"
            elif parts[0] == "ItsHistory" and len(parts) > 1:
                key = "ItsHistory/" + parts[1]
            else:
                key = parts[0]
            counts[key] = counts.get(key, 0) + n
    return counts


def cooked_vs_source(content, cooked):
    """Rows of folder, source packages, cooked packages. A folder with source assets but nothing cooked
    is what a packaged game silently lacks (only soft-referenced and outside DirectoriesToAlwaysCook)."""
    if not content or not cooked:
        return None
    src, out = content_counts(content), content_counts(cooked)
    rows = [{"folder": k, "source": src.get(k, 0), "cooked": out.get(k, 0)} for k in sorted(set(src) | set(out))]
    return {"rows": rows, "missing": [r["folder"] for r in rows if r["source"] and not r["cooked"]]}


def parse_smoke(text, shots_dir):
    pictures = 0
    if shots_dir and os.path.isdir(shots_dir):
        pictures = sum(1 for f in os.listdir(shots_dir) if f.lower().endswith(".png"))
    return {
        "pictures": pictures,
        "shot_lines": len(SHOT_LINE.findall(text)),
        "errors": sum(1 for line in text.splitlines() if ": Error:" in line),
        "crashed": bool(CRASH.search(text)),
    }


def append_history(path, row):
    prev = None
    if os.path.exists(path):
        with open(path, encoding="utf-8", newline="") as f:
            ok = [r for r in csv.DictReader(f) if r.get("exit") == "0"]
        prev = ok[-1] if ok else None
    new = not os.path.exists(path)
    with open(path, "a", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=HISTORY_FIELDS)
        if new:
            w.writeheader()
        w.writerow({k: row.get(k, "") for k in HISTORY_FIELDS})
    return prev


def check_budget(s, path):
    """PIP-12: limits from package_budget.json ({"cook_minutes": 90, ...}). Each limit is a maximum,
    except keys ending in _min. Missing numbers (e.g. no cook ran) are reported as unknown, never as a pass."""
    if not path or not os.path.exists(path):
        return None
    with open(path, encoding="utf-8") as f:
        limits = {k: v for k, v in json.load(f).items() if not k.startswith("_")}
    values = {"cook_minutes": s["uat"].get("cook_minutes"), "package_minutes": s["minutes"],
              "archive_mb": s["archive_mb"], "containers_mb": s["containers_mb"],
              "warnings": s["uat"]["warnings"], "smoke_pictures_min": s["smoke"]["pictures"]}
    rows = []
    for k, limit in limits.items():
        v = values.get(k)
        if v is None:
            ok = None
        elif k.endswith("_min"):
            ok = v >= limit
        else:
            ok = v <= limit
        rows.append({"key": k, "value": v, "limit": limit, "ok": ok})
        if ok is False:
            s["flags"].append(f"OVER BUDGET {k}: {v} vs {'min ' if k.endswith('_min') else ''}{limit}")
    return rows


def summarise(a):
    uat = parse_uat(read(a.log))
    archive_mb, containers_mb = dir_sizes(a.archive)
    smoke = parse_smoke(read(a.smoke_log), a.shots)
    s = {"config": a.config, "exit": a.exit, "minutes": a.minutes, "archive_mb": archive_mb,
         "containers_mb": containers_mb, "uat": uat, "smoke": smoke, "flags": []}
    cooked = cooked_vs_source(getattr(a, "content", None), getattr(a, "cooked", None))
    if cooked is not None:
        s["cooked"] = cooked
        for f in cooked["missing"]:
            s["flags"].append(f"nothing cooked from /Game/{f} (has source assets)")
    if smoke["crashed"]:
        s["flags"].append("smoke run log shows a crash or assertion")
    budget = check_budget(s, getattr(a, "budget", None))
    if budget is not None:
        s["budget"] = budget
    if a.history:
        # Local PC time on purpose: the history is read by people on that PC.
        row = {"when": datetime.now().astimezone().strftime("%Y-%m-%d %H:%M"), "config": a.config, "exit": a.exit,
               "minutes": a.minutes, "archive_mb": archive_mb, "containers_mb": containers_mb,
               "warnings": uat["warnings"], "errors": uat["errors"],
               "smoke_pictures": smoke["pictures"], "smoke_errors": smoke["errors"]}
        prev = append_history(a.history, row)
        if prev and a.exit == 0:
            for key in ("archive_mb", "containers_mb", "minutes", "warnings"):
                try:
                    before, now = float(prev[key]), float(row[key])
                except (TypeError, ValueError):
                    continue
                if before > 0 and now > before * GROWTH_FLAG:
                    s["flags"].append(f"{key} grew {before:g} -> {now:g} (over 20%) since {prev['when']}")
    return s


def render(s):
    u, m = s["uat"], s["smoke"]
    out = [f"config={s['config']} exit={s['exit']} minutes={s['minutes']} uat_exit={u['uat_exit']}",
           f"archive={s['archive_mb']} MB containers={s['containers_mb']} MB",
           f"cook: {u.get('cook_minutes')} min; cook/build: {u['warnings']} warnings, {u['errors']} errors; phases: {', '.join(u['phases']) or 'none seen'}",
           f"smoke: {m['pictures']} pictures, {m['errors']} log errors{', CRASH' if m['crashed'] else ''}"]
    for k, n in sorted(u["by_category"].items(), key=lambda kv: -kv[1])[:8]:
        out.append(f"  {n:5} {k}")
    for msg, n in u["top_warnings"][:5]:
        out.append(f"  top warning x{n}: {msg}")
    if s.get("cooked"):
        out.append("cooked packages per content folder (cooked / source):")
        for r in s["cooked"]["rows"]:
            out.append(f"  {r['cooked']:6} / {r['source']:<6} {r['folder']}")
    for b in s.get("budget") or []:
        mark = {True: "ok  ", False: "OVER", None: "??  "}[b["ok"]]
        out.append(f"budget {mark} {b['key']}: {b['value']} (limit {b['limit']})")
    out += [f"FLAG {f}" for f in s["flags"]]
    return "\n".join(out)


SAMPLE_LOG = """Running AutomationTool...
********** BUILD COMMAND STARTED **********
Building ItsHistory...
********** BUILD COMMAND COMPLETED **********
********** COOK COMMAND STARTED **********
LogCook: Display: Cooking /Game/ItsHistory/Slice/DA_ITH_BuildingKit
Took 1800.0s to run UnrealEditor-Cmd.exe, ExitCode=0
LogMaterial: Warning: Failed to compile Material /Game/ItsHistory/World/M_Brick for platform PCD3D_SM6
LogMaterial: Warning: Failed to compile Material /Game/ItsHistory/World/M_Wood for platform PCD3D_SM6
LogStaticMesh: Warning: SM_Door has 0 LODs
LogCook: Error: Unable to cook package /Game/ItsHistory/Town/LI_Mill
********** COOK COMMAND COMPLETED **********
********** STAGE COMMAND STARTED **********
********** STAGE COMMAND COMPLETED **********
BUILD SUCCESSFUL
AutomationTool exiting with ExitCode=0 (Success)
"""
SAMPLE_SMOKE = """LogItsHistory: Display: IH_SHOTS begin dir=C:\\x
LogItsHistory: Display: IH_SHOTS shot 01_street
LogItsHistory: Display: IH_SHOTS shot 02_house
LogTemp: Error: something small
"""


def put(path, data):
    with open(path, "wb") as f:
        f.write(data)


def selftest():
    with tempfile.TemporaryDirectory() as t:
        log, smoke = os.path.join(t, "package.log"), os.path.join(t, "smoke.log")
        arch, shots = os.path.join(t, "packaged", "Windows"), os.path.join(t, "shots")
        os.makedirs(os.path.join(arch, "ItsHistory", "Content", "Paks"))
        os.makedirs(shots)
        put(log, SAMPLE_LOG.encode())
        put(smoke, SAMPLE_SMOKE.encode())
        put(os.path.join(arch, "ItsHistory", "Content", "Paks", "global.utoc"), b"\0" * 2 * 1048576)
        put(os.path.join(arch, "ItsHistory.exe"), b"\0" * 1048576)
        for n in ("01.png", "02.png"):
            put(os.path.join(shots, n), b"x")
        hist = os.path.join(t, "history.csv")
        ns = argparse.Namespace(log=log, smoke_log=smoke, archive=arch, shots=shots, config="Development",
                                minutes=10.0, exit=0, history=hist, json=None)
        s = summarise(ns)
        u = s["uat"]
        assert u["success"] and u["uat_exit"] == 0, u
        assert u["warnings"] == 3 and u["errors"] == 1, u
        assert u["phases"][:2] == ["build started", "build completed"], u["phases"]
        assert u["top_warnings"][0][1] == 2, u["top_warnings"]  # the two material warnings fold together
        assert s["archive_mb"] == 3.0 and s["containers_mb"] == 2.0, s
        assert s["smoke"] == {"pictures": 2, "shot_lines": 2, "errors": 1, "crashed": False}, s["smoke"]
        assert s["flags"] == [], s["flags"]
        # Second run: the package doubles, so it is flagged against the first.
        put(os.path.join(arch, "ItsHistory", "Content", "Paks", "global.ucas"), b"\0" * 3 * 1048576)
        s2 = summarise(ns)
        assert any(f.startswith("archive_mb grew") for f in s2["flags"]), s2["flags"]
        assert render(s2)
        assert u["cook_minutes"] == 30.0, u
        budget = os.path.join(t, "budget.json")
        put(budget, b'{"_note": "x", "cook_minutes": 20, "archive_mb": 100, "smoke_pictures_min": 1, "nope": 5}')
        ns.budget = budget
        s4 = summarise(ns)
        rows = {b["key"]: b["ok"] for b in s4["budget"]}
        assert rows == {"cook_minutes": False, "archive_mb": True, "smoke_pictures_min": True, "nope": None}, rows
        assert "FLAG OVER BUDGET cook_minutes: 30.0 vs 20" in render(s4), render(s4)
        ns.budget = None
        # Cooked vs source: Megascans has source but nothing cooked -> flagged.
        content, cooked = os.path.join(t, "Content"), os.path.join(t, "Cooked")
        for root, rel in ((content, "ItsHistory/Slice/A.uasset"), (content, "ItsHistory/Slice/Map.umap"),
                          (content, "Megascans/Brick/T.uasset"), (cooked, "ItsHistory/Slice/A.uasset"),
                          (cooked, "ItsHistory/Slice/A.uexp"), (cooked, "ItsHistory/Slice/Map.umap")):
            os.makedirs(os.path.dirname(os.path.join(root, rel)), exist_ok=True)
            put(os.path.join(root, rel), b"x")
        ns.content, ns.cooked, ns.history = content, cooked, None
        s3 = summarise(ns)
        assert s3["cooked"]["rows"] == [{"folder": "ItsHistory/Slice", "source": 2, "cooked": 2},
                                        {"folder": "Megascans", "source": 1, "cooked": 0}], s3["cooked"]
        assert s3["cooked"]["missing"] == ["Megascans"], s3["cooked"]
        assert "FLAG nothing cooked from /Game/Megascans (has source assets)" in render(s3)
    print("package_report selftest OK")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--log")
    ap.add_argument("--smoke-log")
    ap.add_argument("--archive")
    ap.add_argument("--shots")
    ap.add_argument("--config", default="Development")
    ap.add_argument("--minutes", type=float, default=0.0)
    ap.add_argument("--exit", type=int, default=0)
    ap.add_argument("--content", help="project Content dir (source assets)")
    ap.add_argument("--cooked", help="cooked Content dir, e.g. Saved/Cooked/Windows/ItsHistory/Content")
    ap.add_argument("--budget", help="package_budget.json (PIP-12)")
    ap.add_argument("--json")
    ap.add_argument("--history")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    if not a.log:
        ap.error("--log is required")
    s = summarise(a)
    print(render(s))
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump(s, f, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
