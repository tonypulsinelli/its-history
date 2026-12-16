# Gameplay studio

*It's History* — a game by **Apoth/TP**.

The player's moment-to-moment play: directing your character, needs and
mood, school and work, dares and habits, pacing a 12 to 24 hour life, Signs
of the omens, and causal-loop days. Design doc:
**[It's History: moment-to-moment gameplay](https://claude.ai/artifact/QgG5TbjAhNkkKQ9nhRWSjS)**.

Folder ownership is in [STUDIOS.md](../STUDIOS.md) (row "Gameplay"); the
Unreal contract is [INTEGRATION.md](../INTEGRATION.md).

## The core frame

A sim day lasts about 2 seconds at the Standard preset, so a Sims-style
24-hour day can't be one sim day. **Every day you play is a season you live:**
one visual day/night cycle covers 91 sim days (`UIHSettings::VisualDaySimDays`),
four played days a year, about 320 in a full life. Routines are scheduled in
clock-face hours; their results (grades, promotions, health) count for the
season. Births, deaths, omens and loops keep their exact sim days.

## What's here

| Path | What it is |
|---|---|
| `Libs/Gameplay/Public/ItsHistoryGameplay/` | `SeasonClock.h` (played hour <-> sim day), `Needs.h` (six needs, moodlets, mood bands), `Actions.h` (action queue, Autopilot, obligations), `Career.h` (stances, season performance, grades, job ladder), `Health.h` (dares, habits, health score), `Pacing.h` (pacing director, Skip ahead, milestones, loop days, life-length estimate), `Omens.h` (omen progress, Sign intensity), `Rng.h` (stateless rolls), `Config.h` (every tunable) |
| `Libs/Gameplay/Tests/GameplayTests.cpp` | 28 tests; `./its_history_gameplay_tests [name-filter]` |
| `Libs/Gameplay/Tools/GameplayProto.cpp` | headless prototype: life length per preset, one Autopilot day per stage, `--dump-config` |
| `Data/Gameplay/gameplay.json` | the shipped tuning, a dump of the C++ defaults (a test checks they match) |

```sh
cmake -S Libs/Gameplay -B build/gameplay -DCMAKE_BUILD_TYPE=Release
cmake --build build/gameplay -j
ctest --test-dir build/gameplay
./build/gameplay/its_history_gameplay_proto            # prototype run
./build/gameplay/its_history_gameplay_proto --dump-config > Data/Gameplay/gameplay.json
./build/gameplay/its_history_gameplay_simrun --seeds 1-6 --lives 3   # whole lives in the real sim
```

The sim run (`Tools/GameplaySimRun.cpp`) is the one target that links the sim:
CMake builds `../../Sim` and `Runner/Policies.cpp` next to it (option
`IHG_SIM_RUN`, on when the sim is there). The library itself still doesn't.

Rules: the sim core's (plain C++17, no engine headers, exceptions, RTTI or
third-party code, `-ffp-contract=off`, no `<random>`). The library doesn't
link the sim. Its enums mirror the contracts and a test pins their order:
`Need` = `ih::ui::NeedKind`, `Stage` = `ih::LifeStage`, `Speed` =
`ih::ui::TimeSpeed`, `Activity` = `ih::ui::Activity`.

## Who decides what (COL-08)

- **Outcomes go through the sim.** Anything that changes a life (a death roll,
  education, a job, illness risk) is the sim's or goes through `PlayerApi`.
  This library computes the player-facing numbers; the sim applies them once
  it has the hooks below. Until then they show in the UI and change nothing.
- **Gameplay-only rolls** (a Shine stance's swing, a Thrill dare's scrape) use
  `Rng.h`: keyed by `ih::Person::seed`, the sim day and a salt. They never
  draw from `World::rng`, so the sim's State hash is untouched and a life
  replays the same.
- **Autopilot never changes the town.** It only picks `autopilot` activities
  (eat, sleep, wash, chat, play...). Social verbs, records, dares and habits
  are the player's choices.
- **No chosen death anywhere.** Reckless and Deadly dares go through the sim's
  TakeRisk verb and the sim rolls; each carries a `danger` in gameplay.json and
  the card shows the sim's own `riskDeathChance(danger)` first. A chance of 1 is
  never offered. Reckless stays off until the TakeRisk verb can pass a danger.
- **UI owns every widget**; Gameplay publishes values. **Slice owns the game
  mode and player controller**; Gameplay plugs in through components in
  `Game/Source/ItsHistoryGameplay/` (card GPL-03).

## Life length and `pacing.normalScale`

The sim's presets size a life at Normal speed throughout. The pacing director
runs sleep, school and work at Ultra and infancy at Fast, so a player who
never touches the speed controls would live a Standard life in about 9.7 real
hours, below Apoth's 12 to 24. `pacing.normalScale` (default **2.0**) slows the
clock so the director's choices land on the preset:

