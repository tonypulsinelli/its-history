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

## Findings, 16 Dec 2026 afternoon (main `9b3b8bb`, with narrative data)

Sweep: 14 player policies × 16 seeds, 8 lives, 500 years, with `Data/Narrative`, the likeness hook
and a save→load→continue check at every death. 224 runs, 1,333 lives, 0 crashes, 0 soft-locks,
28/28 determinism reruns matched. Report: `Tools/QA/Reports/2026-12-16-pm-narrative.md`.
Bug cards follow `Tools/QA/bug-template.md`.

| Card | Sev | Owner | Finding | Repro | Suggested fix |
|---|---|---|---|---|---|
| QA-15 | S1 | Sim | **Saves stop loading for good** once an achievement is granted during a time-skip (Dynasty, Dead Letter, yearly grants): `grant()` (`Sim/Private/Fate.cpp:21`) files the fact with actor `soul.current` = -1, and `load()` refuses -1 in id lists ("reference out of range"). 90 of 1,226 save checks failed, in 37 of 224 runs. With a local one-line patch (no actor when dead), all 97 checks on 7 policies matched hash-for-hash through the time-skip. | `qa_playtest --no-probes --seeds 1 --policies family --lives 3 --max-years 300` → `save.load_failed`, `fact.bad_actor` | Empty actor list when `soul.current == kNone`; consider a loader fix-up for existing saves |
| QA-16 | S3 | Design (Tony/Apoth) + Sim | **Came Up Laughing is near-certain on demand:** a player who goes over the Falls on a friend's dare at full danger every season earns it in 16/16 runs and loops on 100 of 128 lives (25% death per try, every 91 days, and any Falls death with a living darer counts). | policy `darer` | Decide if that is the intended difficulty (e.g. require a once-a-life dare, or lower full-danger odds at the Falls) |
| QA-17 | S3 | Sim | **Your Own Heir is very rare** for a player trying for it: 1 of 80 heir-policy lives (1/16 runs). The child must be the first born in the house after the death, and the family often moves or the house passes on. | policy `heir` | Check the window and who stays in the house; Narrative's intent decides the target rate |
| QA-18 | S3 | Narrative + Sim | 3 life events marked `implemented` never fired for a player in 1,333 lives: `pl_dead_letter`, `pl_wrong_story`, `adult_main_street_dark`. 18 of 53 `partial` events never fired either (list in the report). | report § Life events | Check their conditions against the sim; QA reruns after |
| QA-19 | S4 | Narrative | 18 of 55 designed achievements were never earned (was 42): Your Own Grandchild, Haunting, The Same Name, Return to Sender, Family Resemblance, Boom Town, Allegedly, Unmarked, Setting the Record Straight, Long Table, Some Things Never Change, Water Under the Bridge, Cupid Unlicensed, Superstitious, Wrong Door, Family Tradition, Full Circle, Nana Bell Knew. Several have no grant rule yet (`grant: null`). | report § Achievement reachability | Grant rules, or QA policies that chase them (QA will add grandchild player (added; see chasers below)) |
| QA-20 | S4 | Sim | **Long Table can't be earned:** a player who always wants children peaked at 5 in 91 lives (16 runs). | `qa_playtest --no-probes --seeds 1-16 --policies bigfamily --lives 8 --max-years 500` | Check fertility window and birth spacing against a 6-child target, or lower the bar |
| QA-21 | S4 | Sim | **Unmarked never earned** by a hermit (no bonds, no children, lives to 100+): 0/16 runs, 85 lives. Either a stone still goes up or a living person keeps a memory. | `--policies hermit` as above | Log which condition fails at death; consider letting faded memories of a recluse lapse |
| QA-22 | S4 | Narrative + Sim | **Superstitious (5 rebirth choices) unreached:** a player chasing omens unlocked the choice at most 4 times in a run, even over 1,000 years (9–12 lives). | `--policies omens --lives 14 --max-years 1000` | Ease omens or lower the bar to 4 |
| QA-23 | S4 | Town + Sim | **Allegedly unreached:** Town Hall never reached EmptyLot in 112 runs × 500 years. | any sweep | Confirm Town Hall can decay that far; else a town event that razes it |

