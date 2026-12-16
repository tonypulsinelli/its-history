#!/usr/bin/env python3
"""First-life digest for the vertical slice (NAR-02).

Runs the headless runner for one seed, first life only, and prints what the
player's first life looked like by stage (Infant, Child, Adolescent, Adult,
Elder, Death): which life_events.json moments fired (by event id), how many,
the longest quiet stretch, and the death and legacy text.

Usage:
  python3 Data/Narrative/tools/first_life.py                 # seed 1
  python3 Data/Narrative/tools/first_life.py --seed 7 --check
  python3 Data/Narrative/tools/first_life.py --seeds 20      # table over seeds 1..20
  python3 Data/Narrative/tools/first_life.py --runner build/its_history_runner

--check exits 1 if, in any life checked: a stage the life reached has no life
event, a quiet stretch (years between two moments, counting from birth) is
longer than 8 years, or one event id fires more than 4 times.

Stages use the sim's ages (World::stageOf): Infant under 4, Child under 13,
Adolescent under adultAge (18), Adult under elderAge (61), Elder after. The
runner prints years, not days, so an age is known to within a year; the
event's own stage and alsoStages settle the rest.

Standard library only. It's History, a game by Apoth/TP.
"""
import argparse
import collections
import concurrent.futures
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
NARRATIVE = ROOT / "Data" / "Narrative"
DEFAULT_RUNNER = ROOT / "build" / "its_history_runner"
STAGES = ["Infant", "Child", "Adolescent", "Adult", "Elder", "Death"]
SHORT = {"Infant": "Inf", "Child": "Chi", "Adolescent": "Ado", "Adult": "Adu", "Elder": "Eld", "Death": "Dth"}
MAX_QUIET = 8
MAX_REPEATS = 4


# --- life_events.json -> matchers ------------------------------------------------------

def strings(x):
    if isinstance(x, str):
        return [x]
    if isinstance(x, list):
        return [s for y in x for s in strings(y)]
    if isinstance(x, dict):
        return [s for y in x.values() for s in strings(y)]
    return []


def pattern(template):
    """A template with its {tokens} stripped, as a regex over the printed text."""
    parts = re.split(r"\{[^}]*\}", template.strip())
    return re.compile("^" + "(.+?)".join(re.escape(p) for p in parts) + "$", re.S)


class Bank:
    def __init__(self, narrative_dir):
        data = json.loads((pathlib.Path(narrative_dir) / "life_events.json").read_text(encoding="utf-8"))
        self.events = {e["id"]: e for e in data["events"]}
        self.matchers = []  # (event id, regex, literal length)
        for e in data["events"]:
            for t in strings(e.get("text")) + strings(e.get("textVariants")) + strings(e.get("textByBuildingStage")):
                lit = len(re.sub(r"\{[^}]*\}", "", t))
                self.matchers.append((e["id"], pattern(t), lit))
        self.labels = {}
        for e in data["events"]:
            self.labels[e["id"]] = [pattern(c.get("label", "")) for c in e.get("choices", [])]

    def identify(self, text, label):
        hits = {}
        for eid, rx, lit in self.matchers:
            if rx.match(text):
                hits[eid] = max(hits.get(eid, 0), lit)
        if len(hits) > 1 and label:
            by_label = {k: v for k, v in hits.items() if any(r.match(label) for r in self.labels[k])}
            hits = by_label or hits
        if not hits:
            return None
        return max(hits.items(), key=lambda kv: (kv[1], kv[0]))[0]  # the most literal text wins


# --- the runner ----------------------------------------------------------------------

def stage_of(age):
    if age < 4:
        return "Infant"
    if age < 13:
        return "Child"
    if age < 18:
        return "Adolescent"
    if age < 61:
        return "Adult"
    return "Elder"


def run_runner(runner, seed, narrative_dir):
    cmd = [str(runner), "--seed", str(seed), "--lives", "1", "--narrative", str(narrative_dir), "--verbose"]
    out = subprocess.run(cmd, capture_output=True, text=True)
    if out.returncode != 0:
        raise RuntimeError("runner failed (%d) for seed %d: %s" % (out.returncode, seed, out.stderr.strip()[:300]))
    return out.stdout


YEAR = re.compile(r"Year (\d+)")


