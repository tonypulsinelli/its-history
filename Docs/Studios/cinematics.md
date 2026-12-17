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

## Death scene (CIN-02)

`Libs/Cinematics/Public/ItsHistoryCinematics/Death.h`: `planDeath(DeathInput, DeathTuning)` once
when Dying starts, `sampleDeath(plan, t)` every frame, `cuesBetween(plan, t0, t1)`. Tuning:
`Data/Cinematics/death.json` (`its_history_cinematics_death_tests --dump-tuning`). Tests:
`its_history_cinematics_death_tests`. No text on screen, ever; nothing graphic.

The plan lasts exactly `secondsAvailable` (UE's `DyingSeconds`, 5 s): each kind's natural beats
are scaled down to fit, and any extra time goes to Linger. It always ends with the camera at rest
(the last half of Release), colour mostly drained, the world slowed, fade 0: the time-skip's
lift rises from that pose.

### Beats

| Beat | What |
|---|---|
| **Settle** | The cinematic takes the camera; the world slows to `slowTimeScale` (0.3), letterbox bars come in |
| **Linger** | The held moment; colour and light fall away |
| **Release** | The camera comes to rest; `death.release` tells the game the skip may follow |

| Kind | Beats (s, at 5 s) | Camera | Saturation at end |
|---|---|---|---|
| Illness, OldAge, None | 1.6 / 2.4 / 1.0 | Eases from the gameplay camera to re-frame the body (drawn 40% toward kin within 25 m), then drifts up and away; children framed 1.5x further | 0.3, over Settle+Linger |
| Childbirth | 1.4 / 2.6 / 1.0 | As gentle, but the frame slides to the newborn (40% at Settle, 85% at the end): life continues. No newborn: gentle | 0.45 |
| Accident, Killed | 0.8 / 3.0 / 1.2 | Cut on frame 0 (under a dip) to a still wide of the place, 32 m back and 14 m up, never under 20 m from the body; a 1.2 m rise. Never the act, never close | 0.2, by the end of Settle |
| Suicide | 0.6 / 3.2 / 1.2 | Cut on frame 0 to the home from outside (the door, from the first of 8 sides where the body is out of frame and 15 m away), else a high wide looking out over the sky. Held still. Never the body or the place | 0.25, by the end of Settle |

Variety (the away direction turns up to 25° either way; which side of the home) comes only
from a hash of `personId`. **Reduce motion**: no moves; gentle kinds hold the gameplay camera
through Settle, then cut to the end pose; the others cut at frame 0. Every cut sits under a
short dip (0.85 deep, 0.35 s each side), never full black.

### Frame and cues

`DeathFrame`: `beat` (Settle, Linger, Release, Done), `beatAlpha`, `camera` (position, target,
`fovDeg`, `fstop`, `focusCm`), `saturation` (1 full colour), `vignette` (0.4, +0.15 at night),
`fade` (dips only), `worldTimeScale` (1 -> 0.3, held: global time dilation), `letterbox` (0..1).
The plan also lists `cuts` and the `shot` it chose (Gentle, Newborn, Wide, Home, Sky).

Cues: `death.settle` (0, Arg = kind), `death.music_stop` (0; Audio stops the music on its next
beat), `death.silence` (0.5 s, Arg = silence ms, 2000), `death.release` (Release start, Arg = ms).

UE supplies: the sim's death kind and age, the body's place, the gameplay camera pose, people
present (place + kin), the newborn's place (childbirth), the home door, night 0..1,
`DyingSeconds`, the Reduce motion setting and the person id. UE restores time dilation and
letterbox during the lift.

## Birth and first look (CIN-03)

`Libs/Cinematics/Public/ItsHistoryCinematics/Birth.h`: `planBirth` once when the
Reborn phase starts, `sampleBirth` every frame, `cuesBetween` for cues. Tuning:
`Data/Cinematics/birth.json` (regenerate with `its_history_cinematics_birth_tests --dump-tuning`;
a test byte-compares it). Tests: `its_history_cinematics_birth_tests`.

It starts exactly where the time-skip's descent landed (`SkipPlan::landAt`) and
ends exactly on the gameplay follow camera's pose, so neither seam jumps.
Nothing intimate: the birth is the family at home, never a delivery.

| Beat | Nominal | What you see |
|---|---|---|
| **Approach** | 1.4 s | A push-in towards the door; letterbox in; the picture goes soft and bright (blur 0 → 1, exposure lift, vignette). Ends on a declared cut, hidden by the full blur, to the newborn's eyes |
| **FirstLook** | 1.8 s | The newborn's view (held in arms, 105 cm) on the middle of the family; the eyes open (blur 1 → 0 over 80%, exposure falls back); a slight drift, its side from a hash of the person id |
| **Faces** | 1.5 s each, up to 3 | Each framed face gets a pan in and a slow push. Order: the mother first, then people who knew a past self, then the rest, ties by family index. Past-life faces pulse Echo amber while framed (`echoHighlight[i]`, nobody else ever glows). Omitted with no family |
| **Handoff** | 1.6 s | Pull back to the gameplay pose (given, or derived: 900 cm boom, 32° down, 45° FOV, looking at the newborn, on the side the descent came from ± 15° by hash); letterbox, vignette and Echo out |

Nominal length 9.3 s with three faces. The plan fits `secondsAvailable` (the
Reborn phase): roomy time stretches beats up to 1.3×; squeezed time scales them
down, first dropping faces (from the back) while one would get under 0.9 s. At
today's `RebornSeconds` (3 s) nobody gets a face of their own (FirstLook still
shows the family): **ask Slice for 9.3 s** (nominal; 5.6 s is the least that still frames three, 4.7 s two, 3.8 s one).

