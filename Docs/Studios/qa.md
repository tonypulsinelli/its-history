# QA and playtest studio

*It's History* — a game by **Apoth/TP**. QA keeps quality high while the
studios speed up: automated playtests at scale, Unreal automation and
performance capture on Tony's PC, and a triaged bug list. QA never fixes
another studio's code; it files cards with repro steps and the production
lead routes them.

- Tools and how to run them: [`Tools/QA/README.md`](../../Tools/QA/README.md)
- Unreal tests and perf capture runbook: [`Tools/QA/Unreal/README.md`](../../Tools/QA/Unreal/README.md)
- Latest sweep report: [`Tools/QA/Reports/2026-12-16-baseline.md`](../../Tools/QA/Reports/2026-12-16-baseline.md)

## Folders (pending registration in STUDIOS.md by Ops)

`Tools/QA/` (QA), `Docs/Studios/qa.md` (QA), `Game/Source/ItsHistoryQA/`
(QA module, registered and built by Slice), `Game/Scripts/ith_qa_*.py`
(runner entries, reviewed by Slice).

## Severity

| Sev | Meaning |
|---|---|
| S1 | Crash, memory error, corrupted save state, determinism break |
| S2 | Exploit or a broken design rule (achievement or loop earned the wrong way) |
| S3 | Balance or pacing problem that hurts fun |
| S4 | Note, cost, or polish |

## Findings, 16 Dec 2026 (baseline at `8f9fe4c`)

Proposed card ids `QA-01`.. until Ops assigns board ids. Owner is the studio
that should fix it.

| Card | Sev | Owner | Finding | Repro | Suggested fix |
|---|---|---|---|---|---|
| QA-01 | S1 | Sim | `validTarget()` (`Sim/Private/Simulation.cpp:109`) only rejects `-1`, so `befriend/insult/flirt/tellFact/sabotage` with any other negative id read `people[size_t(id)]` out of bounds (ASan: heap-buffer-overflow in `Person::alive`). UI passes ids from views, so a stale or bad id is one bug away. | `cmake -S Tools/QA -B b -DQA_SANITIZE=ON && b/qa_playtest --probes-only` → `negative_person_ids` FAIL | `t < 0 ‖ t >= size` |
| QA-02 | S2 | Sim | `actOnPastLife()` counts each entry of `witnesses`, duplicates included: `{w ×10}` adds 1.5 uncanny and grants **Old Soul** in one call. | probe `slip_duplicate_witnesses` (seed 1, life 2, age 16) | De-duplicate witnesses (and skip the player) |
| QA-03 | S2 | Sim (+ design) | Slips cost no action and can repeat the same fact to the same person: 7 calls on one day earn **Old Soul**. | probe `slip_spam_old_soul` | Spend an action per slip, and/or count a fact once per witness |
| QA-04 | S3 | Sim | `writeDeadLetter(text, deliverYear)` overflows `int` for large years (UBSan: signed overflow, `Simulation.cpp:244`), giving a delivery day in the past. | probe `dead_letter_year_range` | Clamp `deliverYear` to founding..founding+1000 |
| QA-05 | S3 | Sim + Narrative | **Pacing:** an ordinary (family) life has a median of 9 player beats in 80 years; the longest quiet stretch is a median 35 years, about **7.8 real hours at the Standard pace** with nothing significant happening to the player (idle players: 10.4 h). `Data/Narrative/life_events.json` and `rare_events.json` aren't read by the sim yet. | report § Pacing | Wire narrative life events into the sim; target a beat every 2–4 sim years (~25–45 real min) |
| QA-06 | S3 | Sim + Narrative | 42 of the 55 designed achievements (`Data/Narrative/achievements.json`) were never earned in 264 runs: the sim doesn't grant them yet (e.g. Your Own Grandchild, Your Own Heir, Haunting, Family Resemblance, Boom Town, Front Page). | report § Achievement reachability | Board card per group; QA re-runs reachability after each lands |
| QA-07 | S3 | Design (Tony/Apoth) | `takeRisk` kills 20% of the time and can be taken daily, so the `risk` player dies within a week of turning 16 in **every** life (234/234), counted as an accident. Death on demand is effectively available, which sidesteps "suicide never counts" for anything that only needs a death, not a same-day one. Own Father closes on 38% of male lives with a child for a diligent player. | report § Loops; policy `risk` | Decide: lower the chance, add cooldown/escalation, or accept |
| QA-08 | S3 | Sim (balance) | Medicine is nearly worthless as a player lever: on medicine every week, median age at death is 81.1 vs 79.9 without. It's also free and unlimited (no action). | report § Pacing | Make medicine matter (bigger effect on frailty/disease) and cost something |
| QA-09 | S4 | Sim | Facts and records are never pruned: 32k facts and 8.8k records after 600 years (yes seed 1), and `deliverDeadLetters` scans every record every week. Time-skip wall time median 0.8 s, worst 4.4 s for a 74-year gap here. | report § Sim cost | Watch with save/load (SIM-04); index sealed letters |
| QA-10 | S4 | Slice | Proposed runner steps `qa_automation` and `qa_perf`, and a `CSV_SCOPED_TIMING_STAT` around the sim step, so perf budgets can be checked per build. | `Tools/QA/Unreal/README.md` | Register `ItsHistoryQA`, add the two steps |

What held up well: 0 crashes, 0 soft-locks, 0 world-invariant violations in
264 runs (and 33 more under ASan/UBSan), every determinism rerun matched, GCC
and Clang produce identical hashes for all 11 player policies, no loop ever
rewarded a suicide, no gap under 2 years without a loop, and every second-or-later
life found echoes of past lives by age 12.

## Follow-ups

- **16 Dec, QA-01..04:** fixed in #37 and verified. All probes pass under ASan.
- **16 Dec, QA-07:** Tony chose to lower the odds and add a cooldown, which landed in #43: a plain risk now kills about 5% of the time (0.25 × 0.6³), and the next one waits 91 days. Re-measured over 24 seeds × 10 lives:
  - The `risk` player now dies at a median age of 18.1 instead of within a week of turning 16. Death on demand is gone.
  - Own Father now closes on 12% of ownfather-policy male lives that have a child (was 38%), and in 7 of 24 runs (was 19 of 24). The mixed player never earns it (was 6 of 24).
  - A player who takes the full-danger risk on the birth day gets 25% per attempt.
  - The `risk_cooldown` probe now asserts the cooldown.
