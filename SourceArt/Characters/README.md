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

Not wired in yet: the Unreal module that calls this library belongs to Slice
(`Game/Source/ItsHistoryCharacters/`), and the person seed and parent ids come from the Sim.
