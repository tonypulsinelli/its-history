# World art (It's History, a game by Apoth/TP)

Start with [Docs/ArtBible.md](Docs/ArtBible.md).

| Folder | What |
|---|---|
| `../../Data/World/` | The contract (runtime JSON, read by the game and these tools): `art_tokens.json` palette, `wear_stages.json`, `grades.json` life grades, `kit.json` modules and recipes, `decay_rules.json` PCG rules, `lighting_presets.json` |
| `Docs/` | Art bible, building kit, master materials, decay dressing |
| `Tools/` | `kitgen.py` placeholder meshes (.glb), `lutgen.py` grade LUTs, `kitpreview.py`, tests |
| `Editor/` | Unreal Editor Python: import kit, make material instances, import LUTs, set Wear |
| `Preview/` | Interactive look-dev page: `build.py` inlines `Data/World/` into `template.html` -> `index.html` |

```sh
python3 SourceArt/World/Tools/kitgen.py && python3 SourceArt/World/Tools/lutgen.py
python3 -m unittest discover SourceArt/World/Tools/tests
python3 SourceArt/World/Preview/build.py --check
```
Generated files go to `Generated/` (gitignored).

In Unreal: `Game/Scripts/ith_world_house.py` (run by the PC runner) runs the tools and editor scripts and builds `/Game/ItsHistory/World/Buildings/BP_ITH_House_A` for the Wear proof.