| Preset | Raw clock, lean-back | normalScale 2.0, lean-back | normalScale 2.0, takes every Skip |
|---|---|---|---|
| Brisk 12 h | 6.9 h | about 12.6 h | about 9.1 h |
| Standard 18 h | 9.7 h | about 18.2 h | about 13.0 h |
| Unhurried 24 h | 12.6 h | about 23.8 h | about 17.0 h |

At Standard and 2.0, one played hour at Normal is 16.9 real seconds and a
free evening (8 played hours) about 2.3 minutes. The UE glue multiplies the
sim's `realSecondsPerSimDay` by `normalScale` (it passes `1 / normalScale` to
Slice's `SetPaceScale`, which speeds sim time up by its argument; before GPL-04
it passed `normalScale` itself, so Unreal's clock ran four times faster than
this model). Numbers come from `its_history_gameplay_proto` and move with the data.

### The Demo preset and brief cards (GPL-04)

SIM-05 added a fourth sim preset, **Demo** (0.625 real hours per 80-year life),
for the M1 demo (GPL-06): one whole life in 30 to 45 real minutes. The clock
scales with the preset but the cards don't: 2 s dawn cards (320 a life), 15 s
school and work beats (about 190) and 20 s milestones put about 76 minutes of
cards on top of a 35-minute clock, so a Demo life ran about 1.9 h.

