# Slice sound files (card AUD-02)

The 64 WAV files for the slice are **not committed**: cloud sessions can't reach the Git LFS server, and the repo keeps binaries out of plain git. They are rebuilt exactly (seeded) by:

```
node SourceArt/Audio/Tools/render.mjs
```

which writes `SourceArt/Audio/Renders/<folder>/SW_ITH_<id>.wav` (needs Node and Playwright with Chromium). A rendered copy is kept in the project's shared files at `audio/slice-renders/` for copying to Tony's PC.

`render_report.json` (committed) lists every file with its length, channels, peak and RMS level, so a re-render can be checked against it.

On the PC, with the files in place, run the runner entry `Game/Scripts/ith_audio_import.py`. It imports them to `/Game/ItsHistory/Audio/` and fills `DA_ITH_AudioSet`. Set `ITH_AUDIO_RENDERS` if the files live elsewhere.

All sounds are original (see `../LICENSES.md`). *A game by Apoth/TP.*
