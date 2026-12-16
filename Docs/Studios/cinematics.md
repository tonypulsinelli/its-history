# Cinematics studio

*It's History*, a game by **Apoth/TP**. Cinematics owns the moments the camera
takes over: the time-skip between lives (CIN-01), and next the death scene,
the birth and the milestone scenes. Card prefix **CIN**.

| Folder | What |
|---|---|
| `Libs/Cinematics/` | `ihcine::` library: plans as plain numbers (camera poses, grade weights, counters, cues). Sim-core rules: C++17, no engine, no randomness, no exp/pow/log/trig, `ctest` |
| `Data/Cinematics/timeskip.json` | every tunable number of the time-skip (a test byte-compares it with the C++ defaults) |
| `Game/Source/ItsHistoryCinematics/` | `UIHCinematicsSubsystem`: plays a plan with a cine camera and publishes each frame (built with Slice) |
| `Game/Content/ItsHistory/Cinematics/` | Sequencer assets, camera rigs, title plates (none yet) |
| `SourceArt/Cinematics/` | boards, notes, patches for Slice (`Patches/register-cinematics-module.patch`) |

Build and test: `cmake -S Libs/Cinematics -B build/cine && cmake --build build/cine && ctest --test-dir build/cine`.
Preview any gap headless: `./build/cine/its_history_cinematics_proto --gap 34` (also `--gap 0`,
`--run-end`, `--reduce-motion`, `--tuning FILE`). Regenerate the tuning file with `--dump-tuning`.

## The time-skip (CIN-01)

