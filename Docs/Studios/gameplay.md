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
| `Libs/Gameplay/Tests/GameplayTests.cpp` | 33 tests; `./its_history_gameplay_tests [name-filter]` |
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
sim's `realSecondsPerSimDay` by `normalScale`. Numbers come from
`its_history_gameplay_proto` and move with the data.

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
for that life's actual length at the sim's presets):

| Style | Lives | Mean age at death | Brisk 12 h | Standard 18 h | Unhurried 24 h | Ever worked | Sim promotions | Dares rolled (deaths) |
|---|---|---|---|---|---|---|---|---|
| lean | 18 | 62.2 | 9.8 h | 14.2 h | 18.6 h | 8 of 18 | 30 | 0 |
| diligent | 18 | 82.9 | 13.6 h | 19.7 h | 25.9 h | 11 of 18 | 43 | 0 |
| slacker | 18 | 68.3 | 10.8 h | 15.7 h | 20.6 h | 10 of 18 | 0 | 0 |
| daredevil | 18 | 39.4 | 5.9 h | 8.4 h | 11.0 h | 11 of 18 | 22 | 439 (11) |

An 80-year lean-back life: Brisk 12.6 h, Standard 18.2 h, Unhurried 23.8 h.
Readings: healthy habits add years; smoking and drinking cost a few (Tony:
"just a little"); the dare cooldown and lower odds mean a daredevil rolls
about 24 risky dares a life and dies of one in 11 of 18 lives. Only about half
of all lives ever hold a job: a sim job-market question, raised with Sim.

The slice preset (SIM-05) will show up as another column once the sim adds it
to `pacing.presets`; the run reads the list from the sim config.

## Edge inputs (QA-LF-GPL, GPL-09)

QA's library sweep of 16 Dec 2026 found hangs and NaN leaks; all fixed, each
with a test (`fuzz*` in `GameplayTests.cpp`, `gameplay_simrun_rejects_*` in ctest):

- `validate()` range-checks every hour and time field: `clock.dawnHour`,
  `bedtimeHour` and `wakeHour` per stage, school and work hours (clock hours,
  0..24), activity hours (0, 24], moodlet hours > 0, `calmHoursForSkip`, card
  seconds, `signs.markDaysBefore`, milestone ages (>= 0, finite). NaN fails
  every check, including the pacing multipliers and `normalScale`.
- The clock wraps hours with `std::fmod` (exact on every C runtime) instead of a
  loop, so a huge hour can't hang it; NaN and inf read as hour 0.
- `Needs::tick` ignores zero, negative and NaN hours and caps a tick at
  `Needs::kMaxTickHours` (100000; inf counts as that). A tick of 1000 hours or
  more stops stepping once nothing can change and counts the rest at the
  current mood band; shorter ticks run exactly as before.
- Clamps in Needs and Career are NaN-safe (`Needs::set` ignores a NaN).
  `checkDare` shows a death chance in 0..1 (a NaN shows as 1 and is refused).
  `pickSkip` never picks a NaN or infinite target.
- `its_history_gameplay_simrun` takes `--seeds N` or `A-B` (whole numbers, A <= B,
  at most 100000 seeds) and `--lives 1..1000`; anything else exits 2. The
  prototype's `--seed` is checked the same way.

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

## Web prototype (GPL-02)

**[One played day](https://claude.ai/artifact/ToLxB45THff8bDZw6Nn4o5)**: one
season-day in the browser, using the shipped `Data/Gameplay/gameplay.json`
(needs, Autopilot, plan queue, stance and beat cards, dares, habits, the
pacing director with Skip ahead, a loop day, the season summary). Source in
`SourceArt/Gameplay/Prototype/`: edit `template.html`, then run `build.py`
to bake the current data into `index.html`. Beat cards there are samples
until Narrative writes the decks; Deadly dares roll in the page only.

## Keep to yourself (SIM-22, the Unmarked achievement)

A way of living in the habits panel, from 13: habit `keep_to_self`. It is free
and persists until switched off. The glue switches the sim's
`keepToYourself(bool)` on the toggle and checks it again at every season close.
While it is on, nobody outside the household starts anything with you, the
town's familiarity with you fades, and social life events pick you less. What it
costs is on Gameplay's side: Social drains 1.5x (`socialDrain`), every season
closes with a Lonely moodlet (-0.1 for 24 played hours, `seasonMoodlet`), and
Autopilot never seeks company away from home (`avoidCompany`: chat, a night
out, eating at the diner; playing on your own still happens). Family dinner
still happens. The player's own social verbs still work and don't switch it
off. No direct health or performance effect, but the lower mood shows in both
through the mood modifier and hard living. Gameplay state isn't saved yet, so
after loading a save the next season close re-syncs the sim flag from the
habits panel, like the other levers.

## Unreal glue (GPL-03)

`Game/Source/ItsHistoryGameplay/` wraps Libs/Gameplay for Unreal. It holds no
rules of its own: every number comes from `gameplay.json`, every outcome goes
through the sim.

- `UIHGameplaySubsystem` (game instance subsystem, ticks while a life is lived)
  reads the sim through `UIHSimSubsystem`, runs needs, the action queue,
  Autopilot, school and work blocks, the season close and the pacing director.
- UI reads views (`GetMood`, `GetActivity`, `GetQueue`, `GetPacing`,
  `GetObligation`, `GetDares`, `GetHabits`, `GetLastSeason`) and listens to
  `OnStanceRequested`, `OnBeatRequested`, `OnSeasonEnded`, `OnActivityChanged`,
  `OnMoment` and `OnMomentWith` (below). UI owns every widget.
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
| `IHG_SIM_KEEP_TO_SELF` | SIM-22 `keepToYourself(bool)` / `keepsToSelf()` | the habit costs Social and Autopilot avoids company, but the town still seeks you out |
| `IHG_SLICE_PACE_SCALE` | Slice `UIHSimSubsystem::SetPaceScale(float)` | Normal runs at the raw clock (lives ~half length) |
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
- `OnMomentWith(FName Id, FText Label, int32 OtherPersonId)` (GPL-09, asked by
  Cinematics) fires right after `OnMoment`, for every moment, with the same Id and
  Label. `OtherPersonId` is the sim person id (`ih::PersonId`) of the other person in
  the moment, or -1:

  | Moment | OtherPersonId |
  |---|---|
  | `first_friend`, `first_love`, `wedding` (Fact Friendship, Bond, Wedding) | the other actor, the one `{other_first}` names |
  | `child_born` | the newborn, the one `{child}` names |
  | `loss` | the family member who died |
  | everything else: age milestones, `first_job`, `promoted`, `graduated`, `omen_met`, `all_omens_met`, `loop_day`, `dare`, `deathbed` | -1 |

  It comes from `FactMilestone::with` in `Libs/Gameplay` (`Beats.h`). `OnMoment` is
  unchanged; bind either one.
- Chapter cards: `GetChapterTitle` / `GetChapterSubtitle` read beats.json first.
- Dares: Marrow Falls has no railway, so gameplay.json uses Narrative's labels
  (`church_lane_cart`, `truck_bend`, `bridge_girders`); `dareLabel` also applies any
  `labelOverride` at runtime.
- Staging: `Content/ItsHistory/Core/Data/Narrative/beats.json`, else
  `Data/Narrative/beats.json` next to the project.
