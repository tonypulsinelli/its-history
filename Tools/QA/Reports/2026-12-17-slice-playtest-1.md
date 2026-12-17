# First slice playtest (QA-14), editor -game, batch 18b (hash 2de9b4a29921d0ee)

Source: Slice's `-ihsmoke` run, 16 Dec 23:38Z. Log and 11 pictures are in
`/mnt/project-files/qa/smoke/20261216-2338Z-batch18b/`. `smoke_check.py` passes every Must row
(narrative loaded, run, death, 47-year time-skip, rebirth, clean exit, 0 error lines).

As Slice noted, this run doesn't count as a played pass. Life 1 sat paused behind the Dawn card
(5:00 → 5:01) until the debug commands forced time on. Batch 20's smoke answers cards and logs
`speed=` per step, and `smoke_check.py` now requires the clock to have run.

## What works
- The full loop works end to end in Unreal: title, life 1, death card ("In memory", years, cause,
  house and children, "Let go"), time-skip, rebirth as a new person 47 years later (Year 79, pop.
  91 → 172), the next life's HUD, Town News of the old self's death, an omen toast and an achievement toast.
- The HUD reads well: name and life number, actions left, needs with Autopilot, the clock with
  speeds 1–4 and pause, Nearby, and Notebook/People/Your day.
- Life 2's street (aerial) shows houses, trees with seasonal colour (green in Apr, autumn in Jul),
  the road, street lamps, parked cars, and warm late light with long shadows.

## Findings
| Id | Sev | Owner | Finding | Picture |
|---|---|---|---|---|
| QA-25 | S1 until proven otherwise | Slice (+ UI, Cinematics) | **Life 1 shows no world.** Every life-1 picture shows only the HUD over flat dark grey, while life 2 renders the town. Slice suspects UI's title screen never handed over in the smoke run (02–06), and 07 is Cinematics' first_friend scene framing nobody (other=0). Batch 20 decides | 02–07 |
| QA-26 | S4 | Slice (smoke) | The time-skip picture is an empty grey vignette. UI traced it: the shot was taken during the Lift beat (IH_SHOT 09 at 13.546, before the gap resolved at 13.888), where by design nothing is drawn. Retake it 4–6 s into TimeSkip (Beat=Years) | 09 |
| QA-27 | S2 | NPC + Slice | **No people anywhere.** Nearby says "Nobody close by" for a newborn at home in both lives, and no townsfolk are visible on the street | 02, 10, 11 |
| QA-28 | S3 (fixed: Gameplay #214, UI #224) | Gameplay + UI | **The first moment of a life is a Dawn card reading "Another season behind you / A quiet season."** with the clock paused. At birth nothing is behind you yet, and the game opens paused behind a card | 02, 11 |
| QA-29 | S4 | World art | The town reads as a blockout: houses sit on flat lawn with no lots, paths or fences, and the cars are black boxes. Expected at this stage; noted for the look-dev bar | 10, 11 |
| QA-30 | S4 | Slice (smoke) | The dare step found no dare for a newborn. Slice fixed this (retry at age 30, #185) | log |