Design rules it keeps: death, then skip the gap; the town simulates the 2 to 80
years; no calendar eras (the counter reads the sim's "Year N"); the grade is per
life and the skip blends through Echo (Art bible 8); causal loops skip the gap;
the town is discovered, not listed (at most 3 headlines); nothing intimate on
screen (headlines are the sim's public facts, already filtered by UI's content rules).

### Beats

| Beat | Length | What you see | Grade |
|---|---|---|---|
| **Lift** | 2.5 s | The camera rises from exactly where the gameplay camera was when Dying ended, out and up to a high view over town. It starts while the sim resolves the gap on its worker, and holds at 60% if that takes long (the birth choice) | old life → Echo |
| **Years** | 5 s at 2 years to 14 s at 80 (Audio's "The Years" curve) | A slow orbit (1.2° a year, 12° to 70°). The counter rolls, eased in and out, and crawls through each headline's year while its card shows (one card per year, never under the title; a card that can't start as its year comes up is dropped and the roll re-planned without it). Seasons race past (at most 12 years of them) and land on the birth's season. Each building wears on its own window (a stable hash of its id), so the town ages unevenly, and swaps stage dressing at the middle of its window | Echo held at 0.65; under it old → new |
| **Title** | 2.6 s | "N years later" over the town as it is now; the camera creeps in | Echo + new |
| **Descend** | 3.2 s | Down to the front door of the house the new life is born in, from the side the orbit ended on | Echo → new |

**Causal loop** (Your Own Father, and the others; gap 0): no lift and no years.
An Echo swell at the place of death (old grade hands to new at the peak), the
loop title, then the descent to the birth: 4.8 s. Audio skips The Years.

**Run end** (nobody left to be born as): Lift, Years over the epilogue, the
"nobody left" title, then a slow pull back as the picture fades to black. The
view stays dark for UI's end screen.

**Reduce motion** (UI setting): no orbit, no push-ins, and the lift and descent
become cuts under a dip to black.

**Skip**: `SkipAhead()` jumps to the descent (or the epilogue); headline cards
and bells in between are dropped, beat cues still fire.

A 34-year gap runs 20.1 s (lift 2.5, years 11.8, title 2.6, descent 3.2).

### What it publishes (contract)

`UIHCinematicsSubsystem` (a world subsystem in `ItsHistoryCinematics`):

- `OnSkipFrame(FIHSkipFrame)` every frame of the skip: `Beat`, `BeatAlpha`,
  `SequenceAlpha`, `YearsProgress` (0..1 over the years only), `GapYears`,
  `YearShown`, `PopulationShown`, `SeasonPhase` (0..4: spring, summer, autumn,
  winter), `OldGradeWeight` / `EchoWeight` / `NewGradeWeight` (sum 1), `Fade`,
  `HeadlineIndex` (into `FIHTimeSkipView::Headlines`) with `HeadlineAlpha`,
  `bTitleVisible`, and the camera.
- `OnSkipCue(Name, Arg)`: `skip.lift`, `skip.years` (Arg = years roll in ms),
  `skip.bell` (one per decade, 1 to 8, at least 0.9 s apart), `skip.headline`
  (Arg = card), `skip.title` (Arg = gap), `skip.descend`, `skip.land`,
  `skip.loop`, `skip.nobody_left`, `skip.end`.
- `OnSkipStarted(Kind)` once the plan exists, `OnSkipEnded`, and
  `OnDyingFrame(Alpha)` through the Dying beat.
- `GetBuildingWear(Id, Wear)`, `SetReduceMotion(bool)`, `SkipAhead()` (ignored during the pre-roll),
  `SetHeadlineFilter(TFunction<bool(const FIHFactView&)>)` (C++ only; UI passes its content filters so
  hidden headlines get neither a card nor a counter pause).
- Console: `ih.cine.preview <gap> [loop|end]` plays the sequence over the
  living town without dying (changes nothing in the sim).

Who reads what:

| Studio | Reads |
|---|---|
| **UI** (`WBP_TimeSkip`) | `YearShown`, `PopulationShown`, `HeadlineIndex`/`HeadlineAlpha`, `bTitleVisible`. UI owns every widget and its copy |
| **Audio** | the cues; `skip.years` Arg is the exact length for The Years, bells are placed here so picture and sound agree |
| **VFX** (VFX-04) | `YearsProgress`, `GapYears`, `SeasonPhase`, `EchoWeight` for seasons racing past and the Echo embers |
| **World / Slice** (grade) | the three grade weights: blend the old life's grade, Echo and the new life's grade |
| **Slice** | see "Asks" |

It reads only the views `ItsHistorySim` publishes (`FIHTimeSkipView`,
`GetBuildings`, `GetPlayerLife`, `GetDate`), never the raw sim, and changes
nothing in the sim, so replays and the State hash are untouched.

### Asks of Slice (board cards)

1. **Register the module**: apply `SourceArt/Cinematics/Patches/register-cinematics-module.patch`
   (uproject + both targets; module order after `ItsHistoryUI`).
2. **Hold the time-skip for the plan**: `UIHSimSubsystem::SetTimeSkipHold(float Seconds)`,
   the TimeSkip phase lasts at least that long after the gap resolves (today
   it is `TimeSkipSeconds`, 10 s). Detected by `IHCIN_SLICE_SKIP_HOLD`.
3. **Let the cinematic own the town during the skip**: `UIHSimSubsystem::SetCinematicOwnsSkip(bool)`;
   while true, the town director skips its own uniform wear lerp and stage swap
   at 0.5 (this module drives each building on its window). Detected by `IHCIN_SLICE_OWNS_SKIP`.
4. **Package** `Data/Cinematics/` into `Content/ItsHistory/Core/Data/Cinematics/` like the other data.
5. **Shots**: point `09_time_skip` at the middle of the Years beat once the module is in.

Until 2 and 3 land the module still plays: the camera, fade and frames run,
Slice keeps animating wear, and when the sim moves to Reborn the sequence jumps
to the descent so the camera still lands on the new home.

## Next cards

- CIN-02 death scene (Dying beat: the camera settles on the body's place, light and sound fall away; nothing graphic).
- CIN-03 birth / Reborn beat (first look at the new family, the new life's motif).
- CIN-04 milestone scenes from Narrative's `beats.json` milestones (first day of school, wedding, first child) as short camera moves.
- CIN-05 Sequencer pass: author the camera rig as Level Sequences once World art's town is in, with this plan as the fallback.

## Milestone scenes (CIN-04)

When a milestone fires (Narrative's `beats.json` "milestones"; Unreal hears it as
`UIHGameplaySubsystem::OnMoment(Id, Text)`), the camera leaves the gameplay
follow camera for a short composed shot while life plays on, holds while UI
shows Narrative's line, then eases back exactly onto the gameplay camera.
Letterbox in and out, 3 to 7 s, never a cutscene.

Code: `Libs/Cinematics/Public/ItsHistoryCinematics/Milestone.h` (`planMilestone`
once when the milestone fires, `sampleMilestone` every frame). Tuning and recipes:
`Data/Cinematics/milestones.json` (byte-compared with the C++ defaults; regenerate with
`its_history_cinematics_milestone_tests --dump-tuning`). Tests: `its_history_cinematics_milestone_tests`.

| Beat | Default | What happens |
|---|---|---|
| **EaseIn** | 1.1 s | From the gameplay camera to the composed shot (the target leads the body); letterbox, slow-mo and Echo come in |
| **Hold** | the rest | The shot, with a small drift of its own; `showText`: UI shows the line; cue `milestone.<cue>` at its start |
| **EaseOut** | 1.2 s | Back onto the gameplay camera, exactly; everything goes out |

A `secondsAvailable` cap shortens the eases before the hold (at least 0.8 s of hold).
Cues: `milestone.in` (arg = length in ms), `milestone.<cue>`, `milestone.out`.

### Shots

| Shot | Framing |
|---|---|
| `push_in` | In front of the subject (on the gameplay camera's side, 18° to one side), closing in 12% during the hold |
| `two_shot` | Side on to the line between subject and other, from the gameplay camera's side, both in frame; drifts along the pair |
| `wide` | Out in front of the place (`placeDoor`), looking back at the door with the subject small between; creeps in |
| `low_hero` | Low (40 cm, scaled by body height) and close, looking up; rises a little |
| `over_shoulder` | Behind the other person, off one shoulder at eye height, toward the subject |
| `high_lonely` | High (10 m) and distant (13 m), the subject alone; pulls further away during the hold |

`two_shot` and `over_shoulder` with no other (or the other within 40 cm) play as `push_in`.
Which side the camera takes comes from a hash of the person id and milestone id
(variety, no randomness). An id with no recipe plays a 4 s `push_in` (`known = false`).

### Recipes

| Milestone | Shot | s | Letterbox | Slow-mo | Echo | Distance | Cue | Why |
|---|---|---|---|---|---|---|---|---|
| first_word | push_in | 4.0 | 0.8 | 1 | 0 | 0.9 | first_word | small and at home |
| first_steps | low_hero | 4.5 | 0.8 | 0.8 | 0 | 0.75 | first_steps | at toddler height, low and close |
| first_school_day | wide | 5.5 | 1 | 1 | 0 | 1 | school_bell | the school is huge, so is the lunchbox |
| coming_of_age | low_hero | 5.0 | 1 | 0.85 | 0 | 1.1 | coming_of_age | walking out the door, it's yours |
| retirement | wide | 5.5 | 1 | 0.9 | 0 | 0.8 | retirement | long mornings, the town around |
| first_friend | over_shoulder | 4.5 | 0.8 | 1 | 0 | 1 | first_friend | from the friend's side |
| first_love | two_shot | 5.0 | 1 | 0.9 | 0 | 1.8 | first_love | tasteful, at a distance, never intimate framing |
| wedding | two_shot | 7.0 | 1 | 0.85 | 0 | 1.3 | wedding | the couple, side on |
| child_born | push_in | 6.0 | 1 | 0.85 | 0 | 0.85 | child_born | gentle, on the parent |
| loss | high_lonely | 6.0 | 1 | 0.8 | 0 | 1 | loss | high, distant, alone |
| graduated | low_hero | 5.0 | 1 | 0.9 | 0 | 1 | graduated | crossing the stage |
| first_job | wide | 4.5 | 0.8 | 1 | 0 | 0.9 | first_job | the workplace (`placeDoor`) |
| promoted | low_hero | 4.0 | 0.8 | 1 | 0 | 1.1 | promoted | a small hero moment |
| omen_met | push_in | 5.0 | 1 | 0.7 | 0.6 | 1 | omen | the amber Echo accent |
| deathbed | push_in | 7.0 | 1 | 0.8 | 0.25 | 1.2 | deathbed | a gentle push from a respectful distance |
| all_omens_met | high_lonely | 6.5 | 1 | 0.6 | 1 | 0.8 | all_omens | full Echo, the life seen whole |

### Rules the tests hold for every recipe (6 layouts each)

- The first frame is exactly `startPose`, the last exactly `returnPose` (or the live
  gameplay pose passed to `sampleMilestone(plan, t, &gameplayNow)`, which UE should pass:
  the follow camera keeps moving while life plays on).
- Never within 110 cm of the subject's body (a vertical segment of the subject's height),
  never within 40 cm of the other's, never below the subject's feet + 25 cm.
  Near the very first and last frames these yield to the gameplay camera if it breaks them itself.
- Continuous (no cuts), deterministic: frame hash `e157119bf83f4708` on GCC and Clang.
- Every `beats.json` milestone id has a recipe and every recipe is a `beats.json` id.

**Reduce motion**: letterbox and text only. `cameraActive` is false for the whole
scene (UE keeps its own camera; `camera` carries startPose to returnPose linearly).
Letterbox, the line, the Echo accent and slow-mo still play.

### What UE supplies (`MilestoneInput`)

`id` and the life's `personId` (from `OnMoment` / the gameplay state), `subjectPlace`
(pawn feet) and `subjectHeightCm`, `otherPlace` when the milestone names another
(the `Other`/`Child` person `FireMilestone` already resolves), `placeDoor` for
first_school_day / first_job (the school's or workplace's door), the gameplay
camera as `startPose`, optional `returnPose`, `secondsAvailable`, `reduceMotion`.
Drive the scene's clock with real (undilated) time: `worldTimeScale` slows the
world, not the scene, and a pausing milestone (`BeginMoment(Id, bPause)`) may stop the world entirely.
