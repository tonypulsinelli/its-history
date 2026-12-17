# VFX studio

*It's History*, a game by **Apoth/TP**.

Weather and season particles, chimney smoke, the Echo amber glow on things
from your past lives, and the particle layer of the time-skip. The look is
"Lived-in Real": subtle and immersive. Effects should feel like air and
weather, never like a game's power-ups. Echo amber `#E8A33D` is the only UI
colour allowed in the world, and only the player sees it.

Folder ownership is in [STUDIOS.md](../STUDIOS.md) (row "VFX").

## Who decides what

| Thing | Owner | VFX reads |
|---|---|---|
| Weather state (when it rains, how hard, wind) | Lighting, `Libs/Lighting` (`ihl::LightState`), UE `FIHLightState` | rain, snow, fog, wind, windDirDeg, season |
| Time-skip sequence (camera, timing, grade) | Cinematics, `UIHCinematicsSubsystem::OnSkipFrame(FIHSkipFrame)` | SequenceAlpha, YearsProgress, GapYears, SeasonPhase, EchoWeight, Fade, bLoop, bRunEnd |
| Echo colour and the player-only rule | UI tokens (`Data/World/art_tokens.json` `ui.echo_amber`) | the hex, checked by a test |
| Leaf, snow, soot colours | World art tokens | the hex, checked by a test |
| Which people and houses are echoes | the sim (`bRemembersPastSelf`, `bDescendantOfPastSelf`, `bPastLifeHome`) | flags, mapped to a strength |

VFX never decides weather and never changes a life's outcome: everything here
is a pure function of the moment, so replays look the same.

## What's here

| Path | What it is |
|---|---|
| `Libs/VFX/Public/ItsHistoryVFX/Effects.h` | `evaluateAmbient` (which fields, how many), `evaluateField` (stateless particles around the camera), `evaluateEcho`, `evaluateSmoke` + `smokePuffs`, `evaluateTimeSkip` |
| `Libs/VFX/Public/ItsHistoryVFX/Config.h` | every tunable; `Data/VFX/vfx.json` is its dump (a test byte-compares) |
| `Libs/VFX/Public/ItsHistoryVFX/Math.h` | deterministic sin/cos/sqrt/hash, no `<cmath>` |
| `Libs/VFX/Tests/VfxTests.cpp` | 14 tests; `its_history_vfx_tests [filter]` |
| `Libs/VFX/Tools/VfxTool.cpp` | `--dump-config`, `--year` (a year of particle counts), `--golden` (GCC, Clang and MSVC must print the same value; ctest checks it) |
| `Game/Source/ItsHistoryVFX/` | `AIHVfxDirector` (draws it all), `UIHVfxSubsystem` (spawns it in game worlds) |
| `SourceArt/VFX/Editor/ith_vfx_materials.py` | builds the three materials; runner entry `Game/Scripts/ith_vfx_build.py` |

## Fields

Particle kinds, in order: leaves, petals, fluff, fireflies, rain, snow, dust,
fog wisps, embers, drift, plus chimney smoke and breath. Each lives in a box that wraps around the camera. A
particle's position is a pure function of (seed, index, time), so there is no
simulation state, nothing to save, and a paused game freezes them. Counts come
from season bumps on a 0..4 season wheel, time of day and weather, times the
quality level, under one shared budget (9,000 at Epic).

