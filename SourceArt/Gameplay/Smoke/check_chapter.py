#!/usr/bin/env python3
# IT'S HISTORY - a game by Apoth/TP. Gameplay studio (GPL-06).
# Checks a game log for the one-chapter run started by the console command ih.gpl.chapter.
#   python SourceArt/Gameplay/Smoke/check_chapter.py <path to the game log>
# Exit 0 when the school, work and dare steps all passed and the chapter ended with pass=1.
import re
import sys

STEPS = ("school", "work", "dare")


def check(lines):
    seen = {}
    fails = []
    done = None
    for line in lines:
        if re.search(r"IH_GPL_CHAPTER start\b", line):  # a later run replaces an earlier one
            seen, fails, done = {}, [], None
            continue
        m = re.search(r"IH_GPL_CHAPTER done pass=(\d)", line)
        if m:
            done = m.group(1) == "1"
            continue
        m = re.search(r"IH_GPL_CHAPTER (\w+) (pass|FAIL)\b(.*)", line)
        if m:
            step, result, rest = m.group(1), m.group(2), m.group(3).strip()
            if result == "pass":
                seen[step] = rest
            else:
                fails.append(f"{step}: {rest}")
    ok = done is True and all(s in seen for s in STEPS) and not fails
    report = []
    for s in STEPS:
        report.append(f"{'PASS' if s in seen else 'MISSING'} {s} {seen.get(s, '')}".rstrip())
    report += [f"FAIL {f}" for f in fails]
    report.append("chapter " + ("PASSED" if ok else "FAILED" if done is not None else "DID NOT FINISH"))
    return ok, report


def main(argv):
    if len(argv) != 2:
        print(__doc__ or "usage: check_chapter.py <log>")
        return 2
    with open(argv[1], encoding="utf-8", errors="replace") as f:
        ok, report = check(f.readlines())
    print("\n".join(report))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
