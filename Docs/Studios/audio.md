# Audio studio

*It's History*, a game by **Apoth/TP**.

- Audio bible (direction, motif, adaptive score, stingers, ambience, UI, UE5 plan): [`SourceArt/Audio/AUDIO_BIBLE.md`](../../SourceArt/Audio/AUDIO_BIBLE.md)
- Playable sketch: [`SourceArt/Audio/Demo/index.html`](../../SourceArt/Audio/Demo/index.html) (open in a browser)
- Sound list: [`Data/Audio/sfx_list.csv`](../../Data/Audio/sfx_list.csv)
- Parameter contract for Slice: [`Data/Audio/audio_params.json`](../../Data/Audio/audio_params.json)
- Engine-independent C++ rules (motif per life, mood choice, ambience mix) with tests: `Libs/Audio/` (Public, Private, Tests; CI builds and runs it on GCC, Clang and MSVC)
- Slice sound set (AUD-02): list `Data/Audio/slice_manifest.json`; files `SourceArt/Audio/Renders/` (not in git, see its README; copy in the project files at `audio/slice-renders/`); re-render with `node SourceArt/Audio/Tools/render.mjs`; import on the PC with the runner entry `Game/Scripts/ith_audio_import.py` (fills `/Game/ItsHistory/Audio/DA_ITH_AudioSet`)
- Licences: [`SourceArt/Audio/LICENSES.md`](../../SourceArt/Audio/LICENSES.md)

Build and test the audio core:

```
cmake -S Libs/Audio -B build/audio && cmake --build build/audio && ctest --test-dir build/audio --output-on-failure
```

Hand-offs: Slice wraps `Libs/Audio` from `Game/Source/ItsHistoryAudio/` (it has no engine headers and no RNG) and owns `UIHAudioDirectorSubsystem`. Audio builds MetaSound assets in `Game/Content/ItsHistory/Audio/`. Audio never draws from the sim's `World::rng`.
