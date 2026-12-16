# Character studio

*It's History*, a game by **Apoth/TP**.

| Path | What |
|---|---|
| `Docs/CHARACTERS.md` | The character bible: direction, two proportion profiles, genetics, aging, MetaHuman pipeline, child bodies |
| `Docs/ANIMATION.md` | Rig strategy and animation pipeline |
| `Docs/WARDROBE.md` | How outfits are picked, palette, garment mesh plan |
| `Data/animations.csv` | 259 animations (117 for the vertical slice) |
| `Data/wardrobe.csv` | 314 garments by slot, era, class, job, age band, season, formality, colours |
| `Appearance/` | Genetics, aging and outfit picking: engine-independent C++17 |
| `LICENSES.md` | Every outside asset and its licence |

## Build and test the appearance library

```
cmake -S SourceArt/Characters/Appearance -B build-characters -DCMAKE_BUILD_TYPE=Release
cmake --build build-characters -j
./build-characters/ihc_tests            # 12 tests; prints the Appearance hash
./build-characters/ihc_tool families 11 6   # JSON families for the style guide boards
./build-characters/ihc_tool person 5 m 40   # one person's look and MetaHuman values
./build-characters/ihc_tool wardrobe 3      # outfits by era x class, and each job's uniform
```

Same rules as the sim core: no exceptions, no RTTI, no `<random>`, no iteration over
unordered containers, `-ffp-contract=off`. GCC and Clang must print the same Appearance hash
(`f1d376d91336a869` today).

This library is not wired into the sim or Unreal yet. The Unreal module that calls it belongs
to the Slice studio (`Game/Source/`), and the sim hook (a genome per birth) to the Sim studio.
