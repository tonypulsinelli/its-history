# Audio studio

*It's History*, a game by **Apoth/TP**.

- Audio bible (direction, motif, adaptive score, stingers, ambience, UI, UE5 plan): [`SourceArt/Audio/AUDIO_BIBLE.md`](../../SourceArt/Audio/AUDIO_BIBLE.md)
- Playable sketch: [`SourceArt/Audio/Demo/index.html`](../../SourceArt/Audio/Demo/index.html) (open in a browser)
- Sound list: [`SourceArt/Audio/Data/sfx_list.csv`](../../SourceArt/Audio/Data/sfx_list.csv)
- Parameter contract for Slice: [`SourceArt/Audio/Data/audio_params.json`](../../SourceArt/Audio/Data/audio_params.json)
- Engine-independent C++ rules (motif per life, mood choice, ambience mix) with tests: `SourceArt/Audio/Core`, `SourceArt/Audio/Tests`
- Licences: [`SourceArt/Audio/LICENSES.md`](../../SourceArt/Audio/LICENSES.md)

Build and test the audio core:

```
cmake -S SourceArt/Audio -B build/audio && cmake --build build/audio && ./build/audio/its_history_audio_tests
```

Hand-offs: Slice adopts `SourceArt/Audio/Core` into `Game/Source/` (it has no engine headers and no RNG) and owns `UIHAudioDirectorSubsystem`. Audio builds MetaSound assets in `Game/Content/ItsHistory/Audio/`. Audio never draws from the sim's `World::rng`.
