# Lighting and weather studio (LGT)

*It's History*, a game by **Apoth/TP**. Sky, sun, Lumen look, season-by-season
light, rain, snow, fog, wet and snowy surfaces, night lights, and (later) the
Falls water. VFX draws the particles (rain streaks, snowflakes, fog wisps);
Lighting decides the weather they draw.

## Where things live

| What | Where |
|---|---|
| Light and weather rules (engine-free C++17, tests) | `Libs/Lighting/` |
| Tunable data (the light script, seasons, weather) | `Data/Lighting/lighting.json` (generated from the C++ defaults) |
| Unreal glue | `Game/Source/ItsHistoryLighting/` (built with Slice) |
| Unreal assets (cloud material, light rigs) | `Game/Content/ItsHistory/Lighting/` |
| Look-dev pages, notes, licences | `SourceArt/Lighting/` |

## How it works

- **One played day is one season.** The sun follows a real path for a town at
  42.4° N: summer noon 71° high and 15 hours of daylight, winter noon 24° and 9
  hours. Solar noon is 12:30 on the clock. Dawn and dusk land at different clock
  hours per season, so a winter day *feels* short.
- **The light script** (`sunKeys`) says how the sky looks at each sun height:
  sun strength, a gentle warm tint (the sky atmosphere does the real reddening),
  sky light, fog density and colour, exposure, and how "night" it is. Seasons
  multiply on top (summer haze, crisp winter, golden autumn).
- **Weather** is rolled once per played day from the run seed and the day
  (never `World::rng`): clear, hazy, cloudy, overcast, morning fog, rain, storm,
  snow, with per-season odds. Rain, storm, snow and fog come as a front with a
  start and end hour. Same seed, same day, same weather on every machine.
- **Storms and floods from the sim (LGT-09)**: the sim owns storms and floods
  as town history (`World::stormUntil` / `World::floodUntil`), so the glue
  passes "storming now" / "flooded now" as `Input::simStorm` / `simFlood`, and
  they replace the rolled weather for the whole day (no front window). A storm
  is `Storm` all day (lightning, heavy rain), except in winter, where it is a
  blizzard: `Snow` at `blizzardSnow` with `blizzardWind` (+- `blizzardGust`)
  and no lightning. A flood is steady rain (at least `floodRain`) under a sky
  at least `floodCloud` grey, with `Wet` and `Puddles` at 1 all day. Both
  together: the storm's look on flooded ground. Tunables are under
  `simWeather` in `lighting.json`. `forceWeather` (shots) still wins. Try it:
  `its_history_lighting_proto --day 1 --sim-storm --sim-flood`.
- **Surfaces**: wetness rises in rain and dries in sun; snow lies on the ground
  all winter, deepens on snow days and melts a little in sun. Both go to
  `MPC_ITH_World` (`Wet`, `Snow`), which World art's materials read.
- **Snow and wet on every surface (LGT-04)**: two huge decals that the
  lighting atmosphere projects straight down over the valley, so World art's
  materials don't need to change. `M_ITH_LGT_SnowDecal` covers up-facing
  surfaces as `Snow` rises (flat ground first, steeper roofs as it deepens);
  `M_ITH_LGT_WetDecal` darkens and glosses them by `Wet`. Built by
  `Game/Scripts/ith_lgt_surfaces.py` (runner `run_script`), source in
  `SourceArt/Lighting/Editor/`. Characters should not receive decals.
- **Exposure** drops under heavy cloud by day (`exposure.cloud`), so an
  overcast sky doesn't blow out to white.
- **Night lights**: `StreetLights` and `WindowLights` 0..1 (lamps come on at
  sundown, or early under a heavy sky), plus `StreetLightColor` (sodium
  `#FFB25E`) and `StreetLightCandela` per lamp, which Slice's lamps read. Which windows light is the sim's call
  (occupied homes only).
- **The last three hours of the night** blend into tomorrow's season, so the
  change happens while the town sleeps.

## The Falls and the river (LGT-05)

`ihl::evaluateWater(WaterConfig, LightState outdoor, WaterInput)` in
`Libs/Lighting/Public/ItsHistoryLighting/Water.h` turns the outdoor light and
the day's weather into the Marrow's state; tunables in
`Data/Lighting/water.json` (regenerate with `its_history_water_proto
--dump-config`).

- **Seasons**: the Falls pour full with spring melt (flow ~1, silty green),
  drop to ~0.35 in summer (low, clear, green-blue), run medium in autumn
  (frosty edges at dawn) and low and grey in winter, with ice on the edges and
  an icicle curtain on the lip. Each played day varies a few percent (hash of
  seed and day).
