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