| Kind | When |
|---|---|
| Leaves | autumn, more in gusts, fewer in rain |
| Petals | early spring |
| Fluff | summer days, dry |
| Fireflies | summer nights, calm and dry |
| Rain, snow, fog wisps | Lighting's rain, snow, fog |
| Dust | sunny days; up to 2.5x thicker in a run-down town |
| Embers | Echo amber, in the time-skip and the end of the Dying beat |
| Drift | snow blown off roofs: lying snow over 0.3, no fresh snowfall, wind over 0.5 (Lighting's rule) |

## Echo glow

An overlay material on the meshes of echo people and houses: an amber
fresnel rim that breathes on a 3.6 s cycle, desynced per object, fades out
past 35 m, and blooms in with a brief overshoot the first time the player
comes near. Reduce Motion holds it steady and drops motes and half the
embers. Houses glow softer than people (they are big).

## Chimney smoke

About 70% of houses burn wood (stable per building). Occupied ones smoke
by season (none in summer, most in winter), peaking at breakfast and supper,
banked overnight. Neglected stoves (condition under 45) smoke darker and
more. Rain flattens it, wind leans it. Art kits mark the flue with a scene
component tagged `Chimney`; otherwise the director uses the top of the
actor's bounds.

## Breath

People near the camera breathe visible puffs in cold air: Lighting's
`AirTempC` (full at 0 C, gone at 7 C) once it lands, until then winter at
any hour and spring/autumn before 08:00 or after 20:00. Rain streaks lean
with the cross-wind, and a lightning flash lights them for an instant.

## Time-skip layer

Cinematics drives it (`OnSkipFrame`; `OnDyingFrame` thins the world's
particles and lets the first embers rise during the Dying beat). While the years roll, seasons race past (leaves, snow,
blossom from `SeasonPhase`), every field thickens up to 1.6x, dust peaks mid
roll, and amber embers rise off the old life, following `EchoWeight`. A
causal loop has no years roll and glows brighter; when the run ends there
are no embers: the light goes out.

## Registering the module (Slice)

`ItsHistoryVFX` must be listed in `Game/ItsHistory.uproject` (Runtime,
Default, after ItsHistorySim) and in `ExtraModuleNames` in both Target.cs
files. Those are Slice's files, so Slice adds it, as for Gameplay and Build.
Then run `Game/Scripts/ith_vfx_build.py` once (run_script_editor) to make the
materials; until they exist the director logs a warning and draws nothing.

## Console variables

`ih.vfx.Enable`, and overrides of Lighting's weather for shots:
`ih.vfx.Rain`, `ih.vfx.Snow`, `ih.vfx.Fog`, `ih.vfx.Wind`, `ih.vfx.WindDir`,
`ih.vfx.SnowCover`, `ih.vfx.Season` (negative = off).

## Cards

VFX-01 season particles + Echo glow (this), VFX-02 weather particles on
Lighting's state, VFX-03 chimney smoke and dust look-dev with real
textures, VFX-04 time-skip binding to Cinematics, VFX-05 PC proof shots.

## Web preview

`SourceArt/VFX/Preview/build.py` bakes the data into `dist/index.html`, a
browser port of the same maths (counts match the C++ tool). Hosted copy:
https://claude.ai/artifact/JznWRDhFrkJYbr1xGsnhR6

## The Falls (VFX-08)

Spray, mist and foam at the foot of the Falls, driven by Lighting's `FIHWaterState` (`Spray`, `Mist`, `MistColor`, `Foam`, `FallsFlow`, `FallsIce`). Frozen or dry falls throw nothing.

- Lib: `ihv::evaluateFalls` (levels) and `ihv::fallsPuffs` (stateless slots on a clock, like smoke). The tuning is in `FallsDef`, and `Data/VFX/vfx.json` has it under `falls`.
- UE: `AIHVfxDirector::UpdateFalls`. The anchor, yaw and width come from `Data/Town/landmarks.json` (`the_falls.anchors.spray`, `curtain.width`), with built-in defaults when that file isn't staged. Spray and foam draw within `FallsNearCm` (150 m) and mist within `FallsFarCm` (400 m).
- `IHV_LGT_WATER` switches on automatically when Lighting's `GetWaterState()` lands. Until then, the director uses a steady default pour.
- Console: `ih.vfx.Falls 0..1` overrides all three levels.
- Rainbow (VFX-10): `M_ITH_VfxRainbow` is a spectrum ring with only its upper half shown, judged in world space. It is one quad in the mist (`rainbowOutCm` downstream, `rainbowUpCm` up) that faces the camera. `ihv::rainbowOpacity` shows it only when the sun is behind the viewer (Lighting's `RainbowAzimuthDeg`).

## Echo motes (VFX-09)

Strong echoes (strength at or above `EchoDef::strongAt`, 60) shed slow amber motes that rise from the lower half of the object's bounds. The rate comes from `EchoGlow::motesPerSec`, which already fades with distance. Reduce Motion turns motes off.

`ihv::echoMotes` is stateless: slots run on a clock and fade in near the rate threshold. In UE they draw in the `Vfx_echo_motes` field with the soft material, at `moteEmissive` glow, in Echo amber (#E8A33D).

## Who's home and foot dust (VFX-03)

- **Chimney smoke follows who is home.** Every 5 s the director asks NPC life's planner (`FIHWhereaboutsHooks::Provider`) where each resident is. A resident counts as home when they are indoors at their own home building. `SmokeInput::homeShare` is the share of residents at home. When nobody is home the fire is banked to `SmokeDef::awayUse` (0.2) of its use. When the planner has no answer, the building is "unknown" and smoke follows only the season and the hour, as before.
- **Foot dust.** Walkers on dry ground kick up small puffs, one per step at a steady cadence on alternating feet, and each puff stays where it was kicked up. `ihv::groundDryness` peaks in mid-summer, and rain, falling snow and lying snow put it out. The amount grows from a walk to a run. The `Vfx_foot_dust` field draws up to 40 walkers within 30 m of the camera. Foot dust is off during the time-skip and the dying beat.

## Wet ground (VFX-11, Ops' "VFX-07" wet card)

Lighting decides the weather. VFX shows how it meets the ground. All four effects come from `ihv::evaluateWet(Weather, Wet, Puddles)`:

- **Rain splashes:** level = Rain.
- **Puddle ripples:** level = Rain × Puddles. They use the flat ring material `M_ITH_VfxRing`.
- **Snow settling puffs:** level = Snow, which needs some lying snow (`SnowCover`).
- **Eave drips:** these run during rain and continue at `dripAfterRain` × Wet after the rain stops.

How they are drawn:

- `ihv::wetImpacts` places impacts on a fixed world lattice inside a 24 m square around the camera. Slots fade and wrap at the square's edge, so nothing slides with the camera.
- Ground height comes from line traces, cached per 2 m cell, with at most 48 new traces a frame.
- `ihv::eaveDrips` hangs drops along each building's front and back top edge, at the top of its wall body (`eaveHeightShare` 1.0), out at the roof overhang; houses with Body and Roof parts only. A drop swells, then falls, stretched like a rain streak.
- Console: `ih.vfx.Wet` and `ih.vfx.Puddles` override Lighting's values.