- **Rain has a lag**: rain and melting snow since dawn are integrated
  statelessly (the outdoor state is re-evaluated at earlier hours), reach the
  river about two hours later and fade over the evening: flow, level and
  turbidity rise, the tint turns brown. Each day starts from its season's
  baseline at dawn.
- **Ice** is thickest after a clear night, thaws partly in afternoon sun and
  refreezes after dark; a part-frozen Falls is quieter.
- **Mist and spray** scale with flow; mist shows more on cold mornings and
  backlit by a low sun, less in wind; `mistColor` comes from the sun colour
  when sunlit and the fog colour otherwise. **Rainbow** (0..1) needs the sun
  5..42 degrees up, spray and a mostly clear sky; it shows at
  `rainbowAzimuthDeg`, opposite the sun.
- **simFlood** (from the sim) forces the level, flow and turbidity high and
  breaks up the ice.

Readers: Town's water material reads `riverLevel` (water plane height),
`riverSpeed` (flowmap pan), `turbidity` and `tint` (depth fade, colour),
`ripple` (normal strength), `riverIce` (edge ice mask); the Falls mesh reads
`fallsFlow` and `fallsIce`, the lip `icicles`. VFX's Falls Niagara reads
`spray` (spawn rate), `mist` and `mistColor` (opacity, colour), `foam` (plunge
pool white water) and `rainbow`/`rainbowAzimuthDeg`. Audio's Falls loop reads
`roar`. `its_history_water_proto --water <day> [--seed N] [--flood]` prints a
day hour by hour; `--seasons` prints dawn, noon and dusk per season.

## Readers (the contract)

