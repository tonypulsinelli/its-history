# Asks of Slice for INT-03 (ItsHistoryInteriors)

Interiors can't edit `Game/` outside its own module, so registering the module is a patch
for Slice to apply, as Build did with `SourceArt/Build/Slice/register-build-module.patch`.

```
git apply SourceArt/Interiors/Slice/register-interiors-module.patch
```

It does these things:

1. `Game/ItsHistory.uproject`: adds the `ItsHistoryInteriors` runtime module (Default phase,
   after `ItsHistoryBuild`, which it reads for placed furniture).
2. `ItsHistory.Target.cs` and `ItsHistoryEditor.Target.cs`: add it to `ExtraModuleNames`,
   after `ItsHistoryBuild`.
3. Data staging: nothing here. Slice's #185 (SLC-14) already adds "Interiors" to the staging list in
   `Game/Source/ItsHistory/ItsHistory.Build.cs`, which copies `Data/Interiors` (`*.csv`, `*.json`) into
   `Content/ItsHistory/Core/Data/Interiors/`. The subsystem reads that copy first and falls back to
   the repo's `Data/Interiors`. Apply this patch after #185.
4. Nothing for cooking: `DefaultGame.ini` already always cooks `/Game/ItsHistory`, so the
   `SM_INT_*` prop meshes, which are loaded by path, are packaged.

Nothing else in `Game/` changes. No map edits: `UIHInteriorsSubsystem` is a world subsystem that
finds the `AIHBuildingActor`s the town director spawns and attaches one `AIHInteriorActor` to each house.

## First PC build: what to check

