#!/usr/bin/env python3
"""Summarise an Unreal automation run of ItsHistory.QA.* (QA-11 nightly).

    python3 automation_report.py <qa-tests.log> [--index <ReportExportPath>/index.json] [--expect-min N]

Reads the editor log written by `UnrealEditor-Cmd ... -ExecCmds="Automation RunTests ItsHistory.QA;Quit"`
(and the exported index.json when given) and prints a markdown table of every test with its
result, the first error lines of each failure and the IH_QA_ lines the tests log (hashes).
Skipped or NotRun tests count as failures. Exit 0 when every test succeeded, the run reached its end line and at least --expect-min tests ran (default 1); 1 otherwise;
2 on bad input. Standard library only.
"""
import json
import re
import sys

DONE = re.compile(r"Test Completed\. Result=\{(?P<res>[^}]*)\} Name=\{(?P<name>[^}]*)\} Path=\{(?P<path>[^}]*)\}")
ERR = re.compile(r"LogAutomationController: Error: (?P<msg>.*)")
CRASH = re.compile(r"Fatal error|Assertion failed|Unhandled Exception|=== Critical error:? ===")
FOUND = re.compile(r"Found (\d+) automation tests")
BEGIN = re.compile(r"BeginEvents: (\S+)")
END = re.compile(r"EndEvents: (\S+)")
QUEUE_DONE = re.compile(r"TEST COMPLETE\. EXIT CODE|Automation Test Queue Empty")
NONE_FOUND = re.compile(r"No automation tests matched|Found 0 automation tests")


def parse_log(text):
    tests, errors, qa_lines, crashes = {}, [], [], []
    last = None      # last completed test: UE 5 logs a test's errors after its Completed line
    events_for = None  # inside a "BeginEvents: <path>" ... "EndEvents: <path>" block
    found = None
    for line in text.splitlines():
        f = FOUND.search(line)
        if f:
            found = int(f.group(1))
        b = BEGIN.search(line)
        if b:
            events_for = b.group(1).strip()
            continue
        if END.search(line):
            events_for = None
            continue
        m = DONE.search(line)
        if m:
            last = m.group("path")
            tests[last] = {"result": m.group("res"), "errors": [e for e in errors]}
            errors = []
            continue
        e = ERR.search(line)
        if e:
            msg = e.group("msg").strip()
            target = events_for or last
            if target and target in tests:
                tests[target]["errors"].append(msg)
            else:
                errors.append(msg)
        if "IH_QA_" in line:
            qa_lines.append(line.strip()[-200:])
        if CRASH.search(line):
            crashes.append(line.strip()[-200:])
    none = any(NONE_FOUND.search(l) for l in text.splitlines())
    finished = any(QUEUE_DONE.search(l) for l in text.splitlines())
    return tests, qa_lines, crashes, none, errors, found, finished


def parse_index(path):
    out = {}
    with open(path, encoding="utf-8-sig") as f:
        data = json.load(f)
    for t in data.get("tests", []):
        name = t.get("fullTestPath") or t.get("testDisplayName", "?")
        errs = []
        for entry in t.get("entries", []):
            ev = entry.get("event", {})
            if ev.get("type") == "Error":
                errs.append(ev.get("message", ""))
        out[name] = {"result": t.get("state", "?"), "errors": errs}
    return out


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    try:
        text = open(argv[1], encoding="utf-8", errors="replace").read()
    except OSError as e:
        print(f"cannot read {argv[1]}: {e}")
        return 2
    expect_min = 1
    if "--expect-min" in argv and argv.index("--expect-min") + 1 < len(argv):
        try:
            expect_min = int(argv[argv.index("--expect-min") + 1])
        except ValueError:
            print("--expect-min needs a number")
            return 2
    index_problem = None
    tests, qa_lines, crashes, none, trailing, found, finished = parse_log(text)
    if "--index" in argv and argv.index("--index") + 1 < len(argv):
        try:
            tests.update(parse_index(argv[argv.index("--index") + 1]))
        except (OSError, ValueError) as e:
            index_problem = f"index.json not read ({e}): a missing export usually means the run died"
    ok_names = {"Success", "Passed"}
    passed = [k for k, v in tests.items() if v["result"] in ok_names]
    failed = [k for k, v in tests.items() if v["result"] not in ok_names]
    print("# ItsHistory.QA automation\n")
    print(f"{len(tests)} tests: **{len(passed)} passed, {len(failed)} failed**.\n")
    if tests:
        print("| Test | Result | First error |\n|---|---|---|")
        for k in sorted(tests):
            v = tests[k]
            first = (v["errors"][0] if v["errors"] else "").replace("|", "\\|")[:160]
            print(f"| `{k}` | {v['result']} | {first} |")
        print()
    if qa_lines:
        print("IH_QA lines:\n")
        for l in qa_lines[:40]:
            print(f"    {l}")
        print()
    problems = []
    if crashes:
        problems.append("crash lines: " + "; ".join(crashes[:3]))
    if none or len(tests) < expect_min:
        problems.append(f"only {len(tests)} tests ran (expected at least {expect_min}); is ItsHistoryQA registered?")
    if found is not None and len(tests) < found:
        problems.append(f"the log announced {found} tests but only {len(tests)} completed (cut off?)")
    if tests and not finished:
        problems.append("no end-of-run line (TEST COMPLETE / Automation Test Queue Empty): the run may have been cut off")
    if index_problem:
        problems.append(index_problem)
    if trailing and not tests:
        problems.append("errors before any test completed: " + "; ".join(trailing[:3]))
    for pr in problems:
        print(f"**Problem:** {pr}\n")
    ok = not failed and not problems
    print("QA AUTOMATION " + ("PASSED" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
