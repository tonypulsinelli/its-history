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