`AIHLightingAtmosphere::GetLightState()` returns `FIHLightState`: season, sun
direction, night, lamps, weather (`Rain`, `Snow`, `Fog`, `Wind`, `WindDirDeg`
toward which the wind blows, 0 = +X east), `Lightning` activity and the live
`LightningFlash`, `Wet`, `Puddles`, `SnowCover`. Delegates: `OnLightningStrike`
(Audio's thunder), `OnWeatherChanged`. VFX, Audio and NPC life read these;
nobody else decides weather.

## Running it

```
cmake -S Libs/Lighting -B build-lgt && cmake --build build-lgt -j
./build-lgt/its_history_lighting_tests
./build-lgt/its_history_lighting_proto --shots          # LGT-01 shot hours
./build-lgt/its_history_lighting_proto --day 8 --seed 1 # one played day, hour by hour
./build-lgt/its_history_lighting_proto --calendar 400   # weather odds per season
./build-lgt/its_history_lighting_proto --dump-config > Data/Lighting/lighting.json
```

In Unreal: set `AtmosphereClass=/Script/ItsHistoryLighting.IHLightingAtmosphere`
under `[/Script/ItsHistorySim.IHSettings]`. The proof run is the game with
`-ihlightproof [-ihshotsdir=<dir>] [-ihlightcam="X Y Z Yaw Pitch"]`: 12 shots
of Wren Street (`lgt01_<season>_<dawn|noon|dusk>.png`) and 4 weather shots
(`lgt02_*.png`), then it quits.

## Indoor light (LGT-08)

`ihl::evaluateInterior(InteriorConfig, LightState outdoor, InteriorInput)` in
`Libs/Lighting/Public/ItsHistoryLighting/Interior.h` lights one room at one
moment. It is stateless and deterministic like `evaluate()`; per-house
variation hashes the world seed, played day and house id (never `World::rng`).

- **In**: room kind (`kitchen`, `living`, `dining`, `bedroom`, `bath`, `hall`
  (= Interiors' `landing`), `basement`, `back_room`, `workplace`, `classroom`),
  occupied, asleep, window azimuth (the way the glass faces *out*, degrees
  clockwise from north, like `sunAzimuthDeg`), window size 0..1, upkeep 0..1.
- **Out**: daylight through the window and its colour, a sun patch 0..1 when the
  sun is up and in front of the glass, bounce light, practical lamps (tungsten
  `#FFC98A`; some kitchens, baths and basements and most workplaces and
  classrooms have a cool tube `#F2F5FF`), lamp candela and flicker (run-down
  homes are dimmer and flicker some nights), the TV's `#9CC8FF` glow (living
  rooms, 18:00 to 23:30, someone awake, most evenings), the window's emissive
  and colour seen from the street, and an indoor exposure hint (EV).
- **Only occupied homes light up**: an empty room has no lamps, TV or lit
  window. Lamps come on when it's dim inside or night outside; bedtime turns
  them off, except a hall light left on some nights.
- Tunables: `Data/Lighting/interior.json` (generated; a test byte-compares it
  with the C++ defaults). Look at a room through a day with
  `its_history_lighting_interior_proto --interior --room kitchen --window 90 --season 3`;
  regenerate the data with `--dump-interior > Data/Lighting/interior.json`.
- **Interiors provides** per room: its kind, the window's outward azimuth (house
  A's front windows face -Y, so 180; its east windows 90), and a window size
  (0 for a windowless basement). Rooms with two windows can be evaluated per
  window. The sim provides occupied, asleep, upkeep and the house id.

## In Unreal: water, rooms and the sim's weather (LGT-11)

`AIHLightingAtmosphere` now also:
- **`GetWaterState()`** returns `FIHWaterState` (the Falls and the river, from `water.json`),
  refreshed every `WaterRefreshSeconds` (1 s real time). Town's water material, VFX's Falls
  Niagara and Audio's Falls loop read it.
- **`EvaluateRoomLight(RoomKind, bOccupied, bAsleep, WindowAzimuthDeg, WindowSize, Upkeep, HouseId)`**
  returns `FIHRoomLight` for one room through one window, now (from `interior.json`). Feed it
  Interiors' `Data/Interiors/windows.csv` (use `AIHInteriorActor::GetWindows()` WorldAzimuth, which accounts for the actor's yaw; size).
- **Town's water (LGT-13)**: every water update is also pushed into Town's
  `/Game/ItsHistory/Town/Materials/MPC_ITH_Water` (TWN-13): scalars RiverLevel, RiverSpeed,
  Turbidity, Ripple, RiverIce, FallsFlow, FallsIce, Icicles and vector Tint (linear). Missing
  collection = logged once, water keeps Town's defaults.
- **`SetSimWeather(bStorm, bFlood)`**: Slice passes the sim's storm/flood state here once the sim
  records them (SIM-25); both stay false until then.

## Season and night grade (LGT-12)

`LightState` carries a light colour grade on top of the per-life grade: `gradeShadowGain`
and `gradeShadowSat` (moonlit blue, less colourful shadows at night), `gradeHighlightGain`
(each season's highlight warmth: spring fresh, summer warm, autumn amber, winter cool, times
a golden-hour warmth when the sun is low on a clear evening) and `gradeMidSat` (winter muted,
autumn rich, a little less under heavy cloud). Tunables: `seasons[].gradeHighlight` /
`gradeMidSat` and the `"grade"` object in lighting.json (gains are `[r, g, b]`, 1 = neutral).
`AIHLightingAtmosphere` writes them to its post-process as ColorGainShadows,
ColorSaturationShadows, ColorSaturationMidtones and ColorGainHighlights only; the life grade
(AIHAtmosphere: overall saturation, contrast, tint, white balance, LUT) is never touched.

## Clouds follow the weather (LGT-14)

`AIHLightingAtmosphere` makes a dynamic instance of the sky's cloud material (the engine's
`m_SimpleVolumetricCloud_Inst`) and drives `Cloud_GlobalCoverage`, `Cloud_GlobalDensity`,
`Cloud_AlbedoColor` and `StormClouds` from `LightState.cloudCoverageParam`, `cloudDensityParam`,
`cloudAlbedo` and `cloudStorm`: clear days show scattered cloud, overcast a full deck, rain and
snow greyer cloud, storms towering. Tunables: `"clouds"` in lighting.json. Parameter names come
from `ith_lgt_cloudprobe.py` (runner `run_script`, read-only).

## Night lights (LGT-06)

`Libs/Lighting/NightLights.h`, tuned in `Data/Lighting/nightlights.json`
(`its_history_nightlights_proto --dump-config`, `--evening` prints lamps and houses hour by hour).

- **Street lamps** (`evaluateStreetLamp`, UE `EvaluateStreetLamp` / `EvaluateStreetLamps`): every lamp
  has its own photocell threshold on `LightState.streetLights`, so they come on one by one. In the
  evening a lamp strikes dim and pinkish (`strikeColor`) and warms to sodium; at dawn it just goes out.
  Run-down streets (upkeep 0) have ~30% dead lamps and ~15% cycling on and off (`bCycling`,
  `CyclePeriodSec`: the engine fades them), held for a year of seasons. Output: level, colour,
  candela, globe emissive.
