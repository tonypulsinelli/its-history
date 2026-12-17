# Unreal localization pipeline (target "Game")

*It's History*, a game by **Apoth/TP**. Owner: Localization studio (LOC); `Game/` files reviewed and run by Slice.
Status: **in Game/ since LOC-06 (PR, Slice OK 17 Dec); first PC run pending.**

## Where the files live

| File | What |
|---|---|
| `Game/Config/Localization/Game_*.ini` | The eight target configs the Localization Dashboard writes (gather, export, import, compile, reports, three dialogue steps kept for completeness). Cultures: en (native), en-XA (pseudo), es (placeholder). |
| `Game/Config/DefaultEditor.ini` | Registers target "Game" in the Dashboard (`[/Script/Localization.LocalizationSettings] GameTargetsSettings`). |
| `Game/Config/DefaultGame.ini` | `[Internationalization] LocalizationPaths`, `InternationalizationPreset=All`, `CulturesToStage` en, en-XA, es. |
| `Game/Scripts/ith_loc_pipeline.py` | The whole pipeline in one script (`--steps`, `--dry-run`). |
| `Game/Scripts/ith_loc_<step>.py` | One runner entry per step, so each is one runner step: `ith_loc_sync`, `ith_loc_gather`, `ith_loc_export`, `ith_loc_pseudo`, `ith_loc_placeholder`, `ith_loc_import`, `ith_loc_compile`, `ith_loc_reports`. Each prints `IH_LOC_GATHER=OK/FAIL` and writes `ith_loc_<step>.json` to `%ITH_RUNNER_OUT%`. |

These are `.ini` and runner-entry changes: Gate 1 (Checker plus a clean PC run).

Runner job for a full localize pass (logs\scripts\<job>.txt, one name per line, in this order):
`ith_loc_sync`, `ith_loc_gather`, `ith_loc_export`, `ith_loc_pseudo`, `ith_loc_placeholder`, `ith_loc_import`,
`ith_loc_compile`, `ith_loc_reports`.

**Spanish placeholder (es).** The `placeholder` step fills every *empty* `msgstr` in `es/Game.po` with
`"[ES] " + English`. No machine translation, and a real translation is never overwritten. It proves the culture
switch, staging and fonts before translators start: launch with `-culture=es` and every localized string should
start with `[ES]`; any line without it is hard-coded English (file it against the owning studio). Remove `es` from
`PLACEHOLDER_CULTURES` in `ith_loc_pipeline.py` when real Spanish arrives, and clear the imported `[ES]` lines
from `es/Game.po` first: once imported they look like translations, so `only_empty` won't touch them.
A failed step raises `RuntimeError` inside the editor, so the runner records the job as failed.

## The pipeline, end to end

```
Data/Narrative/*.json ─┐  Tools/Localization (Python)        Data/Localization/StringTables/*.csv
Libs/UI, Sim English ──┘  extraction + checks  ─────────────►  (Key,SourceString,Comment,MaxChars)
                                                                        │ Build.cs NonUFS copy, or `sync` step
                                                                        ▼
Game/Source/**/*.cpp  (LOCTEXT / NSLOCTEXT / LOCTABLE_FROMFILE_GAME)    Content/ItsHistory/Core/Data/Localization/StringTables/*.csv
Content/ItsHistory/** (UMG, Blueprints, data assets: FText properties)  │
        │                                                               │
        └──────────── gather (Game_Gather.ini) ◄────────────────────────┘
                         │  Content/Localization/Game/Game.manifest + <culture>/Game.archive
                         ▼
                      export (Game_Export.ini) ──► Content/Localization/Game/<culture>/Game.po ──► translators / LOC tools
                         │                                        en-XA/Game.po filled by LOC's pseudo function
                         ▼
                      import (Game_Import.ini) ◄── translated .po
                         ▼
                      compile (Game_Compile.ini) ──► <culture>/Game.locres  (loaded at runtime from
                         ▼                            [Internationalization] LocalizationPaths)
                      reports (Game_GenerateReports.ini) ──► Game.csv word counts, Game_Conflicts.txt
```

Each step is one run of the GatherText commandlet with one config:

```
UnrealEditor-Cmd.exe <repo>/Game/ItsHistory.uproject -run=GatherText -config=<repo>/Game/Config/Localization/Game_Gather.ini
    -SCCProvider=None -Unattended -LogLocalizationConflicts -NoShaderCompile -nullrhi -abslog=<log>
```

