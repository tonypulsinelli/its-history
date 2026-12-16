# Town (level design) — It's History, a game by Apoth/TP

Start with [Docs/TownPlan.md](Docs/TownPlan.md).

| Folder | What |
|---|---|
| `../../Data/Town/` | The contract. `town_plan.json` is hand-written; `lots.json`, `roads.json`, `levels.json` are generated |
| `Tools/` | `towngen.py` (plan -> lots, roads, levels, heightmap, SVG) and its tests |
| `Preview/` | `town_plan.svg`, the top-down plan (regenerate with `--svg`) |
| `Docs/` | The town plan |

```sh
python3 SourceArt/Town/Tools/towngen.py && python3 -m unittest discover SourceArt/Town/Tools/tests
```
