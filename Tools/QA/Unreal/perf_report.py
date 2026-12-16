#!/usr/bin/env python3
"""Summarises Unreal CSV profiler captures (Saved/Profiling/CSV/*.csv) against
the QA performance budgets in Tools/QA/Unreal/budgets.json.

    python3 Tools/QA/Unreal/perf_report.py <capture.csv or folder> [--budgets budgets.json]

Standard library only. Prints a markdown table; exits 1 if a budget is blown.
"""
import csv
import glob
import json
import os
import sys


def load_capture(path):
    """Returns {column: [floats]} for the per-frame rows of one CSV profile."""
    with open(path, newline="", encoding="utf-8", errors="replace") as f:
        rows = list(csv.reader(f))
    if not rows:
        return {}
    header = [h.strip() for h in rows[0]]
    cols = {h: [] for h in header}
    for r in rows[1:]:
        if len(r) != len(header) or (r and r[0].startswith("[")):
            continue  # metadata or the repeated header at the end
        for h, v in zip(header, r):
            try:
                cols[h].append(float(v))
            except ValueError:
                pass
    return {h: v for h, v in cols.items() if v}


def pctl(xs, p):
    xs = sorted(xs)
    if not xs:
        return float("nan")
    k = min(len(xs) - 1, max(0, int(round(p / 100.0 * (len(xs) - 1)))))
    return xs[k]


def find(cols, names):
    for n in names:
        for h in cols:
            if h.lower() == n.lower():
                return h
    return None


def main():
    args = sys.argv[1:]
    if not args:
        print(__doc__)
        return 2
    here = os.path.dirname(os.path.abspath(__file__))
    budgets_path = os.path.join(here, "budgets.json")
    if "--budgets" in args:
        budgets_path = args[args.index("--budgets") + 1]
    with open(budgets_path) as f:
        budgets = json.load(f)["metrics"]
    target = args[0]
    files = sorted(glob.glob(os.path.join(target, "*.csv"))) if os.path.isdir(target) else [target]
    failed = False
    for path in files:
        cols = load_capture(path)
        frames = len(next(iter(cols.values()), []))
        print(f"### {os.path.basename(path)} ({frames} frames)\n")
        print("| Metric | Column | p50 | p95 | p99 | max | Budget (p95) | Result |")
        print("|---|---|---|---|---|---|---|---|")
        for m in budgets:
            col = find(cols, m["columns"])
            if not col:
                print(f"| {m['name']} | (not captured) | | | | | {m['p95']} {m['unit']} | n/a |")
                continue
            xs = cols[col]
            p95 = pctl(xs, 95)
            ok = p95 <= m["p95"]
            failed = failed or not ok
            print(f"| {m['name']} | {col} | {pctl(xs,50):.2f} | {p95:.2f} | {pctl(xs,99):.2f} | {max(xs):.2f} | "
                  f"{m['p95']} {m['unit']} | {'ok' if ok else '**over**'} |")
        print()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