def parse_life(stdout, bank, seed):
    lines = stdout.splitlines()
    life = {"seed": seed, "name": "?", "born": None, "home": "", "records": [], "moments": [],
            "died": None, "deathLine": "", "epitaph": [], "achievements": [], "omens": "", "unmatched": []}
    i = 0
    while i < len(lines) and not lines[i].startswith("LIFE 1:"):
        i += 1
    if i == len(lines):
        raise RuntimeError("seed %d: no 'LIFE 1:' header in runner output" % seed)
    m = re.match(r"LIFE 1: (.*?), born Year (\d+)", lines[i])
    life["name"], life["born"] = m.group(1), int(m.group(2))
    i += 1
    section = "records"
    while i < len(lines):
        ln = lines[i]
        if ln.startswith("=====") and section != "records":
            break
        if ln.startswith("  Home:"):
            life["home"] = ln.split(":", 1)[1].strip()
        elif ln.startswith("  Moments of this life"):
            section = "moments"
        elif section == "records" and re.match(r"  \[Year \d+\] ", ln):
            y, text = re.match(r"  \[Year (\d+)\] (.*)", ln).groups()
            life["records"].append((int(y), text))
            if text.startswith("Achievement: "):
                life["achievements"].append(text[len("Achievement: "):])
        elif section == "moments" and re.match(r"    \[Year \d+\] ", ln):
            y, text = re.match(r"    \[Year (\d+)\] (.*)", ln).groups()
            label = result = ""
            if i + 1 < len(lines) and lines[i + 1].startswith("      -> ["):
                lm = re.match(r"      -> \[(.*?)\] (.*)", lines[i + 1])
                if lm:
                    label, result = lm.groups()
                i += 1
            eid = bank.identify(text, label)
            if eid is None:
                life["unmatched"].append(text)
            life["moments"].append({"year": int(y), "text": text, "label": label, "result": result, "id": eid})
        elif ln.startswith("  Died Year"):
            section = "death"
            life["deathLine"] = ln.strip()
            dm = re.match(r"  Died Year (\d+), (.*), aged (\d+)\.", ln)
            if dm:
                life["died"] = {"year": int(dm.group(1)), "cause": dm.group(2), "age": int(dm.group(3))}
        elif ln.startswith("  Omens of this life"):
            life["omens"] = ln.split(":", 1)[1].strip()
        elif ln.startswith("      | "):
            life["epitaph"].append(ln[8:])
        elif ln.startswith("  No headstone."):
            life["epitaph"] = []
        i += 1
    if not life["died"]:  # the summary still says when the run stopped
        sm = re.search(r"RUN SUMMARY \(Year \d+ to Year (\d+)\)", stdout)
        life["endYear"] = int(sm.group(1)) if sm else life["born"]
    else:
        life["endYear"] = life["died"]["year"]
    assign_stages(life, bank)
    return life


def assign_stages(life, bank):
    born = life["born"]
    # Printed age at death against the year labels gives the birthday's side of the year.
    offset = 0
    if life["died"]:
        offset = (life["died"]["year"] - born) - life["died"]["age"]
    life["offset"] = offset
    for mo in life["moments"]:
        ev = bank.events.get(mo["id"]) if mo["id"] else None
        dy = mo["year"] - born
        mo["age"] = max(0, dy - offset)
        if ev:  # whole-year age: one of dy-1 and dy, the one the event's ageRange allows
            lo, hi = ev.get("ageRange", [0, 200])
            fits = [a for a in (dy - offset, dy - 1 + offset) if 0 <= a and lo <= a <= hi]
            if fits:
                mo["age"] = fits[0]
        if ev and ev["stage"] == "Death":
            mo["stage"] = "Death"
            continue
        cands = [stage_of(a) for a in (dy - 1, dy) if a >= 0] or ["Infant"]
        allowed = set()
        if ev:
            allowed = {ev["stage"]} | set(ev.get("alsoStages", []))
            lo, hi = ev.get("ageRange", [0, 200])
            inrange = [stage_of(a) for a in (dy - 1, dy) if lo <= a <= hi and a >= 0]
            if inrange:
                cands = inrange
        fit = [s for s in cands if s in allowed] or cands
        mo["stage"] = fit[0] if len(set(fit)) == 1 else stage_of(dy - offset)
    end_age = life["died"]["age"] if life["died"] else life["endYear"] - born
    reached = [s for s in STAGES[:5] if STAGES.index(s) <= STAGES.index(stage_of(end_age))]
    if life["died"]:
        reached.append("Death")
    life["reached"] = reached
    years = [born] + [m["year"] for m in life["moments"]] + [life["endYear"]]
    quiet, at = 0, (born, born)
    for a, b in zip(years, years[1:]):
        if b - a > quiet:
            quiet, at = b - a, (a, b)
    life["quiet"], life["quietAt"] = quiet, at
    life["counts"] = collections.Counter(m["stage"] for m in life["moments"])
    life["ids"] = collections.Counter(m["id"] or "?" for m in life["moments"])


