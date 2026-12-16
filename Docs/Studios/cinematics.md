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
