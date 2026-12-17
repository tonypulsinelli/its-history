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
24-hour day can't be one sim day. **Every day you play is a year you live**
(Tony, 17 Dec, GPL-14; it was one season before): one visual day/night cycle
covers 364 sim days (`clock.simDaysPerPlayedDay`; Slice's `UIHSettings::VisualDaySimDays` must match),
about 80 played days in a full life, and the four seasons pass inside the day
(spring at dawn, winter late in the evening; `SeasonClock` keeps seasons on the
sim year). **A played day lasts 15 to 20 real minutes at Normal** (Tony: "one day
in the game should last 15-20 minutes of real life time"). Routines are
scheduled in clock-face hours; their results (grades, promotions, health) count
for the year. Births, deaths, omens and loops keep their exact sim days.

Per-played-day numbers were rescaled for a year (GPL-14): habit health x4
(exercise +8, eat well +4, smoking and heavy drinking -4 down to their -15 floor,
which a year's harm now stops at exactly and holds there, while a score already below the floor still recovers up to it; harmful habits are applied after the healthy ones and hard living, in config order, so the order they were taken up never matters; overwork -8), hard living -8 and
recovery 2 a played day, 2 dares a played day (the sim's per-dare risk cooldown
still holds), and a quiet-day card on every played day without school or work
(`pacing.quiet.afterPlayedDays` 1). Career rules (promote after 2 good, demote
after 2 poor, fired after 3 poor at the floor) now count years. The dare cooldown on the
UI stays in seasons of the sim year (91 days), not played days. The glue logs a
warning if `UIHSettings::VisualDaySimDays` differs from `clock.simDaysPerPlayedDay`.

## What's here

| Path | What it is |
|---|---|
| `Libs/Gameplay/Public/ItsHistoryGameplay/` | `SeasonClock.h` (played hour <-> sim day), `Needs.h` (six needs, moodlets, mood bands), `Actions.h` (action queue, Autopilot, obligations), `Career.h` (stances, season performance, grades, job ladder), `Health.h` (dares, habits, health score), `Pacing.h` (pacing director, Skip ahead, milestones, loop days, life-length estimate), `Omens.h` (omen progress, Sign intensity and bands), `SimSigns.h` (header-only: reads this life's Signs out of a running sim; only the UE glue and the sim run include it), `SimJobs.h` (header-only, same rule: where an unemployed player could ask the sim for work, GPL-12), `Rng.h` (stateless rolls), `Config.h` (every tunable) |
| `Libs/Gameplay/Tests/GameplayTests.cpp` | 42 tests; `./its_history_gameplay_tests [name-filter]` |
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

## Life length and the Normal day (`pacing.normalDay`, GPL-14)

Since GPL-14 the length of a **played day at Normal** sets the clock:
`pacing.normalDay` gives `minMinutes` (**15**) at `fromHours` (**12**, Brisk) up
to `maxMinutes` (**20**) at `toHours` (**24**, Unhurried), straight-line between
and clamped outside. `ihg::paceFor(pacing, realSecondsPerSimDay,
simDaysPerPlayedDay)` turns that into the `normalScale` in effect, so
`pacing.normalScale` in gameplay.json is only used when the played day's
length is unknown or `normalDay.minMinutes` is 0. `ihg::normalDayMinutes` reads
it back.

The pacing director runs sleep, school and work at Ultra and infancy at Fast, so
a played day you lean back through is shorter than a Normal day, and a whole
life shorter than 80 Normal days:

| Preset | Normal day | Lean-back life | Takes every Skip |
|---|---|---|---|
| Brisk 12 h | 15.0 min | about 9.8 h | about 6.9 h |
| Standard 18 h | 17.5 min | about 11.4 h | about 8.0 h |
| Unhurried 24 h | 20.0 min | about 12.9 h | about 9.1 h |

A free adult day lean-back is about 12 real minutes at Standard; one played hour
at Normal is 43.75 real seconds, so the HUD clock's minutes tick about every
0.7 s. Before GPL-14 (one season a day, normalScale 2.0) a Normal day was
6.75 minutes and lives ran 12.6 / 18.2 / 23.8 h. Lives that play every hour at
Normal run 80 x the Normal day (20 / 23.3 / 26.7 h). The UE glue multiplies the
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
| Brisk 12 h | 12.6 h / 9.1 h | 12.6 h / 9.1 h (GPL-14: 9.8 h / 6.9 h) |
| Standard 18 h | 18.2 h / 13.0 h | 18.2 h / 13.0 h (GPL-14: 11.4 h / 8.0 h) |
| Unhurried 24 h | 23.8 h / 17.0 h | 23.8 h / 17.0 h (GPL-14: 12.9 h / 9.1 h) |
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
cooldown allows). An unemployed adult of working age asks the sim for work
(`applyForJob`, GPL-12 below): every season for lean, diligent and daredevil,
in about one season in ten for the slacker. `--check` (ctest `gameplay_simrun`) plays each seed twice and
needs the same State hash; it also reads every lever back from the sim's Person
(it must keep what it was given), needs school seasons for every style, a job
in some life for every style but the slacker (FAIL, since GPL-12; it was a
NOTE), at least one sim promotion for lean and diligent workers, and a place
on every dare death.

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

An 80-year life, lean-back / skipper (GPL-14): Brisk 9.8 h / 6.9 h, Standard 11.4 h /
8.0 h, Unhurried 12.9 h / 9.1 h, Demo 38 min / 27 min. (The table above is from
before GPL-14, one season a day.)
Readings: healthy habits add years; smoking and drinking cost a few (Tony:
"just a little"); the dare cooldown and lower odds mean a daredevil rolls
about 24 risky dares a life and dies of one in 11 of 18 lives. Only about half
of all lives ever held a job (the "Ever worked" column, before SIM-23); since
SIM-23 and GPL-12 every life that reaches adulthood works (see below).

The run reads the preset list from the sim config, so SIM-05's Demo is a
column of its own (printed in minutes). `--pacing-report` times every player
beat (see Pacing between beats below).

### Looking for work (GPL-12)

SIM-23 gave the player `PlayerApi::applyForJob(BuildingId)` and the first look
at the yearly job market. Gameplay now asks for work as a player would:

- **Who:** alive, `population.adultAge` (18) up to `retireAge` (65), no job, not
  barred after quitting or a firing, and not of school age while the school is
  open (`ihg::simJobSeeker`).
- **Where:** `ihg::simJobOpenings` lists every open workplace the sim would
  consider (schooled enough, `minEducation`), in `World::buildings` order, with
  its free slots and its weakest staying worker's performance (the sim's
  `performanceOf`, mirrored). `ihg::pickOpening` (pure, `Career.h`, test
  `jobHunt`) takes a free place with the best wage, else (`jobHunt.outdoWeakest`)
  a full place whose weakest worker the player outperforms, best wage first.
  Ties go to the earlier building. No random draws.
- **When:** once a season, in `jobHunt.<style>Chance` of seasons
  (`ihg::applyThisSeason`: `roll01(person seed, season, salt("job_hunt"))`):
  lean, diligent and daredevil 1, slacker 0.1. In Unreal only with Autopilot on,
  `jobHunt.autopilotChance` (1).

Seeds 1-6, 3 lives each, lives that ever worked of lives that reached 18
(before SIM-23 the table above counts all lives):

| Style | Before SIM-23 (all lives) | SIM-23 job market only | GPL-12 (applies) | First job, market only -> GPL-12 |
|---|---|---|---|---|
| lean | 8 of 18 | 18/18 | 18/18 (18 of 18 asks hired) | 19.4 -> 18.0 |
| diligent | 11 of 18 | 18/18 | 18/18 (18/18) | 19.3 -> 18.1 |
| slacker | 10 of 18 | 18/18 | 18/18 (17/17) | 19.1 -> 18.8 |
| daredevil | 12 of 18 | 16/17 | 15/15 (15/15) | 19.5 -> 18.0 |

The sim's yearly market already seats the player first, so asking mostly
saves the wait for it (up to a year) and catches a life that ends before its
first market. Asking changes State hashes (the sim hires), so they moved with
GPL-12. The run prints a "Looking for work" line per style after the summary;
`--config` with every `jobHunt` chance at 0 gives the "market only" column.

In Unreal (`IHG_SIM_APPLY_JOB`), the season close asks once, with Autopilot on,
at `simPickWorkplace`'s place, and logs `IHG autopilot: hired at <place>` on a
hire. Nothing new fires for UI: the next `RefreshLife` sees the workplace and
fires `first_job` as before.

## Economy (GPL-07)

Ops and Build reported that lots look too dear next to kits (an 8x12 lot 1,920,
a 2-room kit about 180). Ops' target: in seeded runs a mid-career adult can
afford an extension (a room or two) after a few seasons to a couple of years of
ordinary saving (read here as 0.5-2 years), and a lot plus a starter house
takes about 5-15 years.

**How it is measured.** `its_history_gameplay_simrun --economy` (ctest
`gameplay_simrun_economy`) prices four things with Build's own library and CSVs
(`ihb::lotPrice`, `houseKit` + `priceKit`, `checkAction`; the CMake links
`Libs/Build` read-only), permit fee included:

- 1-room extension: one `room` beside the town's 2x2 one-storey house on an 8x12 lot;
- 2-room kit: `houseKit(empty 8x12 lot, 2 rooms, 1 storey)`;
- 8x12 lot: `lotPrice`;
- lot + starter house: the lot plus a 4-room one-storey kit (the town's 2x2 footprint).

At the first season start at or past 25, 35, 45 and 55 it reads the player
household's wealth, the player's take-home wage (the sim's `wageOf` formula
after `taxRate`), the household's weekly net (every member's take-home less
`livingCostPerMemberPerWeek` x members) and the wealth change over the past
year, then prints weeks of the player's wage and years of household saving per
item. "Mid-career" = ages 35 and 45 with a job and a positive household net.
The agent never spends, so State hashes are unchanged by `--economy`.
`--build-data DIR` reads other copies of `catalog.csv` and `rules.csv`;
`--sim-config F` applies a sim config JSON like the runner's `--config`.

**Finding.** Lots aren't too dear for the sim's wages. Everything is too cheap.
A mid-career household saves about 20-30 a week: two earners, a career level
or two, and living costs of only 2.2 a member. A room is a few weeks' wage,
and a lot plus a house is little more than a year of saving. Wealth piles up
with nothing to spend it on: the median lean household has about 21,000 at 35
and 37,000 at 55. Lots look dear only next to kits: a lot costs about 11 times
a 2-room kit.

**Smaller change: Build's prices.** Changing the sim can't meet both targets.
It scales all four items by the same factor, so their ratios stay fixed: the
lot plus a house costs 29 times a 1-room extension. Over 0.5-2 years for the
extension and 5-15 for the lot plus house, that leaves a window of about 2%
(extension 0.50-0.51 years). It would also hit every NPC household. A trial with
`livingCostPerMemberPerWeek` 2.2 -> 7.4 (`--sim-config`, seeds 1-6, lean) left
the median player household at 0 wealth at 25 and 35. 27 of its readings had
wealth 0 (4 before). The households that still saved went on saving fast
(extension 0.07 years, lot + house 1.97). It also changed every State hash. Build's prices only
touch build mode. Scaling every catalog price and the permit fee by 15 keeps the
catalog's internal balance. Setting the lot price per cell to 90 brings the lot
down to about 3 times a 2-room kit and 2 times a starter house.

Before and after, seeds 1-6, 3 lives each, median years of household saving at
mid-career [p25-p75]:

| | 1-room extension | 2-room kit | 8x12 lot | lot + starter house |
|---|---|---|---|---|
| Price before | 75 | 179 | 1,920 | 2,207 |
| Price after | 1,125 | 2,682 | 8,640 | 12,942 |
| Lean (14 samples), before | 0.04 [0.03-0.05] | 0.11 [0.08-0.11] | 1.13 [0.89-1.20] | 1.30 [1.03-1.38] |
| Lean (14 samples), after | **0.66** [0.52-0.71] | **1.58** [1.25-1.68] | 5.10 [4.02-5.42] | **7.64** [6.02-8.12] |
| All four styles (57 samples), before | 0.05 [0.04-0.09] | 0.12 [0.10-0.21] | 1.24 [1.04-2.26] | 1.42 [1.19-2.59] |
| All four styles (57 samples), after | **0.73** [0.61-1.32] | **1.73** [1.45-3.15] | 5.57 [4.66-10.16] | **8.35** [6.98-15.21] |
| Target | 0.5-2 | 0.5-2 | | 5-15 |

Lean, medians by age (wealth; weekly take-home and household net; weeks of the
player's take-home wage, before -> after):

| Age | Lives | Wealth | Take-home /wk | Household net /wk | 1-room ext | 2-room kit | 8x12 lot | lot + house |
|---|---|---|---|---|---|---|---|---|
| 25 | 14 | 9,286 | 0.0 | 15.9 | 5 -> 72 | 11 -> 172 | 123 -> 553 | 141 -> 828 |
| 35 | 14 | 21,482 | 6.5 | 23.9 | 4 -> 57 | 9 -> 135 | 97 -> 435 | 111 -> 651 |
| 45 | 13 | 25,247 | 15.0 | 30.7 | 3 -> 51 | 8 -> 121 | 86 -> 389 | 99 -> 582 |
| 55 | 12 | 37,416 | 9.9 | 30.6 | 3 -> 52 | 8 -> 123 | 88 -> 397 | 101 -> 595 |

(Take-home medians count players without a job as 0. Only about half of lives
ever hold a job, see GPL-02. Weeks of wage use only lives with a job.)

Per seed (lean, after), the medians spread: extension 0.48-1.01 years and lot +
house 5.6-11.6 years over seeds 1 and 3-6. Seed 2 has a single mid-career
sample, a low earner (2.05 and 23.6). The pooled medians meet both targets, for
lean alone and for all four styles.

To reproduce: `its_history_gameplay_simrun --seeds 1-6 --lives 3 --style lean
--economy`, then the same with `--build-data DIR`, where DIR holds the edited
copies below.

**Proposed edits (for Build; Sim: none).**

- `Data/Build/rules.csv`: `permit_fee` 15 -> 225; `lot_price_per_cell` 20 -> 90.
- `Libs/Build/Public/ItsHistoryBuild/Catalog.h` (`Rules` defaults must match
  rules.csv): `permitFee` 15 -> 225; `lotPricePerCell` 20 -> 90, and its comment
  "about a third of a room" becomes "about a tenth of a room".
- `Data/Build/catalog.csv`, column `cost`, every row x15:
  `room` 60 -> 900, `room_upper` 80 -> 1200, `basement` 90 -> 1350, `wall` 4 -> 60, `door` 6 -> 90,
  `window` 8 -> 120, `stairs` 25 -> 375, `roof_gable` 40 -> 600, `roof_hip` 45 -> 675, `roof_flat` 30 -> 450,
  `porch` 30 -> 450, `deck` 25 -> 375, `pool_small` 270 -> 4050, `pool_large` 540 -> 8100, `path` 6 -> 90,
  `driveway` 14 -> 210, `patio` 10 -> 150, `fence_picket` 3 -> 45, `fence_iron` 7 -> 105, `hedge` 2 -> 30,
  `garden_wall` 7 -> 105, `garden_bed` 4 -> 60, `tree` 10 -> 150, `treehouse` 35 -> 525, `initials_step` 5 -> 75,
  `height_chart` 1 -> 15, `paint` 3 -> 45, `wallpaper` 4 -> 60, `floor_wood` 6 -> 90, `bed_single` 12 -> 180,
  `bed_double` 20 -> 300, `sofa` 18 -> 270, `armchair` 8 -> 120, `table_dining` 14 -> 210, `desk` 10 -> 150,
  `bookcase` 9 -> 135, `tv_crt` 22 -> 330, `record_player` 15 -> 225, `poster` 2 -> 30, `fridge` 25 -> 375,
  `stove` 20 -> 300, `grandfather_clock` 40 -> 600, `piano` 60 -> 900, `bench_garden` 8 -> 120, `grill` 10 -> 150,
  `swing_set` 18 -> 270, `mailbox` 4 -> 60.
  The targets only need the build pieces (rooms, door, window, roof, permit). Build may keep furniture
  cheaper if it wants; scaling every row keeps the catalog's balance.
- Build's tests that hard-code today's prices: `Libs/Build/Tests/BuildTests.cpp`
  lines 200 and 680 (`v.cost == 60` -> 900) and 775 (the "a third of a room per
  cell" check; with 90 a cell is a tenth of a room). Build's own run will find others.

**Notes for Sim and Build (not part of the proposal).** Wealth has no real sink:
it reaches tens of thousands by middle age. So Build's `renovate_min_wealth` (300,
"well-off") counts nearly every household as well-off. Sim's `newHouseCost` 900
and `rebuildHouseCost` 450 sit below the new player starter house (4,302).
These are worth a look when Sim next tunes the economy.

### Buy mode prices (GPL-07 with Build's BLD-12, 17 Dec)

This pass re-measured savings on main plus GPL-12, where every adult life works. Seeds 1-6, 3 lives,
all styles, mid-career, 105 samples. Build prices still meet both targets: a 1-room extension takes
0.70 years of saving [0.51-1.06], and a lot plus a starter house takes 8.05 years [5.89-12.19]. The
median mid-career take-home wage is W = 24.1 a week.

Buy prices (Build's `Data/Build/catalog.csv`, `cost`) follow tiers agreed with Build, in weeks of W:

| Tier | Weeks of W | Examples |
|---|---|---|
| Everyday | 0.5-1.5 | poster, mailbox, plant, lamp |
| Household | 2-4 | single bed, desk, bookcase, grill |
| Big-ticket | 5-10 | sofa, double bed, fridge, TV |
| Heirloom | 25-50 | grandfather clock, piano, jukebox |

Build is re-pricing the old furniture from x15, in its own PR after #249; until that lands, main's catalog still has the x15 prices. A fridge goes from 375 to 120, which is 5 W
instead of 16. A furnished bedroom (double bed, bookcase, desk, armchair) goes from 705 to 290,
against 900 for the room itself.

`simrun --economy` now prints each furniture piece in W, with its tier. With `--check`, it fails if
any of these is missed:
- a savings target;
- a piece priced outside 0.25-60 W;
- a furnished bedroom that costs more than its room.

Still open:
- **No wealth sink.** The median player household holds 44k at 55. That's a question for Sim's
  living costs or upkeep.
- **Build's `renovate_min_wealth` (4,500).** It sits below the median player household's wealth from
  age 25 (about 10k). Player households are the only wealth data this pass has.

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
  For the Demo preset (GPL-04, GPL-06): add `Demo` to `EIHLifePreset` (after
  Unhurried, so saved values keep their meaning) and `"Demo"` to
  `UIHSettings::PresetName`, so `SetLifePreset(Demo)` reaches
  `ih::realSecondsPerSimDay(cfg, "Demo")`; a demo-build switch (settings or
  `-ihpreset=Demo`) to start a run at Demo; keep `SetPaceScale`'s 0.1 floor
  (Gameplay passes 0.5). Nothing in Gameplay needs to change: brief cards follow
  the pace.
- **Sim (GPL-10):** (1) Give the "every sign of this life has come to pass"
  fact a kind or flag (a new `FactKind`, or a flag on `ih::Fact`), so
  Gameplay and LOC stop matching `kAllOmensMetFactText`. (2) Give
  `ih::WorkplaceDef` a stable `id` (e.g. `"lumber_mill"`), kept in saves, so
  gameplay.json ladders and Narrative's beat decks can key by id, not by the
  English display name.
- **Narrative (QA-05, GPL-13):** a "Retired" deck (20 cards) and a "Home" deck
  (15 cards); see Pacing between beats.
- **Narrative (GPL-10):** a `name` per chapter in beats.json `chapters[]`
  ("Small Hands"), so the title isn't parsed out of "Chapter 2: Small Hands";
  and the Sign hint lines (see Signs, Asks).
- **Slice (GPL-10):** the M1 tour can call `ih.gpl.autopilot 1` and
  `ih.gpl.nextmilestone` (or `SetAutopilotForced`, `SkipToNextMilestone`).
  The skip only asks `SetSpeed(Ultra)`; if the tour sets a speed itself, that
  cancels the skip, as a player's speed would.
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
  `GetObligation`, `GetDares`, `GetHabits`, `GetLastSeason`, `GetSigns`) and listens to
  `OnStanceRequested`, `OnBeatRequested`, `OnSeasonEnded`, `OnActivityChanged`,
  `OnMoment`, `OnMomentWith` (below) and `OnSignsChanged`. UI owns every widget.
- The player controller (Slice) calls `QueueActivity`, `SetAutopilot`,
  `ChooseStance`, `AnswerBeat`, `TryDare`, `SetHabit`, `SetPlayerSpeed`,
  `ReturnToDirector`, `SkipAhead` and `LiveOutTheYears`.
- Config: `Content/ItsHistory/Core/Data/Gameplay/gameplay.json` when staged,
  else `Data/Gameplay/gameplay.json` next to the project.

### Demo hooks for the M1 tour (GPL-06, GPL-10)

Slice drives the demo tour; Gameplay gives it two switches, as console commands
(`Private/IHGameplayConsole.cpp`) and as BlueprintCallable functions:

| Console | Blueprint | What it does |
|---|---|---|
| `ih.gpl.autopilot 0\|1` (no argument: logs the state) | `SetAutopilotForced(bool)` | Autopilot on or off now. On, an idle character picks at once. A later `SetAutopilot` from the UI still wins. |
| `ih.gpl.nextmilestone` | `SkipToNextMilestone()` (returns false outside a living life) | Runs at Ultra until the next milestone moment fires (an age milestone, or an event one such as a wedding if it comes first). That moment then holds the clock as usual (brief cards end it after `MilestoneSeconds`), and after `EndMoment` the director paces again. |

The skip goes through the same speed request as Skip ahead
(`UIHSimSubsystem::SetSpeed(Ultra)`); Gameplay never steps the sim, Slice's
subsystem runs the clock. While it runs, stance pickers and beat cards are
skipped (last stance kept), a loop day doesn't slow it, and
`FIHPacingView::bSkipping` and `bSkippingToMilestone` are true (`SkipTo` is
"The next milestone"). The player picking a speed, any outside `SetSpeed`, or
the life ending cancels it. `IsSkippingToMilestone()` reads the state.

### One life chapter for the smoke run (GPL-06)

`ih.gpl.chapter` (`Private/IHGameplayChapter.cpp`) plays one chapter of a life on
Wren Street through the same calls the UI makes:

1. **School.** It runs `AdvanceToAge 8`, then Ultra until a season closes with Obligation School.
2. **Work.** It runs `AdvanceToAge 22`, then Ultra until a season closes with Obligation Work.
   Autopilot is forced on, so it looks for work.
3. **Dare.** It takes the first available Thrill dare (no death roll), or any other available
   dare, through `TryDare`.

Cards on the way are answered the way a player would answer them:

- A stance picker gets Head down.
- A beat card gets its first choice.
- Anything else gets Continue.

Each step logs `IH_GPL_CHAPTER <step> pass ...` or `... FAIL reason=...`, and the run ends with
`IH_GPL_CHAPTER done pass=1|0 seconds=N`. A step fails after 240 real seconds or 12 seasons.
`ih.gpl.chapter stop` ends the run early.

To check a log, run
`python SourceArt/Gameplay/Smoke/check_chapter.py <log>`. It exits with 0 only if school, work and
the dare all passed.

Slice is asked to run the command from the `-ihsmoke` script after the new game loads; that call isn't in the repo yet. It needs a Development
build, because Shipping has no console commands.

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
| `IHG_SIM_APPLY_JOB` | SIM-23 `bool applyForJob(BuildingId` (on `PlayerApi`, so 1) | Autopilot doesn't look for work; the player waits for the sim's yearly job market |
| `IHG_SIM_KEEP_TO_SELF` | SIM-22 `keepToYourself(bool)` / `keepsToSelf()` | the habit costs Social and Autopilot avoids company, but the town still seeks you out |
| `IHG_SLICE_PACE_SCALE` | Slice `UIHSimSubsystem::SetPaceScale(float)` (the glue passes `1 / normalScale`) | Normal runs at the raw clock (lives ~half length) |
| `IHG_SLICE_SECONDS_PER_DAY`, `IHG_SLICE_PACE_READ` | Slice `GetSecondsPerSimDay()`, `GetPaceScale()` | the glue can't see the preset's pace: never brief cards (GPL-04) |
| `IHG_SLICE_VERB_PLACE` | Slice `FIHVerbOption::Place` | the sim records no place for a dare death |
| `IHG_SIM_OMEN_READ` | SIM-26 (PR #188): `bool readInAlmanac` on `ih::OmenState` (Model.h) | read state comes from the Almanac record's facts the player's self knows (see Signs) |
| `IHG_SIM_PAST_HOME` | SIM-26 (PR #188): public `bool livesInPastHome(const World&, SoulId)` in Simulation.h | `SimSigns.h` keeps its copy of Fate.cpp's rule. Without the define (the sim run) `SimSigns.h` finds the sim's function by argument-dependent lookup when Simulation.h declares it, and its template copy otherwise |
| `IHG_NPC_WHO_IS_HERE` | NPC-13: `void GetPeopleAt(int32 BuildingId, TArray<int32>& Out)` in `ItsHistoryNPC/Public/IHNpcLife.h` (adds the `ItsHistoryNPC` dependency) | Autopilot's `familyHome` and `companyNearby` are clock windows only. With it, `familyHome` also needs a household member placed at home, and at home `companyNearby` needs someone there (QA-27) |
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

## Pacing between beats (QA-05, GPL-13)

QA-05 asked for no long quiet stretches. The sim cut the gaps between life
events (about 4.5 years median); this pass looks at what Gameplay itself puts in
front of the player at the Standard preset (18 h per 80-year life, normalScale 2;
GPL-14 numbers at the end of this section).

**Measure.** `its_history_gameplay_simrun --pacing-report` loads Narrative's data
the way the game does and lays each life's **player beats** on a real-time line:
milestones (age, sim facts through `factMilestone`, first job, the last day),
chapter cards, the stance picker and beat card of a school or work day,
quiet-season cards, a Sign reaching a higher band, a dare and its cooldown ending.
Each played day takes the time `ihg::dayPace` gives it (infancy at Fast, sleep and
the school or work block at Ultra, free hours at Normal; a Skipper column takes
Ultra for 40% of free hours) plus its cards (dawn 2 s, beat 15 s, milestone 20 s).
The sim's own life events are printed as a separate "+ events" column: the game
doesn't show them yet (INTEGRATION.md), so they don't count.

Seeds 1-10, 3 lives each (30 lives per style), real minutes at Standard:

| Style | Beats per real hour | Longest quiet stretch, median life | Worst life | Play time in stretches over 20 min |
|---|---|---|---|---|
| lean, before | 25.7 | 173.8 | 568.4 (9.5 h) | 31.6% |
| lean, after | 26.8 | **17.4** | **18.6** | 0% |
| diligent, before / after | 23.8 / 25.1 | 213.8 / 17.9 | 393.8 / 18.6 | 37.1% / 0% |
| slacker, before / after | 19.2 / 20.5 | 139.8 / 17.5 | 376.2 / 18.6 | 40.5% / 0% |
| daredevil, before / after | 40.4 / 40.5 | 19.9 / 16.2 | 60.2 / 18.6 | 4.4% / 0% |

Seeds 11-20 (not tuned on) after: every style's worst life 18.6 min. The
worst stretches left are infancy (age 2 to the Child chapter at 4), the
3-day quiet rule itself, and a few between-jobs spells.

**Causes, before.** Retirement (65 on: no school or work, so no stance picker or
beat card; only family deaths and Signs; 25 of 30 lean lives had their longest
stretch there, up to 9.5 h); adults waiting for a first job or between jobs (up
to 56 min); infancy between first steps (1.2) and the Child chapter (4), 26 min.
School and work days already had a beat every played day (about 3 min apart);
the deck's no-repeat window never ran dry (it falls back to the oldest card).

**Rules** (`pacing.quiet` in gameplay.json, `dealQuietBeat` in `Beats.h`):
- A played day **without school or work** deals a beat card at `atHour` (16:00)
  once `afterPlayedDays` (**3**) played days have passed since the last beat.
  Never before `minAge` (**5**): infancy keeps its milestones only.
- Deck, the first that has a card that fits: `homeDeck` ("Home", before the Elder
  stage) or `elderDeck` ("Retired"), once Narrative writes them; else the deck of
  this life's last school or work day at its last level ("back at the old place",
  `lastDeckFallback`); else, for an adult or elder, **odd jobs**: one of
  `oddJobDecks` (Farm, Corner Store, Diner, Auto Shop, Lumber Mill) at level
  `oddJobLevel` (1), picked with `roll01(seed, playedDay, "quiet.oddjob")`. The
  usual no-repeat window applies. Brief cards (Demo) skip it, like the beat card.
- Infancy: **first steps at 1, first word at 2** (were 1 and 1.2), so birth, 1, 2
  and the Child chapter at 4 are each at most about 18 minutes apart (infancy runs
  at Fast). Narrative's first-word scene ("It's 'no'") suits a two-year-old.
  No new milestone id, so Narrative's validator and Cinematics' recipes don't move.
- `targetMinutes` (**20**): `--pacing-report --check` fails if any lean life's
  longest quiet stretch is over it (ctest `gameplay_simrun_pacing`, seeds 1-2).

In Unreal, `UIHGameplaySubsystem` keeps the played day of the last beat (any
moment it opens, a Signs change, a stage change for the chapter card) and deals
the quiet card through `OnBeatRequested` with an empty obligation
(`GetObligation()` is None, `Beat.Deck` names the deck); answers go through
`AnswerBeatChoice` as usual. The choice's performance is unused (there is no
season to score); its moodlet applies.

**Ask for Narrative** (the fallbacks are stand-ins; work cards read oddly to a
retiree): in beats.json, (1) a **"Retired"** deck, 20 cards for 65 and over
(a long-lived retiree gets 30-45 quiet cards: garden, grandchildren, the
bench at the Co-op, old colleagues, the clinic waiting room, the town changing);
(2) a **"Home"** deck, 15 cards for adults with no job (waiting for a first job,
between jobs: the want ads, odd chores, family at the table, a day with nothing
to do), no level bounds. Both need 9+ cards per band, like the other decks, for
the 8-day no-repeat rule. Same shape as the work decks (2-3 choices, a moodlet or none,
performance 0). Nothing in Gameplay's code changes when they land: the own deck
wins (the shipped-beats test already accepts the two deck names); Narrative's
`validate.py` needs to accept `pacing.quiet.homeDeck` and `elderDeck` as deck names
next to the ladders.

**After GPL-14 (a day is a year, Standard Normal day 17.5 min).** Same report,
seeds 1-10, 3 lives each, real minutes: every school or work day is a beat, and
a played day without one gets a quiet card (`afterPlayedDays` 1).

| Style | Beats per real hour | Longest quiet stretch, median life | Worst life | Play time in stretches over 20 min |
|---|---|---|---|---|
| lean | 14.2 | 12.5 | 19.6 | 0% |
| diligent | 13.2 | 19.5 | 19.9 | 0% |
| slacker | 11.1 | 17.7 | 20.3 | 0.1% |
| daredevil | 17.8 | 12.1 | 19.9 | 0% |

The longest stretches are now infancy (birth to the Child chapter, at Fast) and
an elder's quiet day (a whole played day between 16:00 cards). The 8-day
no-repeat window for beat cards is now 8 years.

## Localization (GPL-10)

What Gameplay changed for the LOC studio's asks, and what waits on others:

- **School and work labels.** `FIHActivityView::Label` during school is
  `NSLOCTEXT("ItsHistoryGameplay", "AtSchool", "At school")`. At work it is
  `FText::Format` with named args `{Workplace}` (the sim's workplace name) and
  `{JobTitle}` (the ladder title): key `AtWorkAs` "At work, {JobTitle}", or
  `AtWorkplace` "At work, {Workplace}" when the workplace has no ladder. Both
  args are passed to both patterns, so a translation may use either. The values
  themselves are still data in English (gameplay.json ladders, the sim's names).
- **Chapter titles.** `GetChapterTitle` formats
  `NSLOCTEXT("ItsHistoryGameplay", "ChapterTitle", "Chapter {Number}: {Name}")`.
  `{Number}` is 1 (infant) to 5 (elder) (`ihg::chapterNumber`). `{Name}` is
  the chapter's `name`: gameplay.json `chapters[].name` (new; `title` stays for
  older readers) or beats.json `chapters[].name`, else the title without its
  leading "Chapter N: " (`ihg::chapterName`). A title in another form is shown
  as it is.
- **"Every sign has come to pass".** Sim has no fact kind or flag for it yet,
  so `ihg::factEventName` (Beats.cpp) is the one place that matches the text,
  with a TODO; the glue calls it, and `simrun --check` fails if the copy drifts
  from `ih::kAllOmensMetFactText`.
- **Ladders by workplace id.** `TownConfig::workplaces` (`ih::WorkplaceDef`) has
  no id, only `name`, so `gameplay.json` ladders and beat decks still join by
  display name. Asked of Sim below.

## Signs (GPL-05)

Each life draws a few omens (`ih::Soul::omens`, from
`RebirthChoiceConfig::omenPool`); meeting all of them lets the player choose
the next birth. The Almanac at the town hall is the one way to learn what they
are. Signs are the world hinting as the character nears one, **whether or not
the Almanac has been read**: the world doesn't know what you've read.

### Library (`Libs/Gameplay`)

- `Omens.h`: `omenProgress(kind, param, OmenCounts)` has a case for every kind
  the sim can roll (`kOmenKinds`: friends, enemy, married, child, age, diaries,
  past_headstone, past_record, past_story, home_again; `isKnownOmenKind`).
  Each count mirrors the sim's own test in `Fate.cpp omenMet` (friends and
  enemies are mutual and living; "child" needs at least one even with param 0).
  `signIntensity(SignsConfig, progress)` is 0 below `signs.signsFrom`, then
  0.2 rising to 1 at met. `signBand` turns intensity into a band;
  `readSign(cfg, kind, param, counts, met)` gives progress, intensity and band,
  with the sim's `met` winning (met stays met; a friend lost later doesn't undo it).
- `SimSigns.h` (header-only, needs the sim's headers): `omenCountsFromSim(world, person)`,
  `omenReadInAlmanac(world, soul, index)` and `simSigns(world, signsCfg)`, one
  `SimSign` per omen of the player's current life. The UE glue and the sim run
  share it, so both read the sim the same way. It only reads.
- Partial steps (GPL-10, below): `OmenCounts` also carries the sim steps
  towards the yes/no omens, `omenNearBand` turns them into a band, and
  `omenProgress(cfg, ...)` / `readSign` raise progress to that band's floor
  (`bandFloorProgress`). Met is still only the sim's.
- Hint lines (GPL-10, below): `parseSignHints`, `pickSignHint`.
- Tests: `everyOmenKindHasACase`, `signBandsAndReadings`, `omensAndSigns`,
  `partialSigns`, `signHintLines`, `shippedSignHints`.
- The sim run prints each life's Signs (dealt, met, read, seasons with a band
  change). `--check` fails if a sim omen kind has no case, or if the sim met an
  omen whose counts never go back down (age, diaries, child, past_*) while the
  counts say otherwise.

### Bands

| Band | When | Entered at |
|---|---|---|
| None | progress below `signs.signsFrom` (0.75) | intensity 0 |
| Faint | intensity above 0 and below `signs.strongFrom` (0.5) | progress crossing `signsFrom` (intensity jumps to 0.2) |
| Strong | intensity from `strongFrom` up to 1 | intensity 0.5 |
| Peak | the sim marked the omen met | intensity 1 |

Counts can reach 1 up to a week before the sim's weekly check marks the omen
met; until then the Sign stays Strong. Both edges are in `gameplay.json`
(`signs.signsFrom`, `signs.strongFrom`).

### Partial progress for the yes/no omens (GPL-10)

Narrative found that the yes/no omens jumped from 0 to met, so their Faint and
Strong hints never played, and `heir` at 2 of 3 children (0.667) sat under
`signsFrom` (0.75). Each now reads a step the sim keeps (`SimSigns.h`
`omenCountsFromSim`). A step only raises progress to its band's floor; the sim
alone decides met, and only met is Peak.

| Omen (kind) | Faint | Strong | Read from |
|---|---|---|---|
| `sworn_enemy` (enemy) | progress = the closest mutual dislike / `social.enemyThreshold` (Faint from 0.75 of the way, Strong from about 0.84) | | living contacts; the milder side of the two opinions counts, as the sim's test needs both |
| `vows` (married) | courting | a partner, not married yet (waiting for the sim's yearly wedding roll) | `World::courtships`, `Person::partner` |
| `heir` (child) | one child short (2 of 3) | | `Person::children` |
| `own_grave` (past_headstone) | knows a fact written on a past self's standing headstone | | `Record` (Headstone, subject a past self), `World::knows` |
| `own_hand` (past_record) | knows a fact held in a legible record by a past self's hand | such a record lies in the current home | `Record::author`, `location`, `condition` (as `PlayerApi::readRecord` checks) |
| `own_name` (past_story) | a living contact carries a second-hand memory of a past self (`Memory::hops > 0`, as the sim's count needs) | a household member does | `Person::memories` |
| `old_roof` (home_again) | none | none | |

Not done, and why: the sim keeps no position for the player, so "near or at the
place" (a past self's grave, an old home) can't be read; it is Unreal's to
know. `old_roof` has no honest step: a past home still standing is true from
birth in most second lives, so it would hint all life long without the player
getting any closer. `beloved`, `old_bones` and `ink` were already fractions.

Seeds 1-6, 3 lives each, all four styles: lives where the Sign hinted (Faint or
Strong) before the sim met it, of lives it was dealt (before GPL-10, every
yes/no omen was 0): beloved 25/31, sworn_enemy 4/34, vows 28/33, heir 34/42,
old_bones 20/36, ink 36/48, own_grave 0/17, own_hand 12/13, own_name 17/19,
old_roof 0/15. The sim run prints this line after its summary.

### Hint lines (GPL-10)

Narrative's hint bank lives in `Data/Narrative/rare_events.json`, under
`almanacOmens`: per omen id, `hints.faint` and `hints.strong`, each an array of
`{channel, text}`. `parseSignHints` reads `almanacOmens.<omen id>.hints` and
also `almanacOmens.omens[]` entries with `id` and `hints` (the file's current
layout). A file without hints gives an empty bank; that is not an error.

`pickSignHint` gives the line for a Sign at Faint or Strong (none at None or
Peak; Peak is the `omen_met` milestone), from age `signs.hintsFromAge` (7),
whether or not the Almanac was read. The pick is
`roll01(person seed, omen index, salt("sign_hint_faint" / "sign_hint_strong"))`,
so a band keeps its line for the whole life. In Unreal the glue loads the bank
at start (`Content/ItsHistory/Core/Data/Narrative/rare_events.json` when
staged, else `Data/Narrative/rare_events.json`) and fills
`FIHSignView::HintText` (the name stays `HintText`) and `HintChannel` (FName:
radio, stranger, tv...). When the bank lacks the omen or band, both stay
empty. Narrative's rare_events.json (NAR-11) has 3 faint and 3 strong lines for
all 10 omens; `shippedSignHints` checks the shipped file loads them all.

### Unreal

- `TArray<FIHSignView> UIHGameplaySubsystem::GetSigns() const` (BlueprintPure):
  one entry per omen of the current life in the Almanac's order, read live from
  the sim; empty between lives and during a time skip. `FIHSignView`
  (IHGameplayTypes.h): `Id` and `Kind` (FName: the sim's OmenDef id and kind),
  `Param`, `Progress` 0..1, `Intensity` 0..1, `Band` (`EIHSignBand`: None,
  Faint, Strong, Peak), `bMet`, `bRead`, `AlmanacText` (the Almanac's line,
  filled only once `bRead`), `HintText` and `HintChannel` (Narrative's hint
  line and how it is delivered; see Hint lines).
- `OnSignsChanged(const TArray<FIHSignView>& Signs)`: fired at a season close
  when any Sign's band changed since the last close. A new life snapshots its
  bands without firing, so the first close fires only on a real crossing.
- **Read in the Almanac:** the sim keeps no per-omen flag. `Fate.cpp drawOmens`
  writes one Omen fact per omen into the Almanac record (`Soul::almanac`), in
  `Soul::omens` order, and `PlayerApi::readRecord` teaches them to the reader.
  So `bRead` means the player's current self knows that fact from a record
  (`KnowledgeSource::PublicRecord` or `Read`). Sim's PR #188 (SIM-26) adds
  `bool readInAlmanac` to `OmenState`; once it is merged, the Build.cs
  switches `IHG_SIM_OMEN_READ` on and the glue reads that instead.
- UI owns every widget. Audio cues on `Intensity` or `Band`; World art and Town
  dress the set by `Kind` and `Band`.

### Asks

- **Sim:** PR #188 (SIM-26) answers the earlier asks: `OmenState::readInAlmanac`
  and a public `livesInPastHome`. Gameplay switches to both by itself when it
  merges (`IHG_SIM_OMEN_READ`, `IHG_SIM_PAST_HOME`). Please keep the
  signature `bool livesInPastHome(const World& w, SoulId soul)` in
  `namespace ih` in Simulation.h, as the Build.cs looks for that text.
- **Narrative:** add the hint lines under `almanacOmens` in `rare_events.json`:
  for each omen, `hints.faint` and `hints.strong`, arrays of `{channel, text}`,
  either on the `almanacOmens.omens[]` entry or as `almanacOmens.<omen id>.hints`.
  Gameplay reads both shapes. Lines play from age 7, read or not; one is picked
  per life, omen and band. `old_roof` never reaches Faint or Strong before it
  is met, and `own_grave` rarely does, so those two need only a line or two.
- **UI:** build the Notebook's Signs page from `GetSigns()`. Show `AlmanacText`
  only when `bRead`; otherwise show `notebook_signs_empty`. Add a cue on
  `OnSignsChanged`. Never show `Kind`, `Param` or `Progress` for a Sign whose
  `bRead` is false, or the Almanac stops being the one way to learn it.
