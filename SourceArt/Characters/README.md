# Character studio

*It's History*, a game by **Apoth/TP**.

| Path | What |
|---|---|
| `SourceArt/Characters/Docs/CHARACTERS.md` | The character bible: direction, two proportion profiles, genetics, aging, MetaHuman pipeline, child bodies |
| `SourceArt/Characters/Docs/ANIMATION.md` | Rig strategy and animation pipeline |
| `SourceArt/Characters/Docs/WARDROBE.md` | How outfits are picked, palette, garment mesh plan |
| `SourceArt/Characters/LICENSES.md` | Every outside asset and its licence |
| `Libs/Characters/` | Genetics, lineage, aging, MetaHuman mapping and outfit picking: engine-independent C++17 (ships in the game) |
| `Data/Characters/animations.csv` | 259 animations (117 for the vertical slice) |
| `Data/Characters/wardrobe.csv` | 314 garments by slot, era, class, job, age band, season, formality, colours |
| `Data/Characters/body_bands.json` | Child, toddler and baby proportions on the adult MetaHuman skeleton (runtime contract, generated) |
| `Data/Characters/wardrobe_sets.json` | Our garment slots mapped to MetaHuman's built-in clothing and grooms |
| `Data/Characters/cast.json` | The MetaHuman proof cast (generated from `ihc_tool`) |
| `SourceArt/Characters/Editor/` | Unreal Editor scripts: `ith_chr_probe`, `ith_chr_cast`, `ith_chr_import_fab` (Fab .mhpkg clothing import, full editor), `ith_chr_portraits` (PNG portraits, full editor, quits itself) (run via `Game/Scripts/ith_chr_*.py`) |
| `SourceArt/Characters/Tools/` | `body_bands.py`, `make_cast.py` and their tests |

## Build and test the library

```
cmake -S Libs/Characters -B build-characters -DCMAKE_BUILD_TYPE=Release
cmake --build build-characters -j
ctest --test-dir build-characters --output-on-failure   # what CI runs
./build-characters/ihc_tests              # 13 tests; prints the Appearance hash
./build-characters/ihc_tool families 11 6 # JSON families for the style guide boards
./build-characters/ihc_tool person 5 m 40 # one person's look and MetaHuman values
./build-characters/ihc_tool wardrobe 3    # outfits by era x class, and each job's uniform
```

Same rules as the sim core: no exceptions, no RTTI, no `<random>`, no iteration over
unordered containers, `-ffp-contract=off`. GCC and Clang must print the same Appearance hash
(`f1d376d91336a869` today). Who a person is (id, seed, parents) always comes from the sim.

The Unreal module that calls this library belongs to Slice
(`Game/Source/ItsHistoryCharacters/`); the person seed and parent ids come from the Sim.

## Python tools and editor scripts

```
python3 -m unittest discover SourceArt/Characters/Tools/tests   # 49 tests, no Unreal needed
python3 SourceArt/Characters/Tools/body_bands.py [--check]      # regenerate / check body_bands.json
python3 SourceArt/Characters/Tools/make_cast.py build-characters/ihc_tool   # regenerate cast.json
```

The editor scripts need Unreal with the MetaHuman Character plugin; on Tony's PC they run
through the build runner's `run_script` step (`ith_chr_probe`, then `ith_chr_cast`). They
are untested in Unreal until a runner log shows a pass. See `Docs/CHARACTERS.md` section 9.