**Resolved by this round:**
- **QA-05 pacing:** fixed by the life-event director. The longest quiet stretch in an ordinary life fell from a median 35 years (7.8 real hours) to 4.5 years (about 1 real hour). An ordinary life now has about 64 life events, with no event repeating more than about 4 times in a life.
- **QA-06:** 37 of 55 achievements are now reachable (was 13).
- **QA-08 medicine:** medicine now matters. Taking it every week gives a median age at death of 82.4, against 72.7 without.

## Achievement chasers, 16 Dec 2026 evening (main `4ca14bd`)

Narrative asked whether the rare achievements are reachable when a player tries. Seven chaser policies
(see `Tools/QA/README.md`, plus completionist) × 16 seeds, 8 lives, 500 years (plus a 14-life / 1,000-year run for the
multi-life ones), with narrative, likeness and the save check. 0 crashes, 0 save failures.

| Achievement | Chaser | Runs earning it | Notes |
|---|---|---|---|
| Your Own Grandchild | grandparent / looper | 16/16, 16/16 | own_grandchild fired on 52 of 122 lives. Easy once you know the trick. |
| Long Table (6 children) | bigfamily | 0/16 | Most children any life had was 5, even always wanting more: QA-20 (Sim). |
| Unmarked | hermit | 0/16 | Hermits lived to 100+, but someone still remembered them or a stone went up: QA-21 (Sim). |
| Superstitious (5 choices) | omens | 0/16 (0/16 in 1,000 years) | At most 4 lives in a run unlocked the choice, in 9–12 lives: QA-22 (Narrative/Sim tuning). |
| Wrong Door | grudge | 1/16 | Reachable, rare. |
| Family Tradition | looper | 1/16 (2/16 in 1,000 years) | Reachable, rare. |
| Full Circle | looper | 0/16 (1/16 in 1,000 years) | Reachable only in very long runs; own_mother fired once in 126 lives. |
| Allegedly | all | 0/112 | Town Hall never reached EmptyLot in 500 years: QA-23 (Town/Sim). |

QA-16 re-measure on Sim's `d781276` (Came Up Laughing needs 61+, once per run, 1 in 4): a young
darer never earns it (0/16 runs, 0/125 lives). A `latedarer` who dares only from 61 earns it in 14/16
runs; 14 of 38 eligible tries came back (37%, a little above 1 in 4).

Harness fix: the loop invariants now know own_grandchild (a loop can land on a grandchild), and a
descendant born after a normal gap is an ordinary rebirth, not a broken loop.

## Evening sweep, 16 Dec 2026 (main `50ba3c9`)

21 policies × 12 seeds, 8 lives, 500 years, with narrative, likeness and the save check: 252 runs,
1,615 lives, 0 crashes, 0 soft-locks, 42/42 determinism reruns matched, 1,332 save round trips with
0 failures, 0 invariant violations. Report: `Tools/QA/Reports/2026-12-16-evening.md`.

- 48 of 55 achievements earned (was 37). Never: Boom Town, Allegedly, Setting the Record Straight,
  Some Things Never Change, Water Under the Bridge, Cupid Unlicensed, Nana Bell Knew.
- QA-21 Unmarked: the hermit (now `keepToYourself`, and turns the stone down when offered) earns it in 12/12 runs.
- Haunting (SIM-20) is reachable: the grudge player earned it in 1/12 runs, but none of the six
  `pl_haunt_*` life events fired, and none of the `pl_heir_*` ones either (Narrative + Sim, `needs_sim`).
- Partial life events that never fired for a player in 1,615 lives include everyday ones:
  `adult_own_wedding`, `adult_buy_house`, `adult_graduation`, `adult_laid_off`, `child_parents_fight`.

Library edge-input sweep: `Tools/QA/Reports/2026-12-16-libfuzz.md` (harnesses `Tools/QA/LibFuzz`,
`Tools/QA/LibFuzz2`). Fixes verified by QA: Lighting #171, VFX #161, Animation #172, Gameplay #183.
