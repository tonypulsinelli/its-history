# Bug card template (QA-13)

*It's History* — a game by **Apoth/TP**. Every studio files bugs this way,
on the board's Cards tab, with the card id prefix of the studio that owns the fix.
QA triages new cards daily (see `Docs/Studios/qa.md`, "Triage").

```
Title:     <what is wrong, in player words>        e.g. "Saves after a time-skip achievement never load"
Card:      <OWNER>-<n>   Found by: <studio/thread>   Sev: S1|S2|S3|S4
Build:     main @ <short sha>   (PC build: <runner log name>, if Unreal)
Where:     <file:line, or screen / verb / data file>

Repro (smallest that shows it):
  <exact command or steps>  e.g. qa_playtest --seeds 1 --policies family --lives 3 --max-years 300
  <seed, policy, life, age, day if it matters>

Expected:  <what should happen, with the rule it comes from (bible, Apoth, CLAUDE.md)>
Actual:    <what happens: numbers, the log line, the hash>
Frequency: <n of m runs / always / once>
Evidence:  <CSV row, ASan trace, screenshot path in /mnt/project-files/...>
Suggested fix (optional): <one line; the owner decides>
Verify by: <the probe, test or sweep that turns green when it is fixed>
```

## Severity

| Sev | Meaning | Response |
|---|---|---|
| S1 | Crash, memory error, lost or unloadable save, determinism break | Fix before anything else in that studio; blocks a milestone gate |
| S2 | Exploit, or a design rule broken (a loop or achievement earned the wrong way) | Next card the owner takes |
| S3 | Balance or pacing that hurts fun | Scheduled by the owner this milestone |
| S4 | Note, cost, polish | Backlog |

## Lifecycle

`New` (anyone files) → `Triaged` (QA sets Sev and owner, adds the repro if missing)
→ `In progress` (owner) → `Fixed` (owner's PR merged) → `Verified` (QA reruns the
"Verify by" check at the merged sha; a fresh Checker, not the fixer) → `Closed`.
A card that fails verification goes back to `In progress` with the new evidence.
