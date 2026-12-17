#!/usr/bin/env python3
"""PIP-12 nightly package status (It's History, a game by Apoth/TP). Owner: Pipeline.

Run by the runner step `nightly` after package (+ pkgsmoke). Reads the run's outputs in logs\\ and
rewrites only the Pipeline section of STATUS.md (between the PIP-12 markers; the rest of the file is
kept), and prints the same lines. Standard library only, so Unreal's bundled Python runs it.

    nightly_status.py --logs <logs dir> --status <STATUS.md> [--tree <label>] [--when "..."]
    nightly_status.py --selftest
Exit 0 when the nightly passed (package exit=0 and, if it ran, pkgsmoke exit=0), else 1.
"""
import argparse
import json
import os
import sys
import tempfile
from datetime import datetime

BEGIN = "<!-- PIP-12 nightly package: written by tools\\nightly_status.py -->"
END = "<!-- /PIP-12 nightly package -->"


def first_line(path):
    if not os.path.exists(path):
        return None
    with open(path, encoding="utf-8", errors="replace") as f:
        return (f.readline() or "").strip()


def load_json(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def exit_of(line):
    if line and line.startswith("exit="):
        try:
            return int(line[5:].split()[0])
        except ValueError:
            return None
    return None


def build_section(logs, tree, when):
    pkg_line = first_line(os.path.join(logs, "package.result.txt"))
    smoke_line = first_line(os.path.join(logs, "pkgsmoke.result.txt"))
    summary = load_json(os.path.join(logs, "package-summary.json")) or {}
    diff = load_json(os.path.join(logs, "shotdiff-nightly", "report.json"))
    pkg_rc, smoke_rc = exit_of(pkg_line), exit_of(smoke_line)
    passed = pkg_rc == 0 and (smoke_line is None or smoke_rc == 0)
    over = [b for b in summary.get("budget") or [] if b.get("ok") is False]
    verdict = "PASSED" if passed else "FAILED"
    if passed and over:
        verdict = "PASSED, over budget"
    uat = summary.get("uat") or {}
    smoke = summary.get("smoke") or {}
    rows = [
        ("Package (BuildCookRun)", f"{pkg_line or 'did not run'}"
         + (f"; {summary.get('minutes')} min, cook {uat.get('cook_minutes')} min" if summary else "")),
        ("Packaged smoke (pkgsmoke)", smoke_line or "not run"),
        ("Shot tour in the packaged game", f"{smoke.get('pictures', 0)} pictures, {smoke.get('errors', 0)} log errors"
         + (", CRASH" if smoke.get("crashed") else "") if summary else "not run"),
        ("Pictures vs the last package", ", ".join(f"{n} {k.lower()}" for k, n in diff["summary"].items() if n)
         if diff else "no baseline yet"),
        ("Size", f"{summary.get('archive_mb')} MB archive, {summary.get('containers_mb')} MB pak/iostore" if summary else "n/a"),
        ("Warnings / errors", f"{uat.get('warnings')} / {uat.get('errors')}" if summary else "n/a"),
    ]
    budget = summary.get("budget")
    if budget:
        rows.append(("Budgets", "all within" if not over else
                     "OVER: " + "; ".join(f"{b['key']} {b['value']} (limit {b['limit']})" for b in over)))
    lines = [BEGIN, "## Nightly package (Pipeline)", "",
             f"Last run: {when}, tree: {tree}. **{verdict}**", "",
             "| Check | Result |", "|---|---|"]
    lines += [f"| {k} | {str(v).replace('|', '/')} |" for k, v in rows]
    flags = summary.get("flags") or []
    if flags:
        lines += ["", "Flags:"] + [f"- {f}" for f in flags[:12]]
    missing = (summary.get("cooked") or {}).get("missing") or []
    if missing:
        lines += ["", "Content with nothing cooked: " + ", ".join(missing)]
    lines += ["", "Logs: logs\\package.log, logs\\package-summary.json, logs\\pkg-smoke.log, logs\\shotdiff-nightly\\report.md", END]
    return "\n".join(lines) + "\n", passed


def write_status(path, section):
    old = ""
    if os.path.exists(path):
        with open(path, encoding="utf-8", errors="replace") as f:
            old = f.read()
    if BEGIN in old and END in old:
        head, rest = old.split(BEGIN, 1)
        tail = rest.split(END, 1)[1].lstrip("\r\n")
        new = head + section + ("\n" + tail if tail else "")
    elif old:
        new = old.rstrip("\n") + "\n\n" + section
    else:
        new = "# It's History: runner status\n\n" + section
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        f.write(new)
    os.replace(tmp, path)


def selftest():
    with tempfile.TemporaryDirectory() as t:
        logs = os.path.join(t, "logs")
        os.makedirs(os.path.join(logs, "shotdiff-nightly"))
        status = os.path.join(t, "STATUS.md")

        def put(rel, text):
            with open(os.path.join(logs, rel), "w", encoding="utf-8") as f:
                f.write(text)
        # 1. No package at all: FAILED, file created.
        sec, ok = build_section(logs, "batch 21", "2026-12-17 03:30")
        assert not ok and "**FAILED**" in sec and "did not run" in sec, sec
        write_status(status, sec)
        # 2. Passing package + smoke, one budget over, a diff: PASSED, over budget; other sections kept.
        with open(status, "a", encoding="utf-8") as f:
            f.write("\n## Slice notes\nkeep me\n")
        put("package.result.txt", "exit=0 packaged Development in 52 min, smoke run 18 pictures\nsummary...")
        put("pkgsmoke.result.txt", "exit=0 packaged smoke passed, 14 pictures")
        put("package-summary.json", json.dumps({
            "minutes": 52, "archive_mb": 9000, "containers_mb": 8500,
            "uat": {"cook_minutes": 31.5, "warnings": 120, "errors": 0},
            "smoke": {"pictures": 18, "errors": 2, "crashed": False},
            "budget": [{"key": "cook_minutes", "value": 31.5, "limit": 20, "ok": False},
                       {"key": "archive_mb", "value": 9000, "limit": 30000, "ok": True}],
            "flags": ["OVER BUDGET cook_minutes: 31.5 vs 20"], "cooked": {"missing": ["Megascans"]}}))
        put(os.path.join("shotdiff-nightly", "report.json"), json.dumps({"summary": {"SAME": 16, "CHANGED": 2, "NEW": 0}}))
        sec, ok = build_section(logs, "batch 22", "2026-12-18 03:30")
        assert ok and "**PASSED, over budget**" in sec, sec
        assert "cook 31.5 min" in sec and "16 same, 2 changed" in sec and "OVER: cook_minutes 31.5 (limit 20)" in sec, sec
        assert "Content with nothing cooked: Megascans" in sec, sec
        write_status(status, sec)
        with open(status, encoding="utf-8") as f:
            text = f.read()
        assert text.count(BEGIN) == 1 and "batch 22" in text and "batch 21" not in text, text
        assert "## Slice notes\nkeep me" in text, text
        # 3. Smoke failed: FAILED even though the package passed.
        put("pkgsmoke.result.txt", "exit=1 packaged smoke failed: done=False")
        sec, ok = build_section(logs, "batch 23", "x")
        assert not ok and "**FAILED**" in sec, sec
    print("nightly_status selftest OK")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--logs")
    ap.add_argument("--status")
    ap.add_argument("--tree", default="runner tree")
    ap.add_argument("--when", default=None)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    if not a.logs or not a.status:
        ap.error("--logs and --status are required")
    when = a.when or datetime.now().astimezone().strftime("%Y-%m-%d %H:%M %Z")
    section, ok = build_section(a.logs, a.tree, when)
    write_status(a.status, section)
    print(section)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
