#!/usr/bin/env python3
"""How often each life event fires per life, read from real runner output.

Usage (repo root, after building): python3 Data/Narrative/tools/repeat_report.py [seeds] [lives]
Runs its_history_runner --verbose for seeds 1..N, matches each "[Year N] ..." line
back to its event by the whole text template (tokens as wildcards), and prints the
events with the highest per-life maximum. Aim: nothing ordinary over ~4 a life.
"""
import collections, json, re, subprocess, sys

seeds = int(sys.argv[1]) if len(sys.argv) > 1 else 10
lives_per_run = sys.argv[2] if len(sys.argv) > 2 else "3"
events = json.load(open("Data/Narrative/life_events.json"))["events"]
patterns = []
for e in events:
    texts = e.get("text")
    texts = [texts] if isinstance(texts, str) else (texts or [])
    for t in texts:
        parts = re.split(r"\{[^}]*\}", t)
        patterns.append((re.compile("^" + ".*?".join(map(re.escape, parts)) + "$"), e["id"]))
most, total, lives = collections.Counter(), collections.Counter(), 0
for seed in range(1, seeds + 1):
    out = subprocess.run(["./build/its_history_runner", "--seed", str(seed), "--lives", lives_per_run,
                          "--narrative", "Data/Narrative", "--verbose"], capture_output=True, text=True).stdout
    for life in out.split("\nLIFE ")[1:]:
        lives += 1
        seen = collections.Counter()
        for line in life.splitlines():
            m = re.match(r"\s+\[Year \d+\] (.*)", line)
            if not m:
                continue
            for pattern, event_id in patterns:
                if pattern.match(m.group(1)):
                    seen[event_id] += 1
                    break
        for event_id, n in seen.items():
            most[event_id] = max(most[event_id], n)
            total[event_id] += n
print(f"{lives} lives")
for event_id, n in most.most_common(20):
    print(f"{event_id:40} max {n:3}  avg {total[event_id] / max(lives, 1):.2f}")
