#!/usr/bin/env python3
"""Check an It's History smoke-test log (Tools/QA/Unreal/SmokePlan.md, part A).

Usage: python smoke_check.py <log> [--json out.json]
Exit 0 when every Must check passes, 1 otherwise. Plain Python 3, no deps.
"""
import json
import re
import sys

FATAL = re.compile(r"Fatal error|Assertion failed|Unhandled Exception|appError|=== Critical error:? ===")
ENSURE = re.compile(r"Ensure condition failed")
ERROR = re.compile(r"\bError:\s")


def check(text):
    lines = text.splitlines()
    res = []

    def add(name, level, ok, detail=""):
        res.append({"check": name, "level": level, "ok": bool(ok), "detail": detail})

    def find(pat):
        r = re.compile(pat)
        for i, l in enumerate(lines):
            if r.search(l):
                return i, l
        return -1, ""

    steps = [x for x in lines if "IH_SMOKE step" in x]
    add("smoke script ran (-ihsmoke)", "Should", len(steps) >= 8, f"{len(steps)} IH_SMOKE step lines")
    # Slice's smoke logs speed=<n> per step (from #185 125d288). Time must actually run in
    # the life-1 steps before the debug "step speed" forces it, not sit paused behind a card.
    early = []
    for x in steps:
        if re.search(r"IH_SMOKE step speed\b", x):
            break
        early.append(x)
    parsed = [re.search(r"speed=([0-9.]+)", x) for x in early]
    speeds = [float(m.group(1)) for m in parsed if m]
    if speeds:
        add("clock ran before the debug speed-up", "Must", any(v > 0 for v in speeds),
            f"speeds logged before 'step speed': {speeds}")
    elif steps:
        add("clock ran before the debug speed-up", "Should", False,
            "no speed=<n> on the early IH_SMOKE steps: can't tell whether time ran (older smoke, or the format changed)")
    i, l = find(r"IH_NARRATIVE loaded .* life events")
    add("narrative loaded", "Must", i >= 0, l.strip()[-160:])
    i_run, l = find(r"New run: seed")
    add("run started", "Must", i_run >= 0, l.strip()[-160:])
    i_end, l = find(r"Life 1 ends:")
    add("first life ended", "Must", i_end >= 0, l.strip()[-160:])
    i_skip, l = find(r"Time-skip -?\d+ -> -?\d+ \(\d+ years\)")
    add("time-skip ran", "Must", i_skip >= 0 and i_skip > i_end >= 0, l.strip()[-160:])
    alive_after = [k for k, x in enumerate(lines) if re.search(r"Phase \S+ -> \S*(Living|Reborn)\b", x) and k > max(i_skip, i_end)]
    add("second life started", "Must", i_skip >= 0 and len(alive_after) > 0,
        lines[alive_after[0]].strip()[-160:] if alive_after else "no 'Phase ... -> Reborn/Living' after the skip")
    fatals = [x.strip() for x in lines if FATAL.search(x)]
    exited = any(re.search(r"LogExit: Exiting|Log file closed", x) for x in lines)
    add("clean exit, no crash", "Must", exited and not fatals,
        ("; ".join(fatals[:3]) if fatals else "") + ("" if exited else " no exit line"))
    ensures = [x.strip() for x in lines if ENSURE.search(x)]
    add("no ensures", "Should", not ensures, "; ".join(ensures[:3]))
    errors = [x.strip() for x in lines if ERROR.search(x)]
    add("error lines under 50", "Should", len(errors) < 50, f"{len(errors)} error lines")
    missing = [x.strip() for x in lines if "IH_NARRATIVE missing" in x]
    add("narrative complete", "Should", not missing, "; ".join(missing[:3]))
    top = {}
    for e in errors:
        key = re.sub(r"\d+", "#", e.split("]", 2)[-1])[:140]
        top[key] = top.get(key, 0) + 1
    return res, sorted(top.items(), key=lambda kv: -kv[1])[:10]


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    try:
        text = open(argv[1], encoding="utf-8", errors="replace").read()
    except OSError as e:
        print(f"cannot read {argv[1]}: {e}")
        return 2
    res, top = check(text)
    for r in res:
        print(f"{'PASS' if r['ok'] else 'FAIL'} [{r['level']}] {r['check']}: {r['detail']}")
    if top:
        print("Top error lines:")
        for k, n in top:
            print(f"  {n:4d}  {k}")
    must_ok = all(r["ok"] for r in res if r["level"] == "Must")
    print("SMOKE " + ("PASSED" if must_ok else "FAILED"))
    if "--json" in argv and argv.index("--json") + 1 < len(argv):
        out = argv[argv.index("--json") + 1]
        json.dump({"checks": res, "topErrors": top, "passed": must_ok}, open(out, "w"), indent=1)
    return 0 if must_ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
