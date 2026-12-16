# UI fonts: sources and licences

Every font here is under the **SIL Open Font License 1.1 (SPDX: OFL-1.1)**. Each
family's licence text is next to its files (`Fonts/<Family>/OFL.txt`).

What the OFL allows for It's History:

- **Commercial use: yes.** The fonts may be used in, and bundled with, a game that is sold.
- **Bundled in the game: yes.** The TTFs (fetched by `SourceArt/UI/Tools/fetch_fonts.py`, sha256-checked against `Fonts/fonts.json`; not stored in git) are imported as Font Face assets
  (`Game/Scripts/ith_ui_widgets.py`) and ship inside the packaged game. The OFL
  only forbids selling the fonts *by themselves*; inside a game is fine.
- Keep the copyright notice and licence with the font files (they are in this
  folder, and the game's credits / third-party notices should list them).
- The files are unmodified (only renamed to `<Family>-<Weight>.ttf`). A modified
  font must not use a Reserved Font Name: IBM Plex Mono reserves "Plex".

| Family | Role in the UI | Weights | Source | Copyright | Licence |
| --- | --- | --- | --- | --- | --- |
| Big Shoulders Display | Titles, the wordmark, big numbers | Regular, Bold, ExtraBold, Black | Static TTFs from https://github.com/googlefonts/big_shoulders (`Big-Shoulders/fonts/ttf/`); licence text from https://github.com/google/fonts/tree/main/ofl/bigshouldersdisplay | 2019 The Big Shoulders Project Authors | OFL-1.1 |
| Inter | All UI text | Regular, Medium, SemiBold, Bold | Static TTFs from the Inter 4.1 release, https://github.com/rsms/inter/releases/tag/v4.1 (`Inter-4.1.zip`, `extras/ttf/`); licence text from https://github.com/google/fonts/tree/main/ofl/inter | 2020 The Inter Project Authors | OFL-1.1 |
| IBM Plex Mono | Records, dates, labels, key caps | Regular, Medium, SemiBold, Bold | https://github.com/google/fonts/tree/main/ofl/ibmplexmono | 2017 IBM Corp., Reserved Font Name "Plex" | OFL-1.1 |
| Caveat | Notebook handwriting only | Regular, Bold | Static TTFs from https://github.com/googlefonts/caveat (`fonts/ttf/`); licence text from https://github.com/google/fonts/tree/main/ofl/caveat | 2014 The Caveat Project Authors | OFL-1.1 |

Static files were chosen over the variable `[wght]` TTFs: Unreal's font cache
renders a variable font at its default instance only (Big Shoulders' default is
Thin), so each weight is its own file.

Fallbacks, in order (`UIhUITheme::MakeFont`): fonts set on `DA_IH_UITheme`, the
composite `F_IH_<Family>` font, the `FF_IH_<Family>_<Weight>` Font Faces, these
TTFs read straight from `SourceArt/UI/Fonts` (editor and development builds
next to the repo), then the engine's Roboto.