**Causal loop** (Your Own Father): beats at 0.7×, at most 2 faces, Echo accent
0.9 and full-strength highlights; `birth.motif` Arg 1 (Audio's palindrome tail).
**Echo accent** (`echo`): 0.5 for a past-life home, 0.35 for your own bloodline,
the strongest applies; rises through FirstLook, falls through Handoff.
**Reduce motion**: no camera moves, no blur or exposure, steady highlights; the
cuts (into FirstLook, each face, mid-Handoff) happen under short dips to black (`fade`).

Frame: `beat`, `beatAlpha`, `sequenceAlpha`, `camera` (with `focusCm`, `fstop` 2
for the newborn's shallow focus), `blur`, `vignette`, `exposureLift` (EV),
`letterbox`, `fade`, `echo`, `echoHighlight` (per family index), `face` (family
index framed, -1 none). Cues: `birth.motif` (0 s; Audio quantises to the next
bar), `birth.breath` (the eyes open), `birth.echo` (Arg -1 for the scene accent,
else the past-life face's index), `birth.face` (Arg family index), `birth.handoff`.

What Unreal supplies (`BirthInput`): `startPose` (the skip's `landAt`), `homeDoor`,
`newbornPlace` (the door if unknown), `family` (place, role, `pastLife`),
`pastLifeHome`, `yourBlood`, `loop`, `gameplayPose` (optional), `secondsAvailable`
(Reborn length), `reduceMotion`, `personId`.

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

## The scenes in Unreal (CIN-02..04)

`UIHCinematicsSubsystem` plays all three on the same cine camera as the time-skip,
and publishes `OnSceneFrame(FIHSceneFrame)`, `OnSceneCue(Name, Arg)`,
`OnSceneStarted(Kind)` and `OnSceneEnded(Kind)`; `GetSceneKind()`, `GetSceneFrame()`.

- **Death** starts with `Dying`: kind and age from `GetLastLife()`, the body from the
  player's `AIHCharacter`, people within `kinRadiusCm` (kin = parents, children,
  partner), the home door, night from the date, length = `DyingSeconds`. It holds its
  last still frame; the time-skip's lift rises from it, and its drained colour comes
  back over the first 1.5 s of the lift.
- **Birth** starts when the time-skip's descent has landed and the sim is in `Reborn`:
  the new family (mother, father, siblings) where the director has placed them (or
  in an arc at the door), `bRemembersPastSelf` for the Echo highlight, past-life home
  and your-blood accents. It gets only what is left of `RebornSeconds` (3 s: no face
  shots) until Slice adds `SetRebornHold(float)` (`IHCIN_SLICE_REBORN_HOLD`); with the
  hold it plays in full (9.3 s with three faces). Face and Echo cues carry sim ids.
- **Milestones** start from Gameplay's `UIHGameplaySubsystem::OnMoment(Id, Label)` when
  `milestones.json` has a recipe (loop_day and dare don't), only while `Living` and
  nothing else plays. The other person is the partner, else a parent nearby; the place
  is the person's workplace or school. `PlayMilestone(Id)` plays one on demand.
- Slow motion slows only the townsfolk (`CustomTimeDilation` on `AIHCharacter`), never
  the world, so the sim clock, the phase timers and replays are untouched.
- Saturation, vignette, exposure and the eyes-opening blur go on the cine camera's
  post-process; `Letterbox`, `Echo`, `bShowText`, `FacePerson` and `EchoHighlight`
  are for UI, World and VFX to draw.

Asks: Slice `SetRebornHold(float)`; UI letterbox bars and the milestone line from
`FIHSceneFrame`; Gameplay a richer moment (who the other person is) so two-shots
pick the right person; Audio the `death.*`, `birth.*` and `milestone.*` cues.

## Recognition scenes (CIN-09)

The first time in a life the player finds a trace of a past self, a short Echo scene
plays. It uses the milestone planner with Cinematics' own `recognize_*` recipes in
`milestones.json`; they are not beats.json ids. Each kind plays once per life. Nothing
is said aloud (`bShowText` is false), so a new life never "knows" more than it should.

| id | trigger (Unreal glue) | shot |
|---|---|---|
| `recognize_grave` | `OnVerbDone`: VisitHeadstone of a record with `bEcho` | HighLonely, Echo 0.8 |
| `recognize_words` | `OnVerbDone`: ReadRecord of a record with `bEcho` (by or about a past self) | PushIn, Echo 0.7 |
| `recognize_home` | outdoors, within 15 m of a `bPastLifeHome` building's door (not today's home) | Wide on that door, Echo 0.6 |
| `recognize_face` | within 4 m of someone alive with `bRemembersPastSelf`, both outdoors | TwoShot with them, Echo 0.5 |

Rules:
- The player must be 4 or older.
- Recognition only plays while Living, with no other scene or time-skip playing. Proximity is checked twice a second.
- Audio cues are `milestone.recognize_grave`, `milestone.recognize_home`, `milestone.recognize_face` and `milestone.recognize_words`, between `milestone.in` and `milestone.out`.
- Ask of Narrative (later): one line per recognition kind, written so it never reveals what the character couldn't know.

## Sequencer bake (CIN-05)

Every canonical scene can be opened in Sequencer as a Level Sequence, for look-dev,
lighting and proof frames. The sequences are a bake of the plans; they are a base for
hand-authored overrides later. The runtime does not use them: it still plans and samples
the live scenes (`Libs/Cinematics`) every frame.

Regenerate the baked data after any change to the plans or `Data/Cinematics`:

```
cmake -S Libs/Cinematics -B build-cine -DCMAKE_BUILD_TYPE=Release && cmake --build build-cine -j
./build-cine/its_history_cinematics_bake --list                          # names, lengths, frame counts
./build-cine/its_history_cinematics_bake --out SourceArt/Cinematics/Baked
```

It writes one JSON per scene with fixed canonical inputs (copies of the test layouts),
sampled at 30 fps: per frame the camera position, rotation (pitch/yaw/roll in degrees,
Unreal axes), FOV, f-stop and focus distance, plus fade, letterbox and Echo where the
scene has them; the cuts and the cues (time, id, arg). Output is byte-identical on GCC
and Clang. Scenes: `TimeSkip_Gap34`, `TimeSkip_Loop`, `TimeSkip_RunEnd`, `Death_<Kind>`
(Illness, OldAge, Childbirth with a newborn, Accident, Killed, Suicide with a home door),
`Birth_Full`, `Birth_Loop`, and `Milestone_<id>` for every recipe in `milestones.json`.

Then in Unreal (runner `run_script Game/Scripts/ith_cine_sequences.py`, or as a commandlet
`UnrealEditor-Cmd <uproject> -run=pythonscript -script=...`), `ith_cine_sequences.py`
creates or overwrites `/Game/ItsHistory/Cinematics/Sequences/LS_ITH_<Scene>`:

- a spawnable `CineCameraActor` (filmback 24.89 mm wide, manual focus) with transform keys
  per frame (every 2nd frame past 400 frames; frames around a cut are always keyed, the
  key before a cut is constant), `CurrentFocalLength` keys from the FOV
  (focal = 0.5 x 24.89 / tan(fov / 2)), `CurrentAperture` and `ManualFocusDistance` keys;
- a Camera Cut track on that camera, a Fade track where the scene fades;
- one marked frame per cue, labelled with the cue id.

Letterbox and Echo are not keyed (no native Sequencer track); UI and VFX read them from the
JSON. The script logs `ITH_CINE_SEQ made=<n> failed=<n>` and writes a report to
`Game/Saved/ITH/Cinematics/` (and `<ITH_RUNNER_OUT>/Cinematics/`). Its pure helpers are
tested with `python3 -B SourceArt/Cinematics/Editor/test_ith_cine_sequences.py`.
