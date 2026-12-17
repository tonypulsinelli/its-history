# Town (level design) — It's History, a game by Apoth/TP

Start with [Docs/TownPlan.md](Docs/TownPlan.md).

| Folder | What |
|---|---|
| `../../Data/Town/` | The contract. `town_plan.json` is hand-written; `lots.json`, `roads.json`, `levels.json`, `landmarks.json`, `street_dressing.json`, `yard_dressing.json`, `wild.json` are generated |
| `Tools/` | `towngen.py` (plan -> lots, roads, levels, heightmap, SVG), `townmesh.py` (streets and water .glb), `landmarks.py` (landmark blockouts .glb + landmarks.json anchors), `districts.py` (one blockout .glb per district level), `kitdress.py` (district shops, garages, sheds, hedges and St. Agnes from World's kit -> Data/Town/kit_buildings.json), `streetdress.py` / `yards.py` / `wild.py` (street furniture, yards, woods and fields: run in that order) and tests |
| `Editor/` | Unreal editor scripts run by `Game/Scripts/ith_town_*.py`: terrain, streets and water, the water material (MPC_ITH_Water), landmarks, districts (with `ith_town_kit.py`, the kit buildings as HISM actors), dressing |
| `Preview/` | `town_plan.svg`, the top-down plan (regenerate with `--svg`) |
| `Docs/` | The town plan |

```sh
python3 SourceArt/Town/Tools/towngen.py && python3 -m unittest discover SourceArt/Town/Tools/tests
```