- **Houses from the street** (`evaluateHouseWindows`, UE `EvaluateHouseWindows` + `IsHouseWindowLit`):
  built on the LGT-08 room model, so a lit window outside matches the room inside. Occupied and awake:
  35-80% of windows lit (per house and night), TV blue share in the evening; asleep: only a hall
  light left on; empty: dark. Porch lights: often left on while the house is empty, some
  switched off at bedtime, 15% yellow bug bulbs, burnt out in run-down houses.
- Who calls it (LGT-17): `AIHTownDirector::UpdateLamps` evaluates every globe (LampId = globe index)
  each frame with the town's upkeep and animates cycling lamps. `UIHNightLightsSubsystem` (Lighting)
  refreshes every house twice a second: who's home from NPC life's `GetHouseStates` (guard
  `IHL_NPC_HOUSE_STATES` in Build.cs, by the exact text `void GetHouseStates(TArray<FIHNpcHouseState>& Out)`
  and `struct ITSHISTORYNPC_API FIHNpcHouseState`; else residents and the clock), the player's home
  counted as lived in, window glass through World's custom data (3 driven, 4 glow, 5..7 RGB on
  "Window" instances, written only on change) and a porch point light at the front door.
  Houses Interiors dresses call `SetHouseLitByInteriors(HouseId, true)` and light themselves.
## Per-life grade (LGT-16)

The colour grade for a whole life is keyed by the years between lives, not the calendar year.
World art owns the bands in `Data/World/grades.json` (2-14 Clear Day, 15-40 Sunprint,
41-60 Tape Glow, 61-80 Goldleaf; first life = Clear Day; run-down town desaturates up to 25%;
Echo = the time-skip/memory grade). `Libs/Lighting` reads it (`LifeGrades.h`:
`loadLifeGrades`, `lifeGradeIndex`; gaps outside every band take the nearest band).

In Unreal, `AIHLightingAtmosphere::ApplyLifeGrades()` runs at BeginPlay: it copies the
atmosphere's `UIHEraLook`, fills `GapGrades` (one per band, LUT
`/Game/ItsHistory/World/LUTs/T_LUT_ITH_<id>`, grain and vignette from the json, saturation,
contrast and white temp neutral because the colour is baked into the LUT), `FirstLifeGrade`,
`UpkeepDesaturation` and `TimeSkipGrade` (Echo amber tint), so `UIHEraLook::GradeForLife`
picks the band from the gap instead of `GradeForYear`. A look asset that already has
`GapGrades` is left alone. Missing LUT assets log a warning (run World's
`ith_import_luts.py`). Build.cs stages grades.json into `Content/ItsHistory/Core/Data/World`.

Proof: `-ihlightproof -ihgapproof` shoots summer noon under the grade for gaps of 10, 30, 50 and
70 years (`lgt16_gap*.png`) through `PreviewLifeGrade(Gap)` (a negative gap restores the real bands).

## Seasons inside a played day (LGT-18)

Gameplay's GPL-14 makes one played day a whole year (`VisualDaySimDays` 364): spring at dawn,
summer by day, autumn at dusk, winter at night. Lighting no longer keys the season on the
played day. `Input::seasonPos` = seasons since founding, `(FIHDate::SimDay + SimDayAlpha) / 91`,
drives the season, the weather roll (one per season segment), the blend into the next season
(the last `seasonBlendHours` of each segment's virtual day) and the ground; the fraction maps onto
the segment's 24 virtual hours. The sun still follows the clock, under the blended season's path.
With 91 sim days per played day this is exactly the old behaviour (tested bit for bit).
Pinned shots (`SetLightOverride` with a season) keep the old keying; the death and time-skip
beats hold the current segment. `weatherDayOf(Input)` gives the segment (water history uses it).

## Cards

LGT-01 Wren Street at dawn, noon, dusk in 4 seasons · LGT-02 daily weather ·
LGT-03 UE lighting actor · LGT-04 wet and snow surfaces · LGT-05 the Falls
water and mist · LGT-06 night lights · LGT-09 storms and floods from the sim ·
LGT-08 indoor light · LGT-10 edge-input fixes · LGT-11 Unreal glue for water,
rooms and sim weather · LGT-12 season and night grade · LGT-13 water into Town's MPC ·
LGT-14 clouds follow the weather · LGT-15 room light cost and aliases ·
LGT-16 per-life grade from years between lives · LGT-17 night lights wired into the town · LGT-18 seasons inside a played day.

## Open

- Values are tuned on paper; re-tune by eye from the first PC shots.
