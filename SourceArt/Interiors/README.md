# Interiors and set dressing (INT)

*It's History*, a game by **Apoth/TP**. Studio rules: [Docs/STUDIOS.md](../../Docs/STUDIOS.md).

House interiors and dense, lived-in props whose clutter tells each life's story and ages with Wear.
Read [Docs/Interiors.md](Docs/Interiors.md) first.

| Folder | What |
|---|---|
| `Data/Interiors/` | rooms, hand-dressed slots, props, story clutter, records, Wear looks, tuning (CSV); `proof/` = the dresser's output for INT-01 |
| `Libs/Interiors/` | the dresser: plain C++17, deterministic, under the sim's rules; tests and the `its_history_interiors_dress` tool |
| `SourceArt/Interiors/Editor/` | Unreal editor scripts (`ith_int_blockout.py`, run by `Game/Scripts/ith_int_house.py`) |
| `SourceArt/Interiors/Tools/` | `plan_svg.py` (top-down plans from the proof JSON) and the scripts' tests |
| `SourceArt/Interiors/Docs/` | the interiors bible and the plan of the three looks |
| `Game/Content/ItsHistory/Interiors/` | Unreal assets (made by the scripts) |
| `Game/Source/ItsHistoryInteriors/` | the runtime module, from INT-03 (built with Slice) |

Commands (from the repo root):

```
cmake -S Libs/Interiors -B build-int && cmake --build build-int -j && ctest --test-dir build-int
./build-int/its_history_interiors_dress                                   # read the three looks
./build-int/its_history_interiors_dress --write Data/Interiors/proof      # after any Data/Interiors change
python3 SourceArt/Interiors/Tools/plan_svg.py SourceArt/Interiors/Docs/house_a_looks.svg
```

`ctest` fails when `Data/Interiors/proof/` is stale, so the files Unreal reads always match the data.