def problems(life):
    out = []
    for s in life["reached"]:
        if life["counts"].get(s, 0) == 0:
            out.append("%s reached with no life event" % s)
    if life["quiet"] > MAX_QUIET:
        a, b = life["quietAt"]
        age0 = life["born"] + life["offset"]
        out.append("quiet for %d years (Year %d to Year %d, ages %d-%d)" % (life["quiet"], a, b, max(0, a - age0), b - age0))
    for eid, n in sorted(life["ids"].items()):
        if n > MAX_REPEATS:
            out.append("%s fired %d times" % (eid, n))
    if life["unmatched"]:
        out.append("%d moment(s) not matched to an event id" % len(life["unmatched"]))
    return out


# --- output --------------------------------------------------------------------------

def digest(life):
    d = life["died"]
    print("Seed %d, life 1: %s, born Year %d%s" % (life["seed"], life["name"], life["born"],
                                                   (" - " + life["home"]) if life["home"] else ""))
    if d:
        print("Died Year %d at %d: %s" % (d["year"], d["age"], d["cause"]))
    else:
        print("Still alive at Year %d (run stopped)" % life["endYear"])
    print("Life events: %d (%d distinct); longest quiet stretch %d years (Year %d to Year %d)"
          % (len(life["moments"]), len(life["ids"]), life["quiet"], life["quietAt"][0], life["quietAt"][1]))
    for s in STAGES:
        ms = [m for m in life["moments"] if m["stage"] == s]
        mark = "" if s in life["reached"] else "  (not reached)"
        print("\n== %s: %d%s" % (s, len(ms), mark))
        if not ms:
            continue
        ages = [m["age"] for m in ms]
        print("   ages %d-%d" % (min(ages), max(ages)))
        per = collections.Counter(m["id"] or "?" for m in ms)
        order = []
        for m in ms:
            k = m["id"] or "?"
            if k not in order:
                order.append(k)
        for k in order:
            first = next(m for m in ms if (m["id"] or "?") == k)
            tag = ("x%d" % per[k]) if per[k] > 1 else ""
            print("   - %-30s %3s  age %2d: [%s] %s" % (k, tag, first["age"], first["label"], first["result"][:80]))
    print("\n== Death and legacy")
    if life["deathLine"]:
        print("   " + life["deathLine"])
    dm = [m for m in life["moments"] if m["stage"] == "Death"]
    for m in dm:
        print("   " + m["text"])
        if m["label"]:
            print("   -> [%s] %s" % (m["label"], m["result"]))
    if life["epitaph"]:
        print("   Headstone:")
        for e in life["epitaph"]:
            print("     | " + e)
    elif d:
        print("   No headstone.")
    if life["achievements"]:
        print("   Achievements: " + ", ".join(life["achievements"]))
    if life["omens"]:
        print("   Omens: " + life["omens"])
    if life["unmatched"]:
        print("\nNot matched to an event id:")
        for t in life["unmatched"]:
            print("   ? " + t)


def table(lives):
    hdr = "seed  name                 age  cause              " + " ".join("%3s" % SHORT[s] for s in STAGES) + \
          "  tot  dist  quiet  maxrep            check"
    print(hdr)
    print("-" * len(hdr))
    for L in lives:
        d = L["died"]
        cnt = " ".join(("%3d" % L["counts"].get(s, 0)) if s in L["reached"] else "  -" for s in STAGES)
        top, n = max(L["ids"].items(), key=lambda kv: (kv[1], kv[0])) if L["ids"] else ("-", 0)
        p = problems(L)
        print("%4d  %-19s  %3s  %-17s  %s  %3d  %4d  %5d  %d %-15s  %s"
              % (L["seed"], L["name"][:19], d["age"] if d else "-", (d["cause"] if d else "alive")[:17], cnt,
                 len(L["moments"]), len(L["ids"]), L["quiet"], n, top[:15], "ok" if not p else "FAIL"))
    print()
    for L in lives:
        for msg in problems(L):
            print("seed %d: %s" % (L["seed"], msg))