`pacing.brief` (in `gameplay.json`) is the rule: a preset under
`belowHoursPerLife` (**4**) real hours per `referenceLifeYears` (80) life plays
with **brief cards**: no dawn card (`skipDawnCards`; the season summary is a
toast), no beat card (`skipBeats`), no stance picker (`skipStance`; last
season's stance is kept), milestone cards at `cardScale` (**0.5**, so 10 s) and
`brief.normalScale` (**2.0**) instead of `normalScale`. `ihg::paceFor(pacing,
realSecondsPerSimDay)` gives the pacing in effect; `estimateLife` uses it. The
rule reads the preset's pace, not its name, so Brisk, Standard and Unhurried
(12 h and up) never change, and a new short preset gets brief cards by itself.

| Preset (80-year life) | Before GPL-04, lean-back / skipper | GPL-04, lean-back / skipper |
|---|---|---|
| Brisk 12 h | 12.6 h / 9.1 h | 12.6 h / 9.1 h |
| Standard 18 h | 18.2 h / 13.0 h | 18.2 h / 13.0 h |
| Unhurried 24 h | 23.8 h / 17.0 h | 23.8 h / 17.0 h |
| Demo 0.625 h | 1.86 h / 1.68 h (76 min of cards) | **38 min** / 27 min (3 min of cards) |

In Unreal (`UIHGameplaySubsystem`), the glue reads the preset's pace from
Slice (`GetSecondsPerSimDay() x GetPaceScale()`, guards `IHG_SLICE_SECONDS_PER_DAY`
and `IHG_SLICE_PACE_READ`) at each new life and whenever it changes. With brief
cards it skips the stance picker and the beat card, sets
`FIHSeasonSummary::bBrief` (UI: a toast instead of the dawn card), and ends a
pausing milestone moment by itself after `FIHPacingView::MilestoneSeconds` real
seconds (the UI can still dismiss it sooner with `EndMoment`).
`FIHPacingView::bBriefCards` and `PresetHoursPerLife` tell the UI which mode is on.

Slice and UI still know only three presets (`EIHLifePreset`,
`UIHSettings::PresetName`), so Unreal can't pick Demo yet; see "Asks to other
studios".

### Seeded run in the real sim (GPL-02, GPL-04)

`its_history_gameplay_simrun` plays whole lives with a scripted player who does
what `UIHGameplaySubsystem::EndSeason` does once a season: stance, mood and
habits give a performance; pupils send `setEducationEffort`, workers
`setWorkPerformance`; the health score goes to `setLifestyle`; a daredevil
sends Reckless and Deadly dares to `takeRisk(what, danger, place)`. The sim
rolls every outcome (promotions, firings, illness, accidents, death). Four
styles: lean (Autopilot defaults: head down, Okay mood), diligent (shine in a
good mood, exercise, eat well), slacker (coast and skip in a low mood, smoke,
drink), daredevil (lean plus a risky dare in about a quarter of seasons when the
cooldown allows). `--check` (ctest `gameplay_simrun`) plays each seed twice and
needs the same State hash; it also reads every lever back from the sim's Person
(it must keep what it was given), needs school seasons for every style, at
least one sim promotion for lean and diligent workers, and a place on every
dare death.

Who counts as a pupil: the sim teaches everyone from
`population.schoolStartAge` to `schoolEndAge` while the school is open; pupils
have no workplace (the school is a teacher's job). The UE glue used to wait for
`Workplace == School`, which never happens, so no child ever had a school day
in Unreal. Fixed with this run.

Results, seeds 1-6, 3 lives each (mean per life; hours = lean-back real hours
for that life's actual length at the sim's presets; Demo with brief cards):

| Style | Lives | Mean age at death | Brisk 12 h | Standard 18 h | Unhurried 24 h | Demo 0.625 h | Ever worked | Sim promotions | Dares rolled (deaths) |
|---|---|---|---|---|---|---|---|---|---|
| lean | 18 | 62.2 | 9.8 h | 14.2 h | 18.6 h | 30 min | 8 of 18 | 30 | 0 |
| diligent | 18 | 82.9 | 13.6 h | 19.7 h | 25.9 h | 41 min | 11 of 18 | 43 | 0 |
| slacker | 18 | 68.3 | 10.8 h | 15.7 h | 20.6 h | 33 min | 10 of 18 | 0 | 0 |
| daredevil | 18 | 42.0 | 6.3 h | 9.0 h | 11.8 h | 20 min | 12 of 18 | 30 | 511 (11) |

An 80-year life, lean-back / skipper: Brisk 12.6 h / 9.1 h, Standard 18.2 h /
13.0 h, Unhurried 23.8 h / 17.0 h, Demo 38 min / 27 min.
Readings: healthy habits add years; smoking and drinking cost a few (Tony:
"just a little"); the dare cooldown and lower odds mean a daredevil rolls
about 24 risky dares a life and dies of one in 11 of 18 lives. Only about half
of all lives ever hold a job: a sim job-market question, raised with Sim.

The run reads the preset list from the sim config, so SIM-05's Demo is a
column of its own (printed in minutes).

## Asks to other studios

- **Sim** (future SIM cards via the coordinator): `takeRisk(what, danger)`;
  `setLifestyle(double 0..1, 1 = healthiest)` (illness multiplier from `illnessMultiplier`);
  education effort multiplier and a career level 1-5 with wage multiplier,
  quit and fired; the player's unborn children and due days.
- **UI:** dawn card, chapter card, stance picker, beat card, dare confirm
  (shows `DareCheck::deathChance`), habits menu, Skip ahead and Live out the
  years buttons. Needs feed the existing `NeedsInput`.
- **Narrative:** beat decks per workplace and school, milestone scenes,
  chapter titles (placeholders in `chapters`), dare locations' names.
- **Audio:** loop-day stillness, Sign cues by `signIntensity`.
- **World art / Town:** Sign set dressing, dare locations.
- **Slice:** direct control and the Shoulder camera in the player controller.
  For the Demo preset (GPL-04, GPL-06): add `Demo` to `EIHLifePreset` (after
  Unhurried, so saved values keep their meaning) and `"Demo"` to
  `UIHSettings::PresetName`, so `SetLifePreset(Demo)` reaches
  `ih::realSecondsPerSimDay(cfg, "Demo")`; a demo-build switch (settings or
  `-ihpreset=Demo`) to start a run at Demo; keep `SetPaceScale`'s 0.1 floor
  (Gameplay passes 0.5). Nothing in Gameplay needs to change: brief cards follow
  the pace.
- **UI:** Demo is not offered on the new-run screen (SIM-05); `IhUIConverters`'
  preset list and the life-length picker should skip it, or show it only in the
  demo build. With `FIHSeasonSummary::bBrief`, show the season as a toast; with
  `FIHPacingView::bBriefCards`, milestone cards close themselves after
  `MilestoneSeconds`.

## Web prototype (GPL-02)

**[One played day](https://claude.ai/artifact/ToLxB45THff8bDZw6Nn4o5)**: one
season-day in the browser, using the shipped `Data/Gameplay/gameplay.json`
(needs, Autopilot, plan queue, stance and beat cards, dares, habits, the
pacing director with Skip ahead, a loop day, the season summary). Source in
`SourceArt/Gameplay/Prototype/`: edit `template.html`, then run `build.py`
to bake the current data into `index.html`. Beat cards there are samples
until Narrative writes the decks; Deadly dares roll in the page only.

## Unreal glue (GPL-03)

`Game/Source/ItsHistoryGameplay/` wraps Libs/Gameplay for Unreal. It holds no
rules of its own: every number comes from `gameplay.json`, every outcome goes
through the sim.

- `UIHGameplaySubsystem` (game instance subsystem, ticks while a life is lived)
  reads the sim through `UIHSimSubsystem`, runs needs, the action queue,
  Autopilot, school and work blocks, the season close and the pacing director.
- UI reads views (`GetMood`, `GetActivity`, `GetQueue`, `GetPacing`,
  `GetObligation`, `GetDares`, `GetHabits`, `GetLastSeason`) and listens to
  `OnStanceRequested`, `OnBeatRequested`, `OnSeasonEnded`, `OnActivityChanged`
  and `OnMoment`. UI owns every widget.
- The player controller (Slice) calls `QueueActivity`, `SetAutopilot`,
  `ChooseStance`, `AnswerBeat`, `TryDare`, `SetHabit`, `SetPlayerSpeed`,
  `ReturnToDirector`, `SkipAhead` and `LiveOutTheYears`.
- Config: `Content/ItsHistory/Core/Data/Gameplay/gameplay.json` when staged,
  else `Data/Gameplay/gameplay.json` next to the project.

### Sim hooks that are not merged yet

`ItsHistoryGameplay.Build.cs` reads the sim and Slice headers and defines a
flag per hook: 0 = missing, 1 = on `PlayerApi`, 2 = on `Simulation`. The module
compiles and runs with all of them missing.

| Flag | Hook | Without it |
|---|---|---|
| `IHG_SIM_EDUCATION_EFFORT` | SIM-12 `setEducationEffort(double)` | grade shown, sim education unchanged |
| `IHG_SIM_WORK_PERFORMANCE` | SIM-12 `setWorkPerformance(double)` | the gameplay ladder shows a title only |
| `IHG_SIM_LIFESTYLE` | SIM-11 `setLifestyle(double)` (the glue passes 0..1, 1 = healthiest) | health score shown, sim health unchanged |
| `IHG_SIM_UNBORN` | SIM-13 `unbornChildren()` | no loop-day marking for due dates |
| `IHG_SLICE_PACE_SCALE` | Slice `UIHSimSubsystem::SetPaceScale(float)` (the glue passes `1 / normalScale`) | Normal runs at the raw clock (lives ~half length) |
| `IHG_SLICE_SECONDS_PER_DAY`, `IHG_SLICE_PACE_READ` | Slice `GetSecondsPerSimDay()`, `GetPaceScale()` | the glue can't see the preset's pace: never brief cards (GPL-04) |
| `IHG_SLICE_VERB_PLACE` | Slice `FIHVerbOption::Place` | the sim records no place for a dare death |
| `IHG_SLICE_VERB_DANGER` | Slice `FIHVerbOption::Danger` (`float Danger` in IHTypes.h) | Reckless dares off; Deadly is the plain takeRisk |

Dares go through `DoVerb(TakeRisk)`. With `IHG_SIM_RISK_COOLDOWN == 1` and
`IHG_SLICE_VERB_DANGER`, the verb carries the dare's `danger` and the card shows
`riskDeathChance(danger)`; until then Reckless stays off and Deadly shows the
plain takeRisk's chance (danger `health.plainRiskDanger`).

### Registration (ask for Slice)

The module is not built until Slice registers it (Slice owns these files):
add `{ "Name": "ItsHistoryGameplay", "Type": "Runtime", "LoadingPhase": "Default" }`
to the `.uproject` `Modules`, and `"ItsHistoryGameplay"` to `ExtraModuleNames`
in `ItsHistory.Target.cs` and `ItsHistoryEditor.Target.cs`.

## Beat cards and milestone scenes (Narrative's beats.json)

Narrative owns `Data/Narrative/beats.json`; Gameplay reads it (`Libs/Gameplay` `Beats.h`).

- One beat card per school or work day, from the "School" deck (by stage) or the
  workplace's deck (by career level, `minLevel`/`maxLevel`). `pastLife` cards only
  from the second life on. Picked with the gameplay rng (person seed + played day).
  A card is not dealt again within `career.beatNoRepeatPlayedDays` (8) played days;
  when every fitting card is that recent, the one seen longest ago comes back.
- Unreal: `OnBeatRequested(Obligation, Beat)`, `GetBeat()`, `AnswerBeatChoice(i)`
  returns the result line. `AnswerBeat(float, FName)` stays for a beat with no card.
- Milestone scenes: `OnMoment(Id, Text)` carries Narrative's text, with `{first}`,
  `{other_first}` and `{child}` filled from the sim. Filters (`factMilestone`):
  child_born only when the player is a parent; loss only for family (parents,
  siblings, partner, children); omen_met only for a sign met (planting has no
  actors); the sim's "every sign of this life has come to pass" fact is
  `Fact.Omen.All` and shows all_omens_met instead; Friendship/Bond/Wedding name the other actor. `first_*` milestones show
  once a life.
- Chapter cards: `GetChapterTitle` / `GetChapterSubtitle` read beats.json first.
- Dares: Marrow Falls has no railway, so gameplay.json uses Narrative's labels
  (`church_lane_cart`, `truck_bend`, `bridge_girders`); `dareLabel` also applies any
  `labelOverride` at runtime.
- Staging: `Content/ItsHistory/Core/Data/Narrative/beats.json`, else
  `Data/Narrative/beats.json` next to the project.