`ith_loc_pipeline.py` runs `sync, gather, export, pseudo, placeholder, import, compile, reports` in order, stops at the first
failure, writes a JSON summary (per step: exit code, seconds, warning and error counts, first errors, log path;
plus the conflict report's size) and prints `IH_LOC_GATHER=OK <n> steps` or `IH_LOC_GATHER=FAIL <step>: <reason>`.
`--dry-run` prints the command lines and runs nothing (works in containers). `--steps gather,reports` runs a subset.
Inside the editor (runner `run_script`) the commandlet runs as a child process, which is what the
Localization Dashboard itself does; one PC job, so it goes through Slice's queue like any other.

Source of truth: the CSVs and the `.po` files. `Content/Localization/Game/` (manifest, archives, `.po`, `.locres`)
is regenerated by the commandlets. Proposal for Slice/Ops: commit the `.po` files per culture (text, diffable),
gitignore `*.locres`, `*.manifest`, `*.archive` and build them on the PC, the same as the staged data copies.

## String tables: one approach

**Recommended: register the CSVs from C++ with `LOCTABLE_FROMFILE_GAME`, not as String Table assets.**

```cpp
// In one module's StartupModule (Slice or UI; the code that reads it must run after this):
LOCTABLE_FROMFILE_GAME("ItsHistory.Narrative_LifeEvents", "ItsHistory.Narrative_LifeEvents",
                       "ItsHistory/Core/Data/Localization/StringTables/Narrative_LifeEvents.csv");
// ... one line per table; then FText::FromStringTable("ItsHistory.Narrative_LifeEvents", Key)
```

Why:
1. **The CSV stays the only source.** Tools/Localization writes it deterministically; nobody re-imports a
   binary `.uasset` after each extraction, so no PC job per narrative edit and no LFS churn against the
   free 1 GiB quota (`LFS-QUOTA` in Tools/Pipeline).
2. **Diffable, reviewable, testable in containers.** `local-ci.sh` can check the exact file the game loads.
3. **Staging already exists.** `ItsHistory.Build.cs` copies `Data/<Studio>/*.csv` into
   `Content/ItsHistory/Core/Data/<Studio>/` (NonUFS, staged by `DirectoriesToAlwaysStageAsNonUFS`). Slice adds
   `"Localization"` to its studio list. Epic: "CSV string tables aren't staged automatically", so this matters.
4. **Gathered from source.** The gather step's `GatherTextFromSource` has a descriptor for the
   string-table-from-file macros (`UGatherTextFromSourceCommandlet::FStringTableFromFileMacroDescriptor`,
   constructed with a root path), so the CSV rows enter the manifest without an asset.
   UNVERIFIED: that it reads the rows of the CSV at the macro's path (the API page has no prose); the first
   PC gather proves it. If it doesn't, fall back to assets (below) for the affected tables.
5. **Same id everywhere.** Table id `ItsHistory.<stem>` and keys are LOC's contract; the C++ formatter in
   `Libs/Localization` uses the same ids outside the engine.

Costs: the macro needs a literal path per table, so a new table is a one-line code change (Slice/UI module).
The CSV must exist at gather time (the `sync` step copies it). Blueprint and UMG pick string tables by id; a
code-registered table is available to them at runtime, but the editor's string-table picker may list only
asset tables (UNVERIFIED). UI builds its widgets in C++ (code-first), so that limit doesn't bite today.

Fallback (if 4 fails, or UI wants tables in the designer): import each CSV as a String Table asset under
`Game/Content/ItsHistory/Localization/StringTables/ST_<stem>` (LOC owns that folder), re-imported by a LOC
editor script. Gathered by the assets step (it already includes `Content/ItsHistory/*`). Epic: CSV-backed
tables re-import automatically in the editor when the file changes.

Never both for one table id: two registrations of one id is a conflict.

## Pseudo-localization preview

LOC's pseudo-localization is our own deterministic transform (contract in `Data/Localization/pseudo_vectors.json`,
identical in Python and C++). In UE it is a normal culture:

1. Run the pipeline (`ith_loc_pipeline.py`): export writes `Content/Localization/Game/en-XA/Game.po`, the `pseudo`
   step fills every `msgstr` with `pseudo(msgid)` (`Tools/Localization/loc.py` `pseudo`, tested on a sample .po) (the credit "Apoth/TP" stays verbatim), import and compile
   produce `en-XA/Game.locres`.
2. See it:
   - Editor: Edit > Editor Preferences > General > Region and Language > **Preview Game Language** = en-XA.
     Applies in PIE and standalone-from-editor; Epic says PIE/UMG previews aren't fully accurate, use standalone.
   - Command line: `ItsHistory.exe -culture=en-XA` (or `UnrealEditor.exe <uproject> -game -culture=en-XA`).
   - Console in non-shipping builds: `culture=en-XA`; back with `culture=en`.
3. Engine debug helpers that need no data:
   - `-culture=keys` (or console `culture=keys`): every localized text shows its key. Development/Debug
     and PIE (Epic docs "Debugging Localization Keys").
   - `Slate.LogPaintedText 1`: logs every painted string with its full key (same page).
   - `-LEETIFYUnlocalized`: leetifies text that has no localization (UE4-era forum answer; UNVERIFIED in 5.8).
   - `-LEET`: leetify everything (UNVERIFIED in 5.x; superseded by our own en-XA).
   What our pseudo catches and these don't: text built from `std::string` in Sim/Libs and shown through
   `FText::FromString` stays plain ASCII under en-XA. **Any unaccented English on screen under en-XA is a
   localization bug.** That is the main use of the preview.