LATER_LIFE = ("soul.lives >= 2", "soul.incarnations", "soul.previous", "addressedSoul", "in soul.homes")


def later_life_only(ev):
    """True when a trigger needs a past life, so it can never fire in a first life."""
    return any(any(k in c for k in LATER_LIFE) for c in ev.get("trigger", {}).get("when", []))


def coverage(lives, bank, waiting):
    """Per stage: authored, waiting on the sim, later-life only, first-life pool, fired."""
    fired = collections.Counter()
    in_lives = collections.Counter()
    for L in lives:
        for m in L["moments"]:
            if m["id"]:
                fired[m["id"]] += 1
        for eid in L["ids"]:
            in_lives[eid] += 1
    print("\nCoverage over %d first lives:" % len(lives))
    print("  %-10s %8s %8s %8s %6s %6s %9s %9s" % ("stage", "authored", "waiting", "laterlife", "pool", "fired", "per life", "distinct"))
    for s in STAGES:
        ids = [e for e, ev in bank.events.items() if ev["stage"] == s]
        wait = [e for e in ids if e in waiting]
        later = [e for e in ids if e not in waiting and later_life_only(bank.events[e])]
        pool = [e for e in ids if e not in waiting and e not in later]
        hit = [e for e in ids if fired[e]]
        reached = [L for L in lives if s in L["reached"]]
        per = sum(L["counts"].get(s, 0) for L in reached) / max(1, len(reached))
        dist = sum(len({m["id"] for m in L["moments"] if m["stage"] == s}) for L in reached) / max(1, len(reached))
        print("  %-10s %8d %8d %9d %6d %6d %9.1f %9.1f   (%d lives reached it)"
              % (s, len(ids), len(wait), len(later), len(pool), len(hit), per, dist, len(reached)))
    print("\nPer event (first-life pool and anything that fired): lives it fired in / total fires")
    for s in STAGES:
        ids = [e for e, ev in bank.events.items() if ev["stage"] == s
               and (fired[e] or (e not in waiting and not later_life_only(ev)))]
        ids.sort(key=lambda e: (-in_lives[e], -fired[e], e))
        print("  %s: " % s + ", ".join("%s %d/%d" % (e, in_lives[e], fired[e]) for e in ids))


def waiting_ids(runner, narrative_dir):
    out = subprocess.run([str(runner), "--narrative", str(narrative_dir), "--narrative-report"],
                         capture_output=True, text=True).stdout
    ids, on = set(), False
    for ln in out.splitlines():
        if ln.startswith("Life events:"):
            on = True
            continue
        if ln.startswith("Achievement rules:"):
            break
        if on and ln.startswith("  "):
            ids.add(ln.split()[0])
    return ids


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--seeds", type=int, default=0, help="summary table over seeds 1..N instead of one digest")
    ap.add_argument("--check", action="store_true", help="exit 1 on an empty stage, a quiet stretch over 8 years or an id over 4 fires")
    ap.add_argument("--runner", default=str(DEFAULT_RUNNER), help="path to its_history_runner (default build/its_history_runner)")
    ap.add_argument("--narrative", default=str(NARRATIVE), help="Data/Narrative directory")
    ap.add_argument("--jobs", type=int, default=2, help="runner processes at once for --seeds (default 2)")
    args = ap.parse_args()

    if not pathlib.Path(args.runner).exists():
        sys.exit("runner not found: %s (build it: cmake --build build --target its_history_runner)" % args.runner)
    bank = Bank(args.narrative)
    seeds = list(range(1, args.seeds + 1)) if args.seeds else [args.seed]
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as ex:
        outs = list(ex.map(lambda s: run_runner(args.runner, s, args.narrative), seeds))
    lives = [parse_life(o, bank, s) for o, s in zip(outs, seeds)]

    if args.seeds:
        table(lives)
        coverage(lives, bank, waiting_ids(args.runner, args.narrative))
    else:
        digest(lives[0])
        if args.check:
            p = problems(lives[0])
            print("\nCheck: " + ("ok" if not p else "FAIL"))
            for msg in p:
                print("  - " + msg)
    if args.check:
        return 1 if any(problems(L) for L in lives) else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