- The module compiles on MSVC (no exceptions, no RTTI, Precise FP; library files through
  `Private/Lib/Int_*.cpp`, like Build's). Commit any new `Int_*.cpp` wrapper UBT writes.
- Log at start: `LogItsHistoryInteriors: Interiors data from .../Interiors: N rooms, ...`.
- In PIE, each house on Wren Street has an interior child actor (labelled `IHInterior_<id>` in the editor); with INT-02 meshes
  missing it shows grey cubes in the INT-01 layout. `FallbackCubes` on the actor says how many.
- The same seed and life give the same `InteriorHash` per house on every run (and the same as
  the Linux check, once one is wired into a runner script).
- After a death and time-skip the houses re-dress (dust sheets, lamps out in empty houses).
- `GetReadableRecordsInHouse(<the player's home>)` lists the family's records.

## INT-07 proof run (`-ihintproof`) and the no-Lighting build

Full description: `SourceArt/Interiors/Docs/Interiors.md`, "Proof run (`-ihintproof`)".

```
ItsHistory.exe /Engine/Maps/Entry -game -ihintproof -ihseed=1 -ResX=1920 -ResY=1080 -windowed [-ihshotsdir=<dir>]
```

Works like Lighting's `-ihlightproof` (don't pass both): waits for the `Living` phase and the dressed
interiors, pauses the sim, then shoots House A (the player's home if it is a `house_a`) and the storefront,
a `street` view of the front and a `living` view inside (`living` / `up_living`), at 12, 19.5, 21.5 and 23.5
(Lighting's override, season 1, clear), each occupied and vacant (`AIHInteriorActor::ForceOccupied`).
PNGs go to `Saved/IntProof/<building>_<view>_<HHMM>_<occ|vac>.png` (or `-ihshotsdir`). 32 shots, about
2.5 minutes after the town is up, then it quits on its own.

Grep the log for `IH_INTPROOF`:

```
IH_INTPROOF_START dir=<dir> IHI_LIGHTING=<0|1>
IH_INTPROOF_BUILDING house_a id=<id> playerHome=<0|1> hash=<InteriorHash>
IH_INTPROOF_BUILDING storefront id=<id> name=<sim name> hash=<InteriorHash>
IH_INTPROOF_PLAN 32 shots, seed 1, lighting=1
IH_INTPROOF building=house_a view=street hour=12.00 occ=occ fromLighting=1 lampLights=<n> windowLights=<n> glass=<sum> room=living roomOcc=1 roomAsleep=0 roomLamps=<0..1> skyHour=12.00 id=<id> file=<dir>/house_a_street_1200_occ.png
... (32 lines starting "IH_INTPROOF building=", one per shot; also "IH_SHOT <name> <path>" each)
IH_INTPROOF_DONE 32
```

A missing building logs `IH_INTPROOF_SKIP house_a: ...` or `IH_INTPROOF_SKIP storefront: ...` and the
count drops by 16. Pass: `IH_INTPROOF_DONE 32`, every shot line `fromLighting=1` and `skyHour` = `hour`,
vacant shots `roomOcc=0`, evening occupied shots `lampLights` > 0 and `glass` > 0 (23.30 may be dark if
`roomAsleep=1`: the household went to bed).

**The no-Lighting build:** set `IHI_NO_LIGHTING=1` in the environment before building (UBT: add
`-NoUBTMakefiles` when you flip it). The Build.cs prints `ItsHistoryInteriors: IHI_NO_LIGHTING=1, building
with IHI_LIGHTING=0` and the module compiles with no ItsHistoryLighting dependency. The same proof run then logs
`IH_INTPROOF_START dir=<dir> IHI_LIGHTING=0`, `IH_INTPROOF_NOLIGHTING built without ItsHistoryLighting
(IHI_LIGHTING=0): shots at the current hour, no occupancy override`, one shot per view at the current hour
(`<building>_<view>_<HHMM>_cur`, `occ=cur fromLighting=0`) and `IH_INTPROOF_DONE 4`.

## INT-08: window glow, porch lights, the hand-off with Lighting

Full description: `SourceArt/Interiors/Docs/Interiors.md`, "INT-08 Window glow and porches". Nothing to apply:
no patch, no `Game/` edits outside `ItsHistoryInteriors`. New: `Data/Interiors/doors.csv` (staged with the other
CSVs by #185's "Interiors" entry) and the library file `Libs/Interiors/Private/Exterior.cpp`, whose wrapper
`Private/Lib/Int_Exterior.cpp` is committed.

UBT prints `ItsHistoryInteriors: IHI_LIGHTING=1 IHI_BUILD_PIECES=<0|1> IHI_WINDOW_GLOW=1 IHI_HOUSE_WINDOWS=1 IHI_NIGHT_LIGHTS=<0|1>`.
`IHI_NIGHT_LIGHTS` turns 1 by itself once Lighting's PR #284 (`UIHNightLightsSubsystem`) is on main; rebuild
with `-NoUBTMakefiles` (or touch the Build.cs) after that merge so UBT re-reads the headers.

What to check on the PC build:

- It compiles on MSVC with each combination you can reach: today's main (`IHI_NIGHT_LIGHTS=0`), main + #284
  (`=1`), and `IHI_NO_LIGHTING=1` (all of `IHI_LIGHTING`, `IHI_HOUSE_WINDOWS`, `IHI_NIGHT_LIGHTS` 0).
- Log at start: `Interiors data from ...: N rooms, ..., 52 windows, 10 doors.` and no `doors.csv:` warning.
- In PIE at night, per dressed house once: `Building <id> (<recipe>): window glow found World's glass for <n>
  of <total> windows (<m> missed).` Expect 0 matched for now (Interiors.md "Known limit": World's house
  windows are plain components with corner pivots); report the numbers so World/Slice can size the fix.
- Porch lights: at dusk a warm point light 40 cm out and 230 cm up at the front door of some houses
  (`IHInterior_<id>` > `Porch...` components); none at noon. `GetDoors()` on an interior lists its doors.
- With #284: dressed houses' porches are lit once (ours), not twice; after a new run or a time-skip the
  houses are still lit (each is claimed again).
- `-ihintproof`: street lines end with `glassMatched=<n>/<total> porch=<candela>`; `IH_INTPROOF_START` shows
  the three new defines. The 32/4 shot counts are unchanged.
