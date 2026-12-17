# Interiors and set dressing (INT)

*It's History*, a game by **Apoth/TP**. Studio rules: [Docs/STUDIOS.md](../../Docs/STUDIOS.md).

House interiors and dense, lived-in props whose clutter tells each life's story and ages with Wear.
Read [Docs/Interiors.md](Docs/Interiors.md) first.

| Folder | What |
|---|---|
| `Data/Interiors/` | rooms, hand-dressed slots, props, story clutter, records, Wear looks, tuning (CSV); `storeys.csv` = floor heights per recipe; `recipes.csv` = which recipe dresses which sim building (INT-06); `proof/` = the dresser's output (House A, storefront, diner, school, workshop, town hall, farmhouse) |
| `Libs/Interiors/` | the dresser: plain C++17, deterministic, under the sim's rules; tests and the `its_history_interiors_dress` tool |
| `SourceArt/Interiors/Editor/` | Unreal editor scripts (`ith_int_blockout.py`, run by `Game/Scripts/ith_int_house.py`; `ith_int_import_props.py`, run with propgen and the blockout by `Game/Scripts/ith_int_props.py`) |
| `SourceArt/Interiors/Tools/` | `plan_svg.py` (top-down plans from the proof JSON), `propgen.py` (INT-02: our own `.glb` per prop into `Generated/Meshes/`, gitignored), `prop_sheet.py` (contact sheet of those meshes without Unreal) and the scripts' tests |
| `SourceArt/Interiors/Docs/` | the interiors bible and the plans of each recipe's three looks |
| `Game/Content/ItsHistory/Interiors/` | Unreal assets (made by the scripts) |
| `Game/Source/ItsHistoryInteriors/` | the runtime module, from INT-03 (built with Slice) |

Commands (from the repo root):

```
cmake -S Libs/Interiors -B build-int && cmake --build build-int -j && ctest --test-dir build-int
./build-int/its_history_interiors_dress                                   # read every recipe's looks
./build-int/its_history_interiors_dress --write Data/Interiors/proof      # after any Data/Interiors change
python3 SourceArt/Interiors/Tools/plan_svg.py SourceArt/Interiors/Docs/house_a_looks.svg
for r in storefront diner school workshop town_hall farmhouse; do
  python3 SourceArt/Interiors/Tools/plan_svg.py --recipe $r SourceArt/Interiors/Docs/${r}_looks.svg
done
python3 SourceArt/Interiors/Tools/propgen.py                             # INT-02 meshes + props_manifest.json
python3 SourceArt/Interiors/Tools/prop_sheet.py --out /tmp/props.png     # look at them
```

`ctest` fails when `Data/Interiors/proof/` or a plan in `Docs/` is stale, so the files Unreal reads always match the data.
