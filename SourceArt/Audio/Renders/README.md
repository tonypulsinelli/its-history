# Slice sound files (card AUD-02)

The slice's WAV files (114: see `render_report.json`) are **not committed**: cloud sessions can't reach the Git LFS server, and the repo keeps binaries out of plain git. They are rebuilt exactly (seeded) by:

```
node SourceArt/Audio/Tools/render.mjs
```

which writes `SourceArt/Audio/Renders/<folder>/SW_ITH_<id>.wav` (needs Node and Playwright with Chromium). A rendered copy is kept in the project's shared files at `audio/slice-renders/` for copying to Tony's PC.

`render_report.json` (committed) lists every file with its length, channels, peak and RMS level, so a re-render can be checked against it.

On the PC, with the files in place, run the runner entry `Game/Scripts/ith_audio_import.py`. It imports them to `/Game/ItsHistory/Audio/` and fills `DA_ITH_AudioSet`. Set `ITH_AUDIO_RENDERS` if the files live elsewhere.

Two things the import does not do:
- Register the set. `Game/Config/DefaultGame.ini` (Slice-owned) needs `AudioSet=/Game/ItsHistory/Audio/DA_ITH_AudioSet.DA_ITH_AudioSet` under `[/Script/ItsHistorySim.IHSettings]`, or nothing plays.
- Play music and ambience. Today the slice only plays the `Events` map (UI, verbs, facts, phase stingers). `StageMusic`, `AmbienceDay` and `AmbienceNight` are filled but nothing reads them until the audio director (AUD-03) lands. Footsteps and `UI.Click` likewise wait for AUD-03.

All sounds are original (see `../LICENSES.md`). *A game by Apoth/TP.*