**Pseudo culture code.** `en-XA` is ICU's pseudo-accent locale. UNVERIFIED that UE 5.8's ICU data creates it.
Test: console `culture=en-XA`, then check the log for a culture warning and that `FInternationalization`'s
current culture reads en-XA. Fallback: any valid ICU culture we will never ship, e.g. `en-001`; change it in
every `Game_*.ini`, `SupportedCulturesStatistics` and `CulturesToStage` together, and in `PSEUDO_CULTURE` in the script.

Fonts: the pseudo map in `pseudo_vectors.json` only uses accented letters that all four UI fonts
(Big Shoulders Display, Inter, IBM Plex Mono, Caveat) contain; b, m, v, x, q, B, F, M, V, X, Q map to
themselves. So a tofu box under en-XA is a real bug, not a font gap. Font coverage per language is in
`Docs/Studios/localization.md`.

## Adding a culture later (fr, de, es, it, pt-BR, pl, ru, ja, ko, zh-Hans)

In one PR: `CulturesToGenerate` in all eight `Game_*.ini`, `SupportedCulturesStatistics` in the
`GameTargetsSettings` entry, `+CulturesToStage` in DefaultGame.ini, and the font fallback for its script
(ru: Cyrillic is in Inter and Plex Mono but not Big Shoulders or Caveat; ja/ko/zh-Hans: no current font).
Run the pipeline; translators get `<culture>/Game.po`.

## Checks to run on the first PC pass

- Gather log has no `Error:`; `Game_Conflicts.txt` is empty. Known conflict today:
  `ItsHistoryUI,HudAge` has two sources (`IhViewModels.cpp:32` "{0}, age {1}" and `IhScreens.cpp:635`
  "Life {0} · {1}, age {2}"). UI renames one key.
- `Game.manifest` contains the LOCTEXT namespaces `ItsHistoryUI`, `ItsHistory`, `ItsHistoryGameplay` (about 316 keys).
- With `-culture=en-XA` the HUD and notebook show accented text; list every plain-English string you see.

## Sources (checked Dec 2026)

- Dashboard-written UE 5.1 target configs and `[/Script/Localization.LocalizationSettings] +GameTargetsSettings`,
  `[/Script/UnrealEd.ProjectPackagingSettings] CulturesToStage / InternationalizationPreset`:
  github.com/strangergwenn/AstralShipwright (`Config/Localization/*.ini`, `Config/DefaultEditor.ini`, `Config/DefaultGame.ini`)
  and github.com/ProjectBorealis/PBCore (same files).
- GatherText command line (`-run=GatherText -config=...Game_Gather.ini`), UE 5.5: forums.unrealengine.com/t/cannot-gather-text-using-ue-5-5/2143020/8
- `[Internationalization] +LocalizationPaths=%GAMEDIR%Content/Localization/Game`: forums.unrealengine.com/t/localisation-dashboard-missing-data/416486
- Active culture, `-culture=`, console `culture=`, Preview Game Language: dev.epicgames.com/documentation/unreal-engine/managing-the-active-culture-at-runtime
- `-culture=keys`, `Slate.LogPaintedText`: dev.epicgames.com/documentation/unreal-engine/debugging-localization-keys-in-unreal-engine
- String tables, `LOCTABLE_FROMFILE_GAME` (path relative to project Content), CSV format, staging: dev.epicgames.com/documentation/en-us/unreal-engine/using-string-tables-for-text-in-unreal-engine
- `FStringTableFromFileMacroDescriptor`: dev.epicgames.com/documentation/en-us/unreal-engine/API/Editor/UnrealEd/UGatherTextFromSourceCommandlet/FStringTableFrom-
- `-LEETIFYUnlocalized`: forums.unrealengine.com/t/pseudo-l10n/323649

## UNVERIFIED (prove on the first PC run)

1. UE 5.8 still stores game targets in `DefaultEditor.ini` `[/Script/Localization.LocalizationSettings] GameTargetsSettings`.
2. `!GameTargetsSettings=ClearArray` clears the engine default Game entry (instead of the Dashboard's exact-match `-` line).
3. `PathRoot=Project` inside `ExcludePathWildcards` entries.
4. `en-XA` is a valid culture in UE 5.8's ICU data.
5. `GatherTextFromSource` reads CSV rows for `LOCTABLE_FROMFILE_GAME` macros.
6. Code-registered string tables show in the editor's string-table picker.
7. BaseGame.ini already lists `%GAMEDIR%Content/Localization/Game` in 5.8.
8. `InternationalizationPreset` values other than `All`.
9. The Dashboard's extra commandlet flags (`-SCCProvider=None -Unattended -LogLocalizationConflicts`) in 5.8, and `-abslog=`.
10. `-LEET` / `-LEETIFYUnlocalized` in UE 5.8.
11. Wildcard `ExcludePathFilters` starting with `*/` match absolute paths in both gather commandlets.
