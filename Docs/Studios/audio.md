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

Audio director (AUD-03): module `Game/Source/ItsHistoryAudio/` (Audio code, built with Slice's PC build), class `UIHAudioDirector` (a game-instance subsystem). It plays what `UIHSimSubsystem` doesn't:

- stage music from `UIHAudioSet::StageMusic`, handed over over 6 s when the player's life stage changes; silent while dying and reborn (the stingers carry those beats), softer while paused;
- Wren Street ambience: `AmbienceDay`/`AmbienceNight` (thriving) and Events `Amb.Decayed.Day`/`Amb.Decayed.Night`, equal-power mixed by the clock's hour and by the town (`GetTownUpkeep`, living population: worn buildings or an emptied town pull it to decayed);
- `TimeSkipMusic` during the time-skip, if the set has one (empty today: the `Skip.*` sounds on the cinematic's cues carry it);
- `PlayFootstep(Surface, Location)` for animation notifies (Events `Footstep.<Grass|Concrete|Wood|Gravel>.<1-4>`, no repeats, seeded per run) and `PlayUISound(Event)` for UI code (`UI.Click`).

The rules are `Libs/Audio` `Director.h` (tested on GCC and Clang); the module only applies them. One-shot events stay in `UIHSimSubsystem::PlayEventSound`. Audio never draws from the sim's `World::rng`. The time-skip (AUD-04) plays on the cinematic's `UIHCinematicsSubsystem::OnSkipCue`: `skip.years` starts `Skip.Years` and fades it out to end with the roll (arg ms), `skip.bell` plays `Skip.Bell` (slightly varied pitch per strike), `skip.title` plays `Skip.Title`, `skip.land`/`skip.loop` play `Skip.Land`/`Skip.Loop` once. Without a cinematic in the world, `Skip.Fallback` (the old all-in-one stinger) plays on TimeSkip and `Skip.Land` on Reborn. `Phase.TimeSkip`/`Phase.Reborn` are no longer in the set (the import removes every `eventsNotMapped` key), so nothing doubles. Proof logging: console `ih.audio.log 1` prints `IH_AUDIO <bed gains, cine/years/land state>` under `LogIHAudio` every 2 s. Vehicles (AUD-05): 19 mono sounds in the set under Events keys `VEH_<Family>_Idle/_Drive` (families Car80s, Car90s, CarModern, EV (drive only), Truck, Bus, Bike (`VEH_Bike_Freewheel`)), `VEH_Bus_Brake/_Door`, `VEH_Bike_Bell`, `VEH_Horn_Old/_Modern/_Bus` and `VEH_Rattle` (layer, gain = wear/100). The Vehicles studio's `Data/Vehicles/vehicles.json` (PR #182) names the family per model in `engineSound`. Playback (AUD-07, `IHAudioDirectorVehicles.cpp`): the 8 nearest vehicles within 60 m of the camera from `UIHVehiclesSubsystem::GetAudibleVehicles`, each with idle/drive loops (equal-power by speed 1..6 m/s, pitch 0.8 + speed/25, max 1.6), `VEH_Rattle` from wear (half while standing, full moving, x1.25 braking or pulling away); loops keep playing while the sim is paused, like the street beds, the family's horn on each new honk, bus air brake on braking and doors on stopping (Mode 4); 3D with a code-built attenuation (60 m falloff, low-pass with distance); vehicles fade in and out over 0.75 s. Rules: `iha::vehicleVoice` and friends. Weather (AUD-06): the director reads the Lighting studio's `AIHLightingAtmosphere::GetLightState()` (Rain, Snow, Wind, Wet, Lightning) and binds its `OnLightningStrike` and plays Events `WX_Rain_Light`/`WX_Rain_Heavy` (equal-power by rain), `WX_Wind`, `WX_Drips` (wet street after the rain stops), `WX_Snow` (hush). Rain, snow and strong wind pull the street beds down (never below 35%). Weather beds play at the street's level (half while dying, silent in the time-skip). Each strike while living (at most 4 pending; dropped when the phase leaves Living/Reborn) schedules `WX_Thunder_<Near|Far>_0<1|2>` after distance / 343 m/s, distance deterministic per strike from the run seed (`iha::thunderForStrike`). Rules: `iha::weatherMix`, folded into `bedMix`. Next: MetaSounds.
