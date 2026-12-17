# UI studio

*It's History* — a game by **Apoth/TP**.

Creator: Apoth/TP

The UI for *It's History*: HUD, life overview (people), Notebook,
interaction wheel, death card, time-skip, rebirth card, achievements,
accessibility settings and the build and buy panels. Screen designs (the source for every `WBP_*` below):
**[UI design canvas](https://claude.ai/artifact/HJf9aPYMFVU5Ld8UQ8cbUK)**.

Folder ownership is in [STUDIOS.md](../STUDIOS.md); the Unreal contract is
[INTEGRATION.md](../INTEGRATION.md). The UI studio owns:

| Folder | What it is |
|---|---|
| `Libs/UI/` | Plain C++17 view-model library under the sim core's rules (no engine headers, no exceptions, no RTTI, deterministic). Builds view models from a **const** `ih::World`. Own `CMakeLists.txt`, tested with `ctest`. |
| `Game/Source/ItsHistoryUI/` | UE 5.8 runtime module: CommonUI screens, MVVM view models, the radial menu (Slate), theme data asset, accessibility settings, input, and `UIhUISubsystem`, the UI's door into `ItsHistorySim`. |
| `Game/Content/ItsHistory/UI/` | Widget Blueprints, theme asset, fonts, textures (Git LFS), all made by `Game/Scripts/ith_ui_widgets.py`. |
| `Game/Scripts/ith_ui_widgets.py` | Editor script: imports the fonts, makes `DA_IH_UITheme` and the empty `WBP_*` (section 7a). |
| `SourceArt/UI/` | Fonts (`Fonts/<Family>/`, OFL, Git LFS), `LICENSES.md`, and `Tools/tests` for the editor script. |
| `Docs/Studios/UI.md` | This page. |

```
Libs/UI/
  CMakeLists.txt                 standalone: compiles ../../Sim and ../Build into private static libs
  Public/ItsHistoryUI/           ContentSafety.h LifeLength.h Settings.h Theme.h ViewModels.h
                                 BuildViewModels.h (build and buy panels, section 12)
  Private/                       builders (*.cpp) + UICommon.h; BuildPanels.cpp
  Tests/UICoreTests.cpp          29 tests (TestFramework.h from Tests/, policies from Runner/)
  Tests/BuildPanelTests.cpp      8 tests on the real Data/Build CSVs
Game/Source/ItsHistoryUI/
  ItsHistoryUI.Build.cs          IH_UI_USE_RAW_SIM switch, Libs/UI wrappers
  Public/   ItsHistoryUIModule.h IhUITypes.h IhUISubsystem.h IhUISettings.h IhViewModels.h
            IhActivatableScreen.h IhPrimaryLayout.h IhScreens.h IhRadialMenu.h SIhRadialMenu.h
            IhUITheme.h IhAccessibilitySettings.h IhButton.h IhBuildBuyScreen.h
  Private/  matching .cpp files, IhUIConverters.h/.cpp (Libs/UI <-> UE, module-private)
            IhScreenLayouts.cpp (every screen's code-first layout), IhUIStyle.h/.cpp
            (rounded brushes, palette tones, FIhLayoutBuilder), IhUIConsole.cpp (ih.ui.*)
  Private/Lib/  IhUILibInclude.h + one UILib_<Name>.cpp wrapper per Libs/UI/Private/<Name>.cpp
                and one BuildLib_<Name>.cpp per Libs/Build/Private/<Name>.cpp (section 12)
```

## 1. Building and testing the library

```sh
cmake -S Libs/UI -B build-ui -DCMAKE_BUILD_TYPE=Release
cmake --build build-ui -j
ctest --test-dir build-ui          # or ./build-ui/its_history_ui_tests [name-filter]
```

The library compiles `Sim/Private/*.cpp` itself (into `ItsHistoryUISimCore`)
and `Libs/Build/Private/*.cpp` (into `ItsHistoryUIBuildCore`, for the build and
buy panels, section 12), both with the sim's flags (`-fno-exceptions -fno-rtti
-ffp-contract=off`, or `/GR- /EHs-c- /fp:precise` on MSVC), so it builds
without the root project.
The root build (`cmake -S . -B build`) does not include it.

## 2. What Slice must do (we can't edit these files)

`Game/ItsHistory.uproject`, `Game/Source/*.Target.cs`, `Game/Config/` and
`Game/Source/ItsHistorySim/` belong to Slice. To turn the UI on:

1. **`.uproject` Modules**: add after `ItsHistory`:
   ```json
   { "Name": "ItsHistoryUI", "Type": "Runtime", "LoadingPhase": "Default",
     "AdditionalDependencies": [ "Engine", "CommonUI", "EnhancedInput", "ItsHistorySim", "ItsHistory" ] }
   ```
2. **`.uproject` Plugins**: enable `CommonUI` and `ModelViewViewModel`
   (`EnhancedInput` is already on).
3. **`ItsHistory.Target.cs` and `ItsHistoryEditor.Target.cs`**: add
   `"ItsHistoryUI"` to `ExtraModuleNames`.
4. **`Game/Config/DefaultEngine.ini`** (engine ini: needs Tony's OK):
   `[/Script/Engine.Engine] GameViewportClientClassName=/Script/CommonUI.CommonGameViewportClient`.
   CommonUI routes input through it. Without it screens still draw, but
   back-handling and input modes don't work.
5. Nothing else. The UI finds the sim subsystem and the player controller by
   itself and creates its layout when a run starts (see §4).

Requests to other studios:

- **Sim**: done, `Sim/` now marks its API with `IH_API` (§5). Optional: mark
  `Building::stage` and `Soul::hasAchievement` too; until then the UI keeps
  its own copies (tested equal), see §5. `Docs/SIMULATION.md` names the UE
  module `ItsHistoryCore` / `ITSHISTORYCORE_API`; Slice's module is
  `ItsHistorySim` and defines `IH_API=ITSHISTORYSIM_API`.
- **Slice**: a `UIHSimSubsystem::SetLifePreset(EIHLifePreset)` would be
  cleaner than our `GetMutableDefault<UIHSettings>()->LifePreset = ...` in
  `UIhUISubsystem::StartNewRun` (session only, never saved). **Birth choice**:
  the sim now asks `PlayerAgent::chooseBirth(world, mothers)` when this life's
  omens were all met; Slice's agent should hand `mothers` to the UI (we build
  the screen with `ih::ui::buildRebirth(world, soul, mothers)`, see §5a) and
  return the index the player picks (or -1 for fate). A read-only view of the
  running `SimConfig` (pacing presets, `rebirthChoice.choices`) would let the
  contract path show designer-tuned values. And needs, if the slice grows them.

## 3. The contract we code against

Everything comes from `Game/Source/ItsHistorySim` and `Game/Source/ItsHistory`
on Slice's branch. `UIhUISubsystem` (a `UGameInstanceSubsystem`):

- **Initialize** calls `Collection.InitializeDependency<UIHSimSubsystem>()` and binds
  `OnStepped`, `OnFact`, `OnAchievement`, `OnPhaseChanged`, `OnFocusChanged`,
  `OnVerbDone`, `OnSpeedChanged`, `OnTimeSkipResolved` (dynamic) and
  `OnSimReadyNative` (native; `OnFactNative` too with `IH_UI_USE_RAW_SIM`).
  It never touches `World::onFact` / `World::onAchievement`: those belong to
  `UIHSimSubsystem`.
- **Views**: `GetPlayerLife`, `GetDate`, `GetSpeed`, `GetEffectiveSpeed`,
  `GetPerson`, `GetLivingPeople`, `GetBuilding(s)`, `GetRecord`, `GetNotebook`,
  `GetFocus`, `GetVerbsFor`, `GetLastLife` (from Dying on), `GetLastTimeSkip`.
- **Verbs**: the wheel lists `GetVerbsFor(GetFocus())`. Choosing a wedge calls
  `AIHPlayerController::ChooseVerb(Option)`: the character walks there, the
  town director calls `DoVerb`, and the result comes back through
  `OnVerbDone` (shown on the HUD). We never call `DoVerb` or `PlayerApi`.
  Topics are `EIHVerb::TellFact` options (`FIHVerbOption::Fact`).
- **Time**: speed buttons call `UIHSimSubsystem::SetSpeed` / `TogglePause`.
  Screens with `bPausesGame` (wheel, achievements, settings) pause through
  `SetSpeed(Paused)` and restore the previous speed when the last one closes.
- **HUD hand-off**: the HUD screen calls `SetUIOwnsHud(true)` on activate and
  `false` on deactivate, so Slice's placeholder canvas HUD stops drawing.
- **The time-skip rule**: nothing reads the raw sim while the phase is
  `TimeSkip`. The death card is built when `Dying` starts (the sim is still
  readable then), and with `IH_UI_USE_RAW_SIM` the "before" town snapshot is
  captured at the same moment. The time-skip card is built from
  `FIHTimeSkipView` (plus `GetBuildings()`, a self-guarding view) when
  `OnTimeSkipResolved` fires; the raw-sim summary is built when the phase
  leaves `TimeSkip`.

Life beats and screens (with `bAutoScreens`): `Dying` → `WBP_Death`;
`TimeSkip` → `WBP_TimeSkip` (filled by `OnTimeSkipResolved`); `Reborn` →
`WBP_Rebirth`; `Living` → closes them; `Ended` → `WBP_Death` with the run's
end (Continue starts a new run). Focusing a person, building or record opens
`WBP_Wheel`; clearing the focus closes it, and backing out of the wheel
clears the focus.

## 4. Setup in the editor

*Project Settings > Game > It's History UI* (`UIhUISettings`). Defaults
already point at our content folder, so nothing needs setting once the
assets exist:

| Setting | Default |
|---|---|
| `PrimaryLayoutClass` | `/Game/ItsHistory/UI/Layout/WBP_PrimaryLayout` |
| `HudScreenClass` ... `NewRunScreenClass`, `BuildBuyScreenClass` | `/Game/ItsHistory/UI/Screens/WBP_<Name>` (table below; includes `WBP_Title`, `WBP_NewRun`) |
| `Theme` | `/Game/ItsHistory/UI/Theme/DA_IH_UITheme` |
| `bAutoCreateLayout` | on: layout + HUD for the first local player when a run starts |
| `bAutoScreens` | on: life-beat screens and the wheel open by themselves |
| `bAddInputMappingContext`, `InputMappingPriority` | on, 1 |
| `NearbyRadiusCm` | 1500 (15 m): who the HUD lists as nearby, and the past-life-home echo range (x1.5) |
| `NearbyAtBuildingCm` | 750 (7.5 m): within this of a building's centre you are "at" it, and the people NPC life places inside count as nearby (QA-27) |

**Fallback classes.** A path that doesn't resolve is not an error any more:
the subsystem uses the native C++ class (`UIhPrimaryLayout`, `UIhHudScreen`,
...), each of which builds its designed layout in code. A `WBP_*` wins when it
exists. No theme asset: a code-default `UIhUITheme` is used. So the UI comes
up on a project with no UI content at all, and `SetUIOwnsHud(true)` (Slice's
placeholder HUD stops drawing) is sent only from the HUD's first painted
frame, never before our HUD is on screen.

## 5. The `IH_UI_USE_RAW_SIM` switch

The Libs/UI builders read `ih::Simulation` directly. In a modular (editor)
build they link from this module only if every sim function they call is
exported. **Status (UI-02): they all are.** `Sim/` marks its public API with
`IH_API` (`class IH_API World`, `PlayerApi`, `Simulation`, `Rng`, the
`toString` functions, `realSecondsPerSimDay`, `applyConfigJson`, ...), and
Slice's `ItsHistorySim.Build.cs` (branch `claude/project-thread-nbwmde`)
defines `IH_API=ITSHISTORYSIM_API`. Checked with `nm -C --undefined-only` on
the standalone build: every `ih::` symbol the Libs/UI objects need is one of

| Libs/UI file | sim symbols it needs (all `IH_API`) |
|---|---|
| `UICommon`, `HudPeople`, `TimeSkip`, `Wheel` | `World::opinion`, `contacts`, `closeKin`, `stageOf`, `knows`; `toString(BuildingStage)` |
| `Wheel` | `PlayerApi::befriend`, `insult`, `flirt`, `sabotage`, `tellFact`, `canDiscuss` |
| `Notebook` | `World::knows` |
| `DeathRebirth` | `toString(BuildingStage)` |
| `LifeLength` | `realSecondsPerSimDay(SimConfig, preset)` |
| `ContentSafety`, `Achievements`, `AchievementCatalog`, `Settings`, `Theme` | none |

Two non-exported members used to be called and no longer are:
`Building::stage` (the UI keeps the same thresholds in
`detail::buildingStage`; `ui_building_stage_mirrors_the_sim` keeps them equal)
and `Soul::hasAchievement` (a `std::find`). Everything else the builders use
is inline in the sim headers or plain data.

The default **stays 0** until the module is first compiled on a PC; it can be
flipped as soon as Slice's wrapper with `IH_API=ITSHISTORYSIM_API` is on the
branch being built (it is on `nbwmde`). Not verified here: MSVC dllimport of
`class IH_API World` (std members give C4251 warnings, which the
`THIRD_PARTY_INCLUDES` brackets silence).

- **`IH_UI_USE_RAW_SIM=0` (default).** Only these Libs/UI files are compiled:
  `AchievementCatalog`, `ContentSafety`, `LifeLength` (calls the exported
  `ih::realSecondsPerSimDay`, so it needs Slice's `IH_API` define),
  `Settings`, `Theme`. Every screen is fed from the `IHTypes.h` views. What
  you lose: the crush label (parent, child and sibling come from the views'
  `Mother`/`Father`), the
  full legacy ledger (children living, remembered by, records written,
  headstone), the time-skip's "people you knew" and culture shifts, parents on
  the rebirth card, birth candidates and the choice flags, the epilogue flag,
  whether an omen was read in the Almanac, and the long ink-topic list (the
  contract offers the 3 newest ink facts plus one past-life slip). Omens
  still work (§5a), from text.
- **`IH_UI_USE_RAW_SIM=1`.** All of Libs/UI is compiled and the builders run on
  `UIHSimSubsystem::GetSimulation()` (never during `TimeSkip`), filling the
  gaps above.

### 5a. Omens, pacing and deaths (UI-02)

- **Omens are the sim's.** `ih::Soul::omens` (each an `OmenState`: index into
  `RebirthChoiceConfig::omenPool`, and `met`) are dealt at every birth and
  written in **the Almanac**, a permanent record at the town hall
  (`Soul::almanac`). The UI never invents or edits them (the old
  `PushOmen/FulfillOmen` and the engine `OmenInput` are gone). They show in one
  place, the Notebook's **Omens** tab (`buildOmens`: text, met, and whether
  the character has read them in the Almanac; the hint always names the
  Almanac at the town hall). The birth-choice meter (`buildOmenMeter`, HUD
  and Notebook) is omens met of omens dealt (= `omensPerLife` unless the pool
  ran short), and "Next time, you choose" comes from
  `Soul::rebirthChoiceUnlocked`. The toast is built from the sim's own
  `FactKind::Omen` fact (`HudInput::omenFact`, `buildOmenToast`), never from
  engine text. On the contract path the subsystem reads the newest Almanac
  record (`GetRecordsAt(GetTownHall())`) and the omen facts from `OnFact`,
  through `ih::ui::almanacSigns` / `classifyOmenFact`; a test checks that
  reading against `Soul::omens` over real runs, so a sim wording change fails
  a test instead of emptying the tab. Omen facts never reach the ticker or the
  time-skip headlines.
- **Birth choice.** `RebirthVM::bChoiceUnlocked` (from `RebirthPlan`, while the
  afterlife runs), `bHasChoice` (unlocked and at least one candidate),
  `bChosenByPlayer` (`Soul::lastBirthChosen`). The candidates are the list the
  sim passes to `PlayerAgent::chooseBirth`; `expectingMothers` is only a
  preview.
- **Life length.** `ih::ui::LifeLengthPreset` is now `Brisk / Standard /
  Unhurried`, mirroring `EIHLifePreset` and the sim's `pacing.presets`. Hours,
  the reference life and the default preset all come from `SimConfig::pacing`;
  for a preset `realSecondsPerSimDay` is exactly the sim's
  `ih::realSecondsPerSimDay(cfg, name)`. `lifePresets(cfg)` /
  `UIhUISubsystem::GetLifePresets()` feed the new-run screen. The time-speed
  enum (Paused / Normal / Fast / Ultra) stays the UI's own.
- **Deaths.** `DeathVM` carries `Person::deathKind`, `killedBy` and the town's
  year labels. The cause line is `deathCauseText`: "Killed by Kyle Bell",
  "Car accident, caused by Kyle Bell", "Died in childbirth" as plain, neutral
  text. A **suicide** is shown as "Died by suicide" and nothing more: the
  engine's cause text (which may name a method) is never shown, the
  player's own death fact is rewritten everywhere it appears
  (`withoutSuicideMethod`: Notebook, headlines, ticker), and the death card
  shows a short, calm support line (`CareNote`, `CareText`). On the UE
  contract path, which has no fact actor ids, every sim string the UI shows
  (news, verb results, records read, headstones, stories heard, notebook,
  topics, headlines) goes through `UIhUISubsystem::ShownString`: for each past
  self who died by suicide it rewrites only the exact phrase
  "<name> died (<their cause>) at <their age>" (`withoutSuicideMethodOf`), so
  someone else of the same name, or with another cause or age, is never
  relabelled; and when the text is known by id to be about a person (a
  record's `Subject`) whose `FIHPersonView::DeathKind` is `Suicide`, their
  death phrase loses its cause whatever it says
  (`withoutSuicideMethodIfPresent`). `bEpilogue` says
  the town is living out its last years with nobody left to be born as.
- **Dates** use the town's calendar: "Mar, Year 34" (`World::yearLabel`,
  `FIHDate::YearLabel`).

Flip it with `const bool bUseRawSim` in `ItsHistoryUI.Build.cs`, or set the
environment variable `IH_UI_USE_RAW_SIM=1` before building. Wrappers for
sim-reading files are `#if IH_UI_USE_RAW_SIM` guarded; the Build.cs writes a
wrapper for any new Libs/UI file (add its name to `SimFreeLibSources` if it
calls nothing in the sim: check with `nm -C --undefined-only` on the
standalone build).

## 6. Enhanced Input

Slice's context (`IMC_ItsHistorySlice`, priority 0) owns the camera, click,
the speed keys (Space, 1-4), Esc and Enter. Ours is built in code at
**priority 1**, so it wins where keys overlap:

| Context | Action | Keyboard | Controller | Does |
|---|---|---|---|---|
| `IMC_ItsHistoryUI` (always) | `IA_UI_Notebook` | N | View | toggles `WBP_Notebook` |
| | `IA_UI_LifeOverview` | Tab | Menu | toggles `WBP_People` |
| `IMC_ItsHistoryUI_Wheel` (wheel open) | `IA_UI_WheelConfirm` | Enter, Space | A | chooses the hovered wedge |
| | `IA_UI_WheelCancel` | Esc | B | topics → verbs, or closes the wheel |
| | `IA_UI_WheelStick` | | left stick | picks a wedge by angle |

The mouse picks wedges by angle and clicks; gamepad A/D-pad also work through
Slate. The wheel screen uses input mode **All** so its context reaches
Enhanced Input; the HUD uses **Game**; other menus **Menu** (CommonUI back
handling closes them). Right mouse button is a second wheel cancel.

**Without `CommonGameViewportClient`** (the project's Game Viewport Client
Class is not set to it): CommonUI's action router gets no input, so CommonUI
input configs and back bindings do nothing. The subsystem detects this
(`UIhUISubsystem::IsCommonUIInputRouted`), logs one Warning, adds the layout
to the viewport as usual and handles input itself:

| Top screen | Input mode | Mouse | Focus |
|---|---|---|---|
| HUD only | `FInputModeGameAndUI`, no lock, cursor not hidden on capture | visible | the viewport (the town keeps the keys) |
| a menu / wheel / card | `FInputModeGameAndUI`, no lock | visible | the screen's desired focus target (its main button) |

The HUD deliberately does **not** use `GameOnly`: GameOnly captures the mouse
on click, which would stop clicks reaching the HUD buttons and the people in
the town (Slice's controller uses GameAndUI for the same reason).
Back / Esc comes from a third context, `IMC_ItsHistoryUI_Back` (`IA_UI_Back`:
Esc, gamepad B), added at priority 2 only while a closable screen is open; it
calls `UIhActivatableScreen::RequestBack` on the top one. N, Tab and the wheel
contexts work the same with or without CommonUI. Setting the viewport client
to `CommonGameViewportClient` (Project Settings > Engine > General Settings >
Game Viewport Client Class) switches input modes to CommonUI's own routing.

Back uses CommonUI's binding (`bIsBackHandler`) only when CommonInputSettings
also has a **Default Back Action**: a field on the `UCommonUIInputData`
Blueprint assigned as "Input Data" in Project Settings > Common Input.
(CommonUI's Enhanced Input back action isn't checked yet; set the data table
row too if you use it.) Without one, CommonUI logs "Cannot create action binding
for widget ... no action provided" for every back-handling screen, so the UI
keeps back to itself (`UIhUISubsystem::UsesCommonUIBack`): `IA_UI_Back` while
the HUD has the keys, and the focused screen's own Esc / gamepad B
(`UIhActivatableScreen::NativeOnKeyDown`, which steps back on the top screen
via `RequestBackOnTop`) while a menu holds focus. Menu screens are focusable
themselves, so clicking their empty space doesn't strand the back keys.

## 7. Screens: code-first, Widget Blueprints optional

Every screen is a native class that **builds its designed layout in C++**
(`Private/IhScreenLayouts.cpp`) when its widget tree is empty: the native
class itself, or an empty `WBP_*` from the editor script. A `WBP_*` with its
own designer tree wins; then it may provide any of the names below (all
**BindWidgetOptional** now, so an empty WBP compiles) and the code layout is
skipped. An empty root panel counts as an empty tree. Layouts follow the
[design canvas](https://claude.ai/artifact/HJf9aPYMFVU5Ld8UQ8cbUK): small dark
panels at the edges, 24 px in, the centre left to the town.

| Blueprint (`/Game/ItsHistory/UI/...`) | Parent class | Layer | What the code layout shows | Bound names (all optional) |
|---|---|---|---|---|
| `Layout/WBP_PrimaryLayout` | `UIhPrimaryLayout` | n/a | four full-screen stacks in an overlay | `GameLayer`, `GameMenuLayer`, `MenuLayer`, `ModalLayer` (CommonActivatableWidgetStack) |
| `Screens/WBP_Title` | `UIhTitleScreen` | Menu | left-shaded town; "it's HISTORY" wordmark, "A game by Apoth/TP" under it, menu (Continue with the life line, New run, Achievements n/m, Settings, Quit), key footer | `NewRunButton`, `ContinueButton`, `ContinueInfoText`, `SettingsButton`, `AchievementsButton`, `QuitButton`, `CreatorText` |
| `Screens/WBP_NewRun` | `UIhNewRunScreen` | Menu | "How long is a life?", three pace cards (Brisk / Standard / Unhurried with hours), Begin life, Back | `BriskButton`, `StandardButton`, `UnhurriedButton`, `BeginButton`, `LifeLengthText`, `WarningText` |
| `Screens/WBP_Hud` | `UIhHudScreen` | Game | top left identity (name, life / stage / age, actions left); top right date, weekday and time, town and population, speed buttons II > >> >>> >>>> with keys; nearby list (5, echo ring); amber echo card; bottom left six needs ("—" until the game sends them); top centre omen / achievement / news and verb-result toasts; bottom centre context prompt ("Click  Talk to Rosa Diaz" from the hovered person or building); bottom right N Notebook / Tab People chips | `NameText`, `AgeText`, `DateText`, `TimeText`, `TownText`, `SpeedText`, `ActionsText`, `EchoIndicator`, `PauseButton`, `NormalSpeedButton`, `FastSpeedButton`, `FasterSpeedButton`, `UltraSpeedButton`, `NotebookButton`, `LifeOverviewButton` |
| `Screens/WBP_Wheel` | `UIhWheelScreen` | GameMenu | light veil; the radial menu (480 px) with the person's name, relation and echo in the hub; "Talk about · page n/m" over it in topic mode (More... wedge pages); reason panel and actions left under it; Choose / Back chips | `RadialMenu` (UIhRadialMenu), `TargetNameText`, `RelationText`, `ReasonText`, `ActionsText`, `EchoText`, `ModeText` |
| `Screens/WBP_People` | `UIhPeopleScreen` | GameMenu | right-edge full-height panel: count, a pooled card per person (initial disc, relation and age, closeness bar, echo note) | `CountText`, `PeopleList` (VerticalBox) |
| `Screens/WBP_Notebook` | `UIhNotebookScreen` | GameMenu | paper sheet; tabs Topics / Omens; Topics: ink column ("In ink · this life") and pencil column ("In pencil · another life") of handwritten entries with stamps; Omens: the birth-choice meter and the signs (violet, grey once met) | `InkTabButton`, `PencilTabButton`, `OmensTabButton`, `InkCountText`, `PencilCountText`, `BirthChoiceText`, `TopicsPage`, `OmensPage`, `InkList`, `PencilList`, `OmenList` |
| `Screens/WBP_Death` | `UIhDeathScreen` | Menu | full screen: In memory, name, years, cause (plain words), care note after a suicide (no motion), epitaph in amber, ledger card, run-end title and text, Let go / Begin a new run | `ContinueButton`, `NameText`, `YearsText`, `CauseText`, `EpitaphText`, `LedgerText`, `RunEndTitleText`, `RunEndText`, `CareText` |
| `Screens/WBP_TimeSkip` | `UIhTimeSkipScreen` | Menu | full screen: gap title, years, progress bar on `GetPhaseAlpha()`, population / births / deaths, what changed (headlines, buildings, people you knew); the birth choice when unlocked (cards per mother, amber when tied to a past life, Leave it to fate) | `ContinueButton`, `GapTitleText`, `YearsText`, `PopulationText`, `ChangesText`, `BirthChoicePanel`, `BirthChoiceList`, `FateButton` |
| `Screens/WBP_Rebirth` | `UIhRebirthScreen` | Menu | paper birth certificate: life number, name, date, parents, house, gap line, causal-loop line; Be born | `ContinueButton`, `GapTitleText`, `NameText`, `BirthText`, `ParentsText`, `HouseText`, `LifeText`, `CausalText` |
| `Screens/WBP_Achievements` | `UIhAchievementsScreen` | Menu | centre panel, count, two-column pooled cards (category, earned in amber; hidden ones "???") , Back | `CountText`, `AchievementList`, `CloseButton` |
| `Screens/WBP_Settings` | `UIhSettingsScreen` | Menu | centre panel: text size and interface size steppers, palette (Change), on/off pills for every accessibility flag, Back / Apply | `TextScaleSlider`, `UIScaleSlider`, `PaletteButton`, `PaletteText`, `HighContrastCheck`, `ReduceMotionCheck`, `PlainNotebookFontCheck`, `SubtitlesCheck`, `HoldToToggleCheck`, `NarrationCheck`, `AutoPauseCheck`, `FlashingOffCheck`, `ApplyButton`, `CloseButton`, `ResetButton`, `StatusText` |
| `Screens/WBP_BuildBuy` | `UIhBuildBuyScreen` | GameMenu (no pause, input All) | build and buy mode (section 12): bottom-left catalog panel (heading, money, category tabs, a grid of entry cards with cost tag, days, PERMIT / YOUR MARK badges, greyed with the reason), a placement tag at the build cursor (cost, days, permit, refusal), bottom-right inspect card (built by / year / condition, amber Echo block), Close | `HeadingText`, `WealthText`, `TabBar`, `EntryList`, `EntryDetailText`, `PlacementTag`, `TagTitleText`, `TagCostText`, `TagDaysText`, `TagPermitText`, `TagReasonText`, `TagAlsoText`, `InspectCard`, `InspectNameText`, `InspectBuiltText`, `InspectConditionText`, `InspectMarkText`, `EchoPanel`, `EchoText`, `CloseButton` |
| `Theme/DA_IH_UITheme` | `UIhUITheme` (data asset) | | | |

The code layouts use `UIhButton` (a `UCommonButtonBase` that draws its own
rounded, palette-coloured look: Menu, Primary, Pill, Speed, Tab, Card, Chip,
and Entry, the background of a build catalog card)
and register every text and box with the screen, so a palette, high-contrast
or text-scale change restyles them live. Title's buttons do the obvious thing
themselves (open New run / Settings / Achievements, close, quit) unless a
Blueprint implements the matching `On...Requested` event.

### 7a. Editor script: `Game/Scripts/ith_ui_widgets.py`

Run once per checkout (and after adding a screen); safe to re-run, touches only
`/Game/ItsHistory/UI`. It imports the fonts as Font Faces
(`/Game/ItsHistory/UI/Fonts/<Family>/FF_IH_<Family>_<Weight>`), tries to make
composite fonts `F_IH_<Family>` (skipped if UE's Python can't fill
`FCompositeFont`; the theme then builds the composite at runtime from the
Font Faces), creates `Theme/DA_IH_UITheme` and every `WBP_*` above with the
right parent class and an empty tree, compiles and saves. Last line:
`IH_UI_WIDGETS=OK <n> assets` (28: 14 Font Faces, the theme, 13 WBPs; 32 if the composites were made) or
`IH_UI_WIDGETS=FAIL <reason>`. Tests (no engine needed):
`python3 -B -m unittest discover SourceArt/UI/Tools/tests`.

In a designer tree, buttons are any `UCommonButtonBase`, text is
`UTextBlock`, sliders `USlider`, toggles `UCheckBox`. Lists (people, ink, pencil, omens, topics, time-skip
beats) come through the BlueprintImplementableEvents (`OnPeopleUpdated`,
`OnNotebookUpdated`, `OnTopicPickerRequested`, `OnTimeSkipShown`, ...) or MVVM
bindings to `UIhUISubsystem::HudViewModel / NotebookViewModel /
PeopleViewModel / WheelViewModel`.

Motion hooks: `PlayIntro/PlayOutro(bReduceMotion)` on every screen;
`PlayOmenToast`, `PlayAchievementToast`, `PlayNewsTicker`, `PlayVerbResult`
and `OnEchoNearbyChanged` on the HUD. When `bReduceMotion` is true, snap to
the end state. The time-skip card can pace itself on
`UIHSimSubsystem::GetPhaseAlpha()`.

## 8. Colour tokens and fonts

The three contract tokens are shared with every studio (STUDIOS.md).

| Token | Value | Use |
|---|---|---|
| **EchoAmber** | `#E8A33D` | traces of past lives (player-only): `bPastLife`, `bRemembersPastSelf`, `bPastLifeHome`, `bEcho` |
| **InkBlue** | `#2F7FD1` (on dark `#5AA0EA`) | the player, and ink entries: what this life knows |
| **Pencil grey** | `#8B867C` (on dark `#B5AFA4`) | what only the player remembers |
| Paper | `#F2F0EC` | Notebook page |
| Ink | `#1D1B18` | text on paper |
| Panel | `rgba(29,27,24,0.88)` | HUD and menu panels |
| PanelText | `#F3EAD8` | text on panels |
| Muted | `#A9A191` | secondary text |
| Good / Warning / Danger | `#6FAE6A` / `#E0B13A` / `#D8452F` | needs, risky verbs |
| OmenViolet | `#9B7BD8` (on dark `#B9A2EE`) | omens |

Fonts: **Big Shoulders Display** (titles), **Inter** (UI), **IBM Plex Mono**
(records, dates, ledgers), **Caveat** (the Notebook; Inter when "plain
notebook font" is on). All four are SIL Open Font License: free to ship in a
sold game. The static TTFs are in `SourceArt/UI/Fonts/<Family>/` with their
`OFL.txt`; sources in `SourceArt/UI/LICENSES.md`. Font lookup
(`UIhUITheme::MakeFont`): the theme asset's font, then `F_IH_<Family>`, then
the `FF_IH_` Font Faces, then the TTFs straight from `SourceArt/UI/Fonts`
(editor / development builds), then Roboto. Sizes are design px; the
player's text scale multiplies them. The code layouts draw the Notebook paper
as `#F4EEDF` (design canvas) and raised panels as `#2B2823`.
Colour-safe palettes (deuteranopia, protanopia, tritanopia) keep pencil < ink
< omen < echo apart by lightness as well as hue and pass 4.5:1 on the panel
(tested in `UICoreTests.cpp`).

## 9. Rules the UI keeps

- **Intimate content is never shown.** Intimacy is off-screen and never
  described anywhere in the game or in public text; only outcomes appear
  ("Ada Bell is expecting a baby"). Every sim string the UI shows (fact
  text, verb labels and results, notebook entries, record titles, causes of
  death, achievements, omens) passes through `ih::ui::safeText`
  (Libs/UI `ContentSafety`, compiled in both modes). Conception facts never
  reach the ticker or the time-skip headlines, and a test scans every string
  the builders produce over several simulated lives.
- **Knowledge gating.** Topics this life knows are ink, each with its source
  stamp (LIVED IT / TOLD / READ IT / PUBLIC RECORD). Past-life facts are
  pencil: shown dim and dashed with "Only you remember this. Find a this-life
  source to say it." and **never selectable**. That includes the contract's
  own past-life **slip** (`FIHVerbOption::bPastLife`): drawn in pencil with
  "Only you remember this. Saying it would be a slip: find a this-life source
  first.", and not selectable (`bSelectable = false`, `Option.bAvailable =
  false`), even when the sim offers it.
- **Topics are paged.** A page of the wheel's topic list has at most 8 ink
  topics and 2 pencil ones (10 wedges). Libs/UI: `buildWheel(w, soul, target,
  topicPage)` returns one page with `topicPage`, `topicPageCount`,
  `inkTopicTotal`, `gatedTopicTotal` (`kInkTopicsPerPage`,
  `kGatedTopicsPerPage`; at most 24 ink and 6 pencil over all pages). UE:
  `UIhWheelViewModel::Topics` is the current page, `TopicPage` /
  `TopicPageCount` say which; `UIhUISubsystem::SetWheelTopicPage`,
  `Next/PreviousWheelTopicPage` and `UIhWheelScreen::Next/PreviousTopicPage`
  turn it, and the radial menu adds a "More... (1/3)" wedge when there is
  more than one page.
- **Echo notes are player-only** (EchoAmber), never character knowledge.
- **No romance with minors or close kin.** Romance is zeroed in People and
  the HUD, and the wheel drops `Flirt` (the only romance verb), unless both
  the player's character and the target are adults and not close kin.
  Libs/UI: adult is the sim's `SimConfig::population.adultAge` (no UI
  constant) and kin is `World::closeKin`. UE: both must be
  `EIHLifeStage::Adult` or older (the contract's `GetVerbsFor` offers it from
  `Adolescent`; Slice/Sim are asked to match) and not kin by
  `UIhUISubsystem::IsCloseKin`, which mirrors `World::closeKin` from the
  views' `Mother`/`Father` (parent, child, sibling or half-sibling,
  grandparent/grandchild to three generations, first cousin).
- **The news ticker is what the character could know.** `OnNews` carries a
  fact only if the player's character took part in it or caused it
  (`bInvolvesPlayer`, `bCausedByPlayer`), or it is a public kind the town hall,
  the newspaper or the street would carry (`Wedding`, `Death`, `Building`,
  `Town`) with significance 0.5 or more. Conception, omen, `Achievement` and
  `Reincarnation` facts never reach the ticker or the time-skip headlines.
- **Auto-pause never carries into the next life.** With "auto-pause on
  important events" on, the UI remembers the speed it paused and gives it
  back when the next life starts (Reborn → Living), unless the player picked
  a speed meanwhile.
- **Deaths in plain words.** How someone died is said neutrally; a suicide
  is never described beyond the word, and its method never appears in any
  UI text (tested over the death card, notebook, headlines and every builder
  string).
- **Omens live in one place.** Written in the Almanac at the town hall in the
  world, shown in the Notebook's Omens tab in the UI.
- **The town is discovered, not listed.** The time-skip shows at most 5
  building changes, 8 people you knew and 3 headlines.
- **Creator credit** is exactly "Apoth/TP" (`UIHSettings::CreatorCredit`,
  shown on the title screen).

### Type names (UHT is case-insensitive)

UHT treats `EIhNeed` and `EIHNeed` as the same type, and our `Ih` prefix
differs from the other modules' `IH` only by case. Before adding a UCLASS,
USTRUCT, UENUM or dynamic delegate, check that no `IH` type has the same name
ignoring case. Clashes found so far were renamed with `IhUI`:
`EIhUINeed` (was `EIhNeed`, clashed with Gameplay) and `FIhUIOnBirthChoice`
(was `FIhOnBirthChoice`, clashed with Slice's `FIHOnBirthChoice`).

## 10. Known gaps

- The UE module has never been compiled here (no engine in this environment).
  Every contract symbol was checked against Slice's headers; engine APIs were
  written for UE 5.x. First things to check on the first PC build:
  `FSubsystemCollectionBase::InitializeDependency<T>()`, `FUIInputConfig`,
  `UE_MVVM_SET_PROPERTY_VALUE`, `FSlateDrawElement::MakeLines` with
  `TArray<FVector2f>`, `UCommonButtonBase::OnClicked()`,
  `FPackageName::DoesPackageExist`, and that the `ItsHistory` game module can
  be a dependency of `ItsHistoryUI` (it is only needed for
  `AIHPlayerController::ChooseVerb`).
- Needs come from Gameplay's `UIHGameplaySubsystem::GetMood` (§13) while a
  life is being played. `SetNeeds` stays Blueprint-callable. With no reading
  the HUD shows each need as "—" with an empty bar, never a guess.
- Nearby: nothing calls `SetNearbyPeople` yet, so the HUD reads the 5 nearest
  `AIHCharacter`s within `NearbyRadiusCm` itself (`RefreshNearbyFromWorld`,
  twice a second); a caller of `SetNearbyPeople` takes over. Indoor people
  have no visible actor, so (QA-27, once NPC life's `UIHNpcLife::GetPeopleAt`
  is on main: `IH_UI_NPC_PEOPLE_AT`) the people NPC life places in the nearest
  building within `NearbyAtBuildingCm` (the one you are at) are added at its
  distance; never the neighbours' houses, never the player. Landmarks aren't
  counted yet.
- Birth choice: Slice now raises `UIHSimSubsystem::OnBirthChoiceRequested`;
  the time-skip card shows the choices and answers with `ChooseBirth`
  ("Leave it to fate" = -1). With no card able to show it, fate decides.
- UI-02 renamed Blueprint-facing things (no assets used them yet):
  `ShortButton`/`LongButton` → `BriskButton`/`UnhurriedButton`;
  `FIhOmenVM` is read-only now (`Index`, `OmenId`, `Kind`, `Text`,
  `bFulfilled`, `bReadInAlmanac`, `Hint`); `OnOmen`/`PlayOmenToast` carry
  `FIhOmenToastVM`; `GetBirthChoiceCount` → `GetOmenMeter`; the notebook view
  model's `FulfilledOmens`/`BirthChoiceCount` → `OmenMeter`.
- Text from the sim is runtime English (`FText::FromString`), not localizable.
- Build and buy (UI-05), first PC build, check: `UScrollBox::SetOrientation`
  (horizontal tab strip), `UWidget::SetToolTipText` on a `UCommonButtonBase`,
  `FSlateApplication::GetCursorPos` / `FGeometry::AbsoluteToLocal` /
  `GetLocalSize` converting to `FVector2D`, `int64` and `TMap<int64, FString>`
  as `UFUNCTION` parameters, `ReadOnlyTargetRules.LinkType` /
  `TargetLinkType.Monolithic` in the Build.cs, and that the Libs/Build headers
  compile clean under MSVC inside `THIRD_PARTY_INCLUDES_START`.

## 11. Shots and console commands

Shots the UI needs for review, and whether Slice's `-ihshots` tour
(`AIHShotDirector`) already captures them with our screens on top:

| Shot | Screen | In `-ihshots`? |
|---|---|---|
| HUD | `WBP_Hud` | yes, in every town shot (`01_town_day`, `02_player_close`, `06`/`07` dusk and night, `11_next_life_town`) once our layout is up |
| Wheel | `WBP_Wheel` | yes: `03_talk_menu` (focus on a person) and `04_home_menu` (focus on a building) open our wheel |
| Notebook | `WBP_Notebook` | **no**: `05_notebook` opens Slice's debug-HUD notebook (`SetNotebookOpen`), not ours. Use `ih.ui.shot notebook` |
| People | `WBP_People` | **no**. Use `ih.ui.shot people` |
| Death | `WBP_Death` | yes: `08_death_card` (`DebugDie` -> Dying opens our card) |
| Time-skip | `WBP_TimeSkip` | yes: `09_time_skip` (the birth choice is auto-answered under `-ihshots`) |
| Rebirth | `WBP_Rebirth` | yes: `10_reborn` |
| Title, New run, Achievements, Settings | | **no**. Use `ih.ui.shot <screen>` |
| Build and buy | `WBP_BuildBuy` | **no** (no build mode yet). Use `ih.ui.shot buildbuy`: a preview plan, a hovered pool and the signed step selected |

Console commands (module `ItsHistoryUI`, `Private/IhUIConsole.cpp`):

| Command | Does |
|---|---|
| `ih.ui.open <screen>` | opens a screen with live data, or a preview when that beat hasn't happened (death, time-skip, rebirth); `wheel` focuses the nearest person first; `buildbuy` (also `build`, `buy`) stages a preview plan when nothing has called `SetBuildContext` |
| `ih.ui.close <screen\|all>` | closes it (`all`: everything but the HUD) |
| `ih.ui.shot <screen> [name]` | opens it, waits 0.75 s, screenshots with UI to `-ihshotsdir=` or `Saved/IHShots` as `<name>.png` (default `ui_<screen>`), logs `IH_UI_SHOT <name> <path>` |
| `ih.ui.list` | each screen's class (WBP or native), whether it is open and code-built, and whether CommonUI routing is on |
| `ih.ui.backtest [screen ...]` | for each screen (default `notebook`): opens it, waits 0.5 s, presses Esc through `FSlateApplication` (key down, then up: the real route through focus, CommonUI and Enhanced Input), waits 0.4 s and logs `IH_UI_BACKTEST <screen> PASS route=…` or `FAIL <not-opened\|not-active-before-esc\|still-open> route=<commonui\|commonui-viewport+ia_ui_back\|fallback+ia_ui_back>`, then `IH_UI_BACKTEST_DONE <passed>/<total>`. No mouse needed. Run it in a standalone or packaged game (not PIE, where an unhandled Esc can stop the session), with the window focused and the full console closed (use `-ExecCmds` or the one-line console). "Closed" means the screen is no longer active. For `wheel`, Slice's IA_Cancel also closes it |
| `ih.ui.moments hold\|release` | shot runs only: `hold` keeps gameplay cards queued (the bridge parks them, Gameplay's moment stays open, so nothing is decided for the player) and hides HUD toasts (omens, achievements, news); `release` shows the waiting cards again. Toasts that came while held are not replayed (omens are in the Notebook anyway). The clock: a held stance or beat card, a milestone that pauses, or a card parked while showing keeps Gameplay's moment open, so with `pauseOnMoments` on the clock stays paused (and skip or a set speed is cancelled) until `release`; bridge-only cards (chapter, dawn, dare, loop day) that arrive while held don't pause it. Logs `IH_UI_MOMENTS held\|released`. A menu cover still holds cards on its own |
| `ih.ui.hud hide\|show` | proof runs only (wear, cast, light): `hide` collapses the whole HUD layer (name plate, needs, clock, nearby, key hints, bubbles, toasts); `show` brings it back as it was. Panels and cards are untouched (use `ih.ui.moments hold` for cards). It lasts under a menu or time-skip cover (uncovering keeps it hidden) and across a rebuilt layout. Logs `IH_UI_HUD hidden\|shown` |

Screens: `hud wheel notebook people death timeskip rebirth achievements settings title newrun buildbuy`.
On the runner: start the game with `-ihshots -ihshotsdir=<dir>` for the tour,
or play and run e.g. `ih.ui.shot notebook`, `ih.ui.shot people`,
`ih.ui.close all`, `ih.ui.shot title`, `ih.ui.shot settings` from the console
(or `-ExecCmds="ih.ui.shot notebook"` once a run is going).
Back check on the runner: `ih.ui.backtest notebook people achievements settings wheel`
and grep the log for `IH_UI_BACKTEST`.

## 12. Build and buy panels (UI-05, card COL-15)

The Build studio's ask: *"`availability()` greys catalog entries, `check()`
gives the cost tag, build days, permit fee and `refusalText()`. Echo amber for
`recognise()` hits."* The rules are Build's (`Libs/Build`, namespace `ihb`,
[build.md](build.md)); the words, order and layout are ours. Nothing in the UI
changes a plan or spends money.

### What the player sees (`WBP_BuildBuy`, `UIhBuildBuyScreen`)

- **Catalog panel, bottom left.** "Build" (or "Fix up the house" for teens,
  "Decorate your room" for tenants), "You have $400." (or why nothing can be built), category tabs
  from the catalog's own categories (Rooms & structure, Doors & windows,
  Stairs & roofs, Yard & garden, Furniture, Paint & floors; a tab only shows
  if the catalog has pieces for it), and a grid of entry cards, three to a
  row: name, cost tag (`$60`, `Free` for signature pieces, as `check()`
  charges), build days (`Instant`, `3 days`), a PERMIT badge (tooltip:
  `Permit $15, 7 days`) and a YOUR MARK badge for signature pieces. Entries
  `availability()` refuses are greyed with the reason on the card and in the
  tooltip ("Grown-ups only. Teens can work on the inside of the house.", "You can't afford it
  ($540)."). Clicking an available card picks it (`OnPieceChosen(PieceId)` for
  Slice's cursor); clicking a greyed one only shows why. Under the grid: the
  picked piece's wear / keep / survivor hints.
- **Placement tag**, at the build cursor (follows the mouse, or a position
  Slice gives): the piece, the cost in big type (a refund reads `+$4.50` in
  green), build days, `Permit $15, 7 days` and the total with the permit, and
  when `check()` says no, the reason in plain words with the piece in the way
  ("Something is already there. (Small pool)"). Edge colour: green = will go
  through, yellow = file a permit first (`NeedsPermit` is a warning, not a
  no), red = refused. Demolish: "Remove Room" / "Sell Sofa" and "Also
  removes: Wall (2), Armchair". With nothing hovered there is no tag.
- **Inspect card, bottom right** (above the HUD's key chips): the selected
  piece's name, where it is, "Built by ..., Year 9", condition with a bar,
  "Ready in 3 days" while under construction, a carved mark, "Restored by ...".
  Then the **Echo** block in EchoAmber for a `recognise()` hit of the
  player's soul: strength >= 60 reads "You built this." (+ "Your mark is
  still on it." / "Someone has looked after it."), weaker "This feels
  familiar."; "Only you feel this." under it. With nothing selected it shows
  what is missing ("Something is missing here.") if a piece the soul built
  was torn out.

**Echo rule, as everywhere in the UI:** the echo is the player's feeling, never
the character's knowledge. Builders are named only if the sim says the current
character knows them (`SetBuildKnowledge`); everyone else is "someone you don't
know", the town's own pieces are "Built by the town". A past self is never
named for being one, and another soul (or none) gets no echo at all.

### Data flow

```
Data/Build/catalog.csv, rules.csv --ihb::Catalog/Rules::parseCsv--+
Sim (BLD-05): ihb::Plan of the building, ihb::Builder for the player --+--> ih::ui::buildBuildBuy(...)
Slice (BLD-03): hovered ihb::Action, selected piece uid -------------+        |  BuyCatalogVM   <- availability()
Sim: player soul, names this character knows, calendar ---------------+        |  PlacementTagVM <- check()
                                                                                |  PlanInspectVM  <- recognise()
                                                                                v
                                                     UIhBuildBuyScreen (FIh*VM USTRUCTs, code layout)
```

Libs/UI (`ItsHistoryUI/BuildViewModels.h`, `Private/BuildPanels.cpp`):
`buildBuyCatalog`, `buildPlacementTag`, `buildPlanInspect`, `buildBuildBuy`
(all three), `buildRefusalCopy` (our copy for every `Refusal`, the library's
`refusalText()` where it already reads well), `formatBuildMoney`,
`pieceDisplayName` (our names for a few ids, else the catalog's `label`), and
`buildPreviewContext` (the preview plan below). Entries are sorted by tab,
cost, id, so the CSV's row order never changes the panel. Every string goes
through the content filter (a carved mark is player-written).

### What Sim and Slice must call

- **Sim (BLD-05)**, when the player opens build mode on a building, or after
  a build / demolish / permit / a new day:
  `Screen->SetBuildContext(Plan, Who)` (plain C++; `ihb::Plan` of that
  building, `ihb::Builder` with person, soul, age, household wealth,
  `owns` / `tenant`, `ownRoom` cells, `buildingCondition`, `permitGranted`
  for the hovered action, `signatureUsed`, `today`),
  `SetBuildKnowledge(PlayerSoul, {PersonId: full name of everyone the
  character knows})` and `SetCalendar(cfg.town.startYear, cfg.town.yearPrefix)`.
  Get the screen with `UIhUISubsystem::OpenScreen(EIhScreen::BuildBuy)`
  (cast to `UIhBuildBuyScreen`). Spending, permits and `apply()` stay with
  the sim (`PlayerApi`), as build.md says.
- **Slice (BLD-03 cursor)**: bind `OnPieceChosen(PieceId)` to start placing;
  every time the ghost moves call `SetHoveredPlacement(PieceId, X, Y, Floor,
  Rot)` (cells; furniture in 50 cm units; walls / doors / windows / fences
  take their side from Rot: 0 N, 1 E, 2 S, 3 W), or `SetHoveredDemolish(Uid)`
  in demolish mode, `ClearHovered()` when off the lot, `SelectPiece(Uid)` on
  a click, and optionally `SetPlacementTagScreenPosition(Pos)` with the
  ghost's position from `UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition`
  (otherwise the tag follows the mouse). `GetPlacementTag()` returns the
  same verdict for the ghost's colour.

### Compiling Libs/Build

- Standalone: `Libs/UI/CMakeLists.txt` compiles `Libs/Build/Private/*.cpp`
  into `ItsHistoryUIBuildCore` with the sim's flags (Libs/Build's own
  CMakeLists also builds its tests and a tool, so it isn't added as a
  subdirectory). `cmake -S Libs/UI -B build-ui && cmake --build build-ui -j &&
  ctest --test-dir build-ui`; the new tests are `ui_build_*`.
- Unreal: `Private/Lib/BuildLib_<Name>.cpp` wrappers (`IH_UI_LIB_BEGIN/END`,
  i.e. `THIRD_PARTY_INCLUDES_START/END`), written by `ItsHistoryUI.Build.cs`
  when Libs/Build gains a file, compiled when `IH_UI_COMPILE_BUILD_LIB` is 1.
  `BuildPanels` is sim-free (its only non-ihb symbol is `ih::ui::safeText`;
  checked with `nm`) and always compiled. **Duplicate symbols:** Libs/Build
  exports nothing, so in a modular (editor) build each module that calls it
  keeps its own private copy (fine across DLLs: no globals, identical types).
  In a monolithic build only one copy may exist: if
  `Game/Source/ItsHistoryBuild/ItsHistoryBuild.Build.cs` compiles Libs/Build,
  our Build.cs sets `IH_UI_COMPILE_BUILD_LIB=0` there and links to
  `ItsHistoryBuild`. If ItsHistoryBuild depends on ItsHistoryUI (to call this
  screen), that would be a cycle: then ItsHistoryBuild should not compile
  Libs/Build in monolithic builds and use ours. Override with the
  environment variable `IH_UI_COMPILE_BUILD_LIB=0/1`.
- **Packaging TODO (Slice):** the screen reads the CSVs from
  `Content/ItsHistory/Core/Data/Build/` (staged) or `../Data/Build/` (the
  repo checkout: editor and development builds), like `IHStrings` does for
  `ui_strings.json`. A packaged game needs the two CSVs copied there or added
  to *Additional Non-Asset Directories to Copy*. Once the sim stores plans it
  should own the catalog and pass it in (then we drop our own load).
  Missing data: the panel says "The build catalog isn't here yet" and logs a
  Warning.

### Preview and screenshots

`ih.ui.open buildbuy` / `ih.ui.shot buildbuy` with no context from the sim
stage `ih::ui::buildPreviewContext`: the town's two-storey house on a 6 x 8
lot, with a side room, porch, small pool, tree, sofa and a signed step
("T.P. 1987") a past life (person 101, soul 7) built thirty years ago, a
garden bed a later owner dug up, and the player as soul 7 again (34, owns it,
$400, has never met person 101). A large pool is hovered over the small one
(red tag: "Something is already there. (Small pool)") and the signed step is
selected (strong amber Echo). The tag sits near the centre in the preview.

### Build fixes the panels rely on (PR #39, merged)

- `availability()` counts the permit fee, so a greyed card and the placement
  tag agree on "You can't afford it".
- `check()` prices every known piece even when the spot is refused, so the tag
  always shows the real price. Only an unknown piece or a demolish of nothing
  is unpriced, and then no cost is shown.

### UE compile rules for the Build headers

- Call `ihb::checkAction`, never `ihb::check`: UE's `check()` macro
  (Misc/AssertionMacros.h) hides the old name. Build PR #44 made `check` an
  alias under `#ifndef check`, so `Edit.h` can be included after CoreMinimal
  with no macro guard.
- `ItsHistoryUI.Build.cs` compiles Libs/Build into this module only while no
  `ItsHistoryBuild` module exists (`ShouldCompileBuildLib`). If Build later
  adds a module that compiles Libs/Build itself, ItsHistoryUI must depend on it
  and stop compiling its own copy, or monolithic builds get duplicate symbols.

## 13. Gameplay cards and HUD (UI-07)

The Gameplay studio's asks (Docs/Studios/gameplay.md) are bound to `UIHGameplaySubsystem` (module `ItsHistoryGameplay`, a private dependency of `ItsHistoryUI`) by `UIhGameplayBridge` (`Private/IhGameplayBridge.*`, owned by `UIhUISubsystem`).

| Ask | Where |
|---|---|
| Stance picker (`OnStanceRequested`) | card: five stances, last one marked, "Same as last season" (or "Choose for me") keeps it for the season; `ChooseStance` |
| Beat card (`OnBeatRequested`, 2nd param) | card that must be answered; `AnswerBeatChoice(i)`, then the result line on the same card. Kicker: Gameplay's `FIHBeatView::Kicker` (Narrative's deck header, "In retirement", "At home") when set (`IH_UI_GPL_BEAT_KICKER`), else "At <deck>" or "Today" for a quiet-season beat with no deck |
| Dawn card (`OnSeasonEnded`) | card: report card or job outcome, how work went, health, "Start the day". None for the first season a life closes (QA-28: a life starts part-way through a season, so at birth nothing is behind you yet). Keyed on Gameplay's `FIHSeasonSummary::bPartial` (also the season a save loaded in) once #214 lands (`IH_UI_GPL_SEASON_PARTIAL`, detected in Build.cs), else the first season closed after a new run or rebirth |
| Chapter card | when the HUD sees this life's stage change: `GetChapterTitle` / `GetChapterSubtitle` |
| Milestones (`OnMoment`) | card with Narrative's scene text; `deathbed` is left to the death screen |
| Dare confirm | `UIhUISubsystem::OpenDareConfirm(DareId)`: tier, the sim's chance ("About 1 in 40"), cooldown; `TryDare` only on "Do it", the sim rolls. "Not today" is always the recommended choice and takes keyboard focus first (a card focuses its enabled recommended choice, else the first enabled one, else Continue), so a stray Enter never takes a risk |
| Mood, needs | needs panel bars and the mood word in its header (`GetMood`) |
| Current activity | line above the needs: "Eating · about an hour left" (+ "Autopilot") |
| Skip ahead / Live out the years | pill buttons under the needs, shown only while `GetPacing` offers them |
| Habits menu | "Your day" screen (§14) |

Words come from `Libs/UI` `GameplayCards` (tested, sim-free, every string through `safeText`). One card at a time on `UIhGameplayCardScreen` (`EIhScreen::GameplayCard`, Modal layer, `WBP_GameplayCard` optional), stance and beat cards first.

The clock: Gameplay's director pauses for its own moments (`BeginMoment`). For the UI's own cards (dawn, chapter, dare, a beat's result) the bridge calls `BeginMoment` and calls `EndMoment` when the last card closes. Card screens never use the UI's pause stack: a UI `SetSpeed` would count as the player's override and switch the director off. With no layout (headless runs) every card takes Gameplay's default at once, so nothing ever waits on an unseen card.

Console: `ih.ui.open card` stages a stance card.

The wheel's **Take a risk** verb (`EIHVerb::TakeRisk`) opens the same dare confirm before anything happens (UI-12). The card always says "This could kill you." The sim's own chance and cooldown are added once Gameplay publishes `GetRiskChance(float Danger)` and `GetRiskCooldownSeasons()`: Build.cs switches `IH_UI_GPL_RISK_CHANCE` / `IH_UI_GPL_RISK_COOLDOWN` on when those declarations appear (the header is an external dependency of the module rules). Only one risk card is up or queued at a time. "Do it" goes to `UIhUISubsystem::PerformConfirmedVerb` (the player controller walks there, the sim rolls).

## 14. Your day (UI-09)

`UIhDayScreen` (`EIhScreen::Day`, GameMenu layer, `WBP_Day` optional) opens with **Y** or the HUD's "Your day" chip, and the game keeps running behind it. It re-reads Gameplay every 0.5 s. The words come from `Libs/UI` `DayPlan` (tested, sim-free, through `safeText`).

| Part | Gameplay call |
|---|---|
| Next up: the plan queue, Autopilot's picks tagged. Click a row to take it off | `GetQueue`, `CancelQueued(i)` |
| Add to your day: everything this life stage may do, with how long and where | `GetActivities`, `QueueActivity(id)` |
| Autopilot switch with a one-line explanation | `IsAutopilot`, `SetAutopilot` |
| Habits: on or off, "Healthier over the years" or "Hard on your health over the years", greyed with "Not old enough yet." | `GetHabits`, `SetHabit` |
| Dares (UI-23): one row per Gameplay dare, labelled "A dare", "A reckless dare" or "A real risk" (plus the place when known), greyed with Gameplay's reason or the cooldown ("Not again for 2 seasons."). A row never takes the dare: it opens the dare card (`OpenDareConfirm`, odds shown, "Not today" focused) and closes Your day | `GetDares`, then `TryDare` only from the card's "Do it" |

The subsystem calls are `GetDayPlan`, `PlanActivity`, `CancelPlanned`, `SetAutopilot` and `SetHabit`, all refused outside a living life. Habits are lifestyle and never a way to choose a death. Smoking and drinking shorten a life only a little (Tony), and no text says otherwise. Console: `ih.ui.open day`.

## 15. Settings and New run polish (UI-11)

Logic in `Libs/UI` `SettingsMenu.h` (tests `ui_settings_*`, `ui_newrun_*`).

- **Settings rows say what they do.** One muted line under every row
  (`toggleHint`, `textScaleHint`, `uiScaleHint`, `paletteHint`). A setting
  that nothing in the game acts on yet is saved but says "Coming in a later
  build." (`SettingHintVM::live = false`, drawn at 75%). Today that is
  Subtitles, Hold-to-toggle, Narration and No flashing. Reduce motion is live:
  HUD notices skip the fade, and UI-10 hands it to Cinematics (the time-skip
  cuts under a dip to black instead of orbiting). When a studio starts honouring one, flip its
  `live` flag and wording in `SettingsMenu.cpp`.
- **Apply is dimmed until something changes**; the footer says "2 changes not
  applied yet." Back (button, Esc or gamepad B) with unapplied edits stays
  once and says "Press Back again to leave without applying."; the second Back
  leaves and drops the edits. Any new edit disarms it. Focus starts on Back.
- **Reset to defaults** loads the shipped defaults as an edit (Apply saves).
- **New run while a life is under way** (same test as the title's Continue):
  the first Begin press shows `WarningText` ("A new run starts a new town. The
  run you are in (life 3, Mara) ends and can't be continued.") and relabels
  the button "End this run and begin"; the second press starts. The config's
  default pace card says "... · Recommended".
- **Other modules can read the player's choices without depending on the UI**:
  `UIhAccessibilitySettings::Apply` (start-up and every Apply) sets console
  variables `ih.access.ReduceMotion`, `ih.access.FlashingOff`,
  `ih.access.Subtitles`, `ih.access.HighContrast`, `ih.access.AutoPause`. Read
  with `IConsoleManager::Get().FindConsoleVariable(TEXT("ih.access.FlashingOff"))`
  (null if the UI module isn't loaded: use the default). Only the UI writes
  them (subsystem start-up and Settings > Apply). A value typed in the console
  outranks SetByCode, so later Applies are ignored for that variable until restart.

## 16. Live build mode and "Build a house" (UI-13)

`Private/IhBuildBridge` (owned by `UIhUISubsystem`) binds only the Build
studio's `UIHBuildSubsystem`, as Docs/Studios/build.md "How UI binds" asks:

| Build | UI |
|---|---|
| `OnBuildModeChanged(Id)` | opens `WBP_BuildBuy`; `-1` closes it |
| `OnPlanChanged(Id)` (the building in build mode) | `GetBuildContext` -> `SetBuildKnowledge(soul)` + `SetBuildContext` |
| `OnBuildCursorChanged(Action, Verdict)` | `SetHoveredDemolish(PieceUid)` when `bDemolish`; empty `Piece` -> `ClearHovered`; else `SetHoveredPlacement(Piece, X, Y, Floor, Rot)` with Rot = side (N/E/S/W 0..3) for edge pieces, else `Rotation` |
| `SetToolFromUI(PieceId)` | the screen's `OnPieceChosen` |
| `EndBuildMode()` | the player closes the screen (Esc, Close). Being covered by another screen on the same layer (Notebook, People, the wheel) is not closing: the bridge sees a newer widget above it in its stack |
| the cursor's `Verdict` | `SetHoveredBuildVerdict`: Build has the last word on the tag (a permit filed and waiting, or granted) |
| `CheckHouseKit` / `BuildHouseKit` | the house card, below |

`ih.ui.open buildbuy` while build mode is on shows the live plan; otherwise
it still stages the preview.

**Build a house.** On an empty lot (`ih::ui::isEmptyLot`: no standing ground
or upper room; remnants don't count) a card at top centre offers a starter
house. It has rooms and storeys steppers that stop at what the kit can
really build on this lot (`houseKitLimits`: storeys by the lot kind's
`max_storeys_*`, rooms by coverage and the depth behind the setback, never
more than 8), so the price and the permit are for the house shown. Below them: the price and days, the permit, a reason and one button. Words come
from `Libs/UI` `HouseKit` (tests `ui_housekit_*`).

| Build's verdict | Button | Note |
|---|---|---|
| Ok | "Build it" (`BuildHouseKit`) | |
| NeedsPermit, not filed | "File the permit ($15)" (`BuildHouseKit` pays the fee and files) | amber: one permit covers the whole house |
| NeedsPermit, pending | "Waiting for the permit", dimmed | |
| anything else | dimmed | red reason ("You can't afford this house yet.", "A house won't fit on this lot.") |

The screen knows nothing about Build's types: the bridge binds
`UIhBuildBuyScreen::HouseKitHandler` and copies `FIHBuildVerdict` into
`FIhHouseKitQuote`. Optional bindings: `HouseKitCard`,
`HouseKitRoomsText`, `HouseKitStoreysText`, `HouseKitPriceText`,
`HouseKitPermitText`, `HouseKitReasonText` (in the code layout red, or amber for the permit),
`HouseKitButton`; Blueprint event `OnHouseKitUpdated` and callable
`StepKitRooms`, `StepKitStoreys`, `BuildHouseFromCard`. Not yet: buying the lot (`BuyLot`) and moving in
(`MoveIn`), and naming builders the character knows (`SetBuildKnowledge`
gets the soul only).

## 17. Menus in front of the game (UI-14)

From the PC shots (batch 17:09): the HUD showed through the title, and a
season card sat on top of it.

- While the Menu layer's active screen is the title, New run, Settings or
  Achievements, `UIhUISubsystem` hides the Game, GameMenu and card (Modal)
  layers (the HUD, Your day, the notebook, build-buy panels) and holds gameplay cards (`UIhGameplayBridge::SetHeld`).
  A card already up is parked unanswered at the front of the queue and comes
  back when the menu goes. The card layer sits above the menus, so without
  this a card would cover them and take their input. Opening one of those
  menus covers at once (the card layer is hidden too, so a parked card still
  fading out never shows; batch 18:50 shot 13) and keeps the cover for up to
  1 s, until CommonUI makes it the active screen or it closes. After that it is polled every
  0.1 s, because CommonUI changes the active screen only after its transition.
- Your day sits under the HUD's name card and above its needs panel
  (460 x 590 at 24, 172 in 1080 layout units). Its lists scroll.
## 18. Townsfolk speech bubbles (UI-15)

When a townsperson says something (NPC life's `UIHNpcLife::OnSpeech`), a small bubble floats over their head on the HUD. `UIhSpeechBridge` (owned by `UIhUISubsystem`) remembers who spoke and asks `GetSpeech` for each speaker's current line; a speaker whose line has ended is dropped. The HUD asks `UIhUISubsystem::GetSpeakingNow` five times a second; it returns nothing unless a life is being lived.

`Libs/UI` `SpeechBubbles` (tested, sim-free, every line through `safeText`) picks who shows:

| Rule | Value |
|---|---|
| Most bubbles at once | 4 (the HUD keeps a pool of 4) |
| Lines spoken to the player | always first, with an ink outline |
| Then | nearest to the camera, ties by person id |
| Fade | from 15 m, down to 35% at 30 m; hidden past 30 m or off screen |
| Quiet lines (UI-18) | NPC life's `Topic` `Condole`, `Remember` (graveside memories) and `Farewell` (`ih::ui::isQuietTopic`): same order and fade, but 80% strength, a fainter panel (0.72), muted words (#A9A191) and a 1 px ink edge (not 1.5) when said to the player |
| Length | 140 characters (UTF-8 code points, not bytes, so Cyrillic or CJK get the same room as English; UI-23; NPC life's authored lines all fit), cut at the last space past halfway (else mid-word) with "...", never inside a character. If the safety pass swaps in wording that doesn't fit, the bubble isn't shown. A distance that isn't a number hides it too (QA fuzz, S4) |

Every frame the HUD projects each speaker's head (capsule top + 35 cm, from `AIHTownDirector::FindCharacter`) into the viewport and moves the bubble there. Bubbles draw behind every HUD panel (negative ZOrder), nearer bubbles on top. Every character a renderer draws as a gap (tabs, line breaks, no-break, thin and ideographic spaces, Braille blank) is collapsed to one space, and every invisible one (Unicode default-ignorables such as zero-width spaces, bidi marks, variation selectors and tag characters, soft hyphens, control characters) is dropped, before the safety pass, and the trimmed line is checked again. The player's own character never gets a bubble from NPC life. Bubbles are hit-test invisible and never take focus. The words are NPC life's; the UI only trims them, and its usual rules (no intimate wording, no suicide method) still apply through `safeText`.

## 19. The time-skip over Cinematics' sequence (UI-10)

Cinematics (`UIHCinematicsSubsystem`, Docs/Studios/cinematics.md) owns the
camera, the timing and the fade. While it plays, `UIhTimeSkipScreen` hides its
card and veil (the veil stays hit-testable, at zero opacity, so clicks never
reach the town) and draws only a few words over the picture, read every frame
from `GetFrame()`. `Libs/UI` `SkipOverlay` decides them (tests `ui_skip_*`). The HUD and in-game
panels step aside the way they do under a full-screen menu
(`UIhUISubsystem::SetCinematicCover`, §17; batch 7 shot 16 had the HUD over
the sequence), and come back when the sequence has ended and the screen closes
(the scene cover, §20, keeps them hidden for as long as Cinematics plays, birth
choice included), or when the layout is rebuilt:

| On screen | When | From the frame |
|---|---|---|
| "Year 68" and "1,204 people" on a dark plate, bottom centre | the Years and Title beats (never in a loop) | `YearShown`, `PopulationShown` |
| One headline clipping, lower left, faded by Cinematics | the Years beat, and only a fact the UI allows | `HeadlineFact`, `HeadlineAlpha` |
| "34 years later", the loop's name, or "Nobody left to be born as" | while `bTitleVisible` | `Kind`, `GapYears` |
| Skip (the focused button, so Enter; or Esc / gamepad B) | Lift, Years, Title of a gap or run end, once Cinematics has a plan (`Duration > 0`); never a loop | calls `SkipAhead()` |

Cinematics picks its cards from the sim's raw headline list, so the UI
matches by fact id against `FIhTimeSkipVM::AllowedHeadlines` (every headline
past the UI's filters: no conception, omens, soul bookkeeping or intimate
text) and runs each through `safeText`. The same rule
(`IsShowableHeadline`) is also Cinematics' headline filter
(`UIHCinematicsSubsystem::SetHeadlineFilter`, set with Reduce motion at every
Living and Dying, since it's a world subsystem), so a headline the UI won't show
never gets a card or a pause in the counter (UI-19). The fact-id check stays as
a second guard.

The birth choice still takes the card (the lift holds while the sim waits),
with the "What happened" list hidden so the years stay a surprise. Once a
cinematic has played, the card never comes back for that skip: the screen
stays clear until the rebirth card (Cinematics holds its last frame; Enter and
Esc do nothing then). At a birth choice Esc is "Leave it to fate"; on the card
it is Continue. With no cinematic (no Cinematics module,
headless runs, `ih.ui.open timeskip`) the card works as before.

Reduce motion goes to Cinematics with `SetReduceMotion` when the setting
changes, at the start of every life and of every death, so the next skip cuts under a dip to
black instead of orbiting. The Settings hint now says so.

To see it on the PC: `ih.ui.open timeskip` then `ih.cine.preview 34` (or
`ih.cine.preview 0 loop`, `ih.cine.preview 40 end`).

## 20. Letterbox bars and the milestone line (UI-20, Cinematics CIN-02..04)

Cinematics plays three short scenes on its own camera: the death (`Dying`), the first
look at the new family (`Reborn`) and life milestones (from Gameplay's `OnMoment`).
The UI draws what the camera can't. `UIhPrimaryLayout` polls
`UIhUISubsystem::GetSceneBars` every frame:

| On screen | When | From |
|---|---|---|
| Black bars, top and bottom, each 12% of the screen's height at weight 1 (about 2.35:1 on 16:9) | while a scene plays; otherwise while the time-skip plays (the death's bars ease out over the first 1.5 s of the lift) | `GetSceneFrame().Letterbox` while `GetSceneKind() != None`, else `GetFrame().Letterbox` while `IsPlaying()` |
| One line, centred in the lower bar, once the bars are more than half in | a Milestone scene with `bShowText` | the moment's text from Gameplay's `OnMoment` (the same `safeText`'d body as its card), matched by `MilestoneId` |

The bars sit between the GameMenu and Menu layers, so a menu or the time-skip's words
draw over them. They never take clicks. The code-built tree has them (also used
when `WBP_PrimaryLayout` is empty); a `WBP_PrimaryLayout` with its own tree draws no
bars, but the cover below still applies. While a scene or the time-skip sequence plays
(`GetSceneBars` returns true), the HUD, panels and cards step aside the way they do
under a menu (`SetSceneCover`, §17), with no gap between the death scene and the
time-skip screen. Cards are held and come back when it ends, so a milestone's card
follows its scene and never doubles its line. Reduce motion changes nothing here:
Cinematics keeps the bars and the line either way.

## 21. Signs in the Notebook, read in the Almanac (UI-21, Gameplay GPL-05)

The Almanac at the town hall is the one way to learn what a life's Signs are.
Gameplay's `UIHGameplaySubsystem::GetSigns()` gives, per omen of this life, whether
the player's current self has read it there (`bRead`). When Gameplay is running, it
drives the Notebook's Omens page and the omen toasts. `Libs/UI` `Signs`
(`buildSignRows`, `gateOmenToast`, tests `ui_signs_*`) applies these rules:

| Sign | Omens page row | Omen toast |
|---|---|---|
| Read (`bRead` and an Almanac line) | the Almanac's line (through `safeText`), its id and kind, "came to pass" or "not yet", "Read in the Almanac at the town hall." | as the sim wrote it |
| Not read | "Your page is in the Almanac at Town Hall." (Narrative's `notebook_signs_empty`), "came to pass" or "not yet", where to read it. No text, kind, number or progress | dealt: the same line; came to pass: "One of your signs. What it was is written in the Almanac." |

The meter ("Signs come to pass: 2 of 4") and the all-met toast are unchanged.
`OnSignsChanged` (a Sign changed band at a season's close) re-reads the page and puts a
dot on the Notebook's Omens tab ("Omens •") until the page is opened
(`UIhUISubsystem::HasNewSigns`, `MarkSignsSeen`). It never says which Sign. Without
Gameplay (headless tools) the old path stays: the Almanac record's list. During a
time skip `GetSigns()` is empty, so the page is empty and the meter off until the
next life. A birth's unread signs give one "dealt" toast, not one each.
`IH_UI_USE_RAW_SIM` (a debug switch, off in every build) still shows the soul's
omens directly and is not gated.

## 22. Brief cards at Demo pace (UI-22, Gameplay GPL-04)

A short preset (Demo, 0.625 h a life) plays with **brief cards**: Gameplay skips the
stance picker and beat cards. It sets `FIHSeasonSummary::bBrief` and ends a pausing
milestone moment by itself after `FIHPacingView::MilestoneSeconds`. The UI follows:

- **Season end with `bBrief`:** no dawn card. A season lasts a few seconds, so only
  career news (promoted, moved down, let go) becomes a HUD news toast
  ("You · Year N"), through `UIhUISubsystem::ShowBriefNews` and `safeText`.
- **Milestone card with `bBriefCards`:** it closes by itself MilestoneSeconds
  (+0.25 s) after it shows, unless the player closes it sooner. A per-card serial
  makes sure the timer closes only its own card. The UI then never calls
  `EndMoment` for it, because Gameplay already has.

## 23. Finds in the Notebook: what a later life reads of an earlier one (UI-26)

The Notebook's fourth tab, **Finds**, lists the papers *this* life has read
(registers, headstones, letters, deeds, diaries, newspapers, the Almanac, wills),
and under "Houses that felt like home" the homes a past self lived in that this life has
stood near and felt. Words: `Libs/UI` `Finds` (tested, sim-free).

| Rule | How |
|---|---|
| Knowledge-gated | Only records this life has read: Slice's `UIHSimSubsystem::GetReadRecords()` (SLC-25; Build.cs switches `IH_UI_SIM_READ_RECORDS` on when it appears), until then the records read through the `ReadRecord`/`VisitHeadstone` verbs this life. Both reset when a life ends (TimeSkip, Boot, Ended, a new run). A home shows only after its echo was felt nearby, and only as a feeling ("You lived here once. Only you feel it."), never as something the character can say. |
| Echo amber | Records with `bEcho` (by or about a past self) come first, with an amber bar, an amber heading and Narrative's echo line ("This one feels like yours."). Then the most recently read. |
| The words | `Record::text` exactly as the sim (Narrative) wrote it: line breaks kept, nothing re-cased, at most 40 lines of 600 bytes. Through `ShownString` (a suicide's method out, by subject id and past selves) and then `safeText` per line; one intimate word and the page reads only "Something private happened." |
| Heading | Per record kind, Narrative's `notebook_record_<kind>` (snake_case: `notebook_record_death_record`), with English defaults in `Finds.cpp` until the string tables are wired. Meta: "Year 61 · Town Hall". Worn pages (condition < 40): "Hard to read in places." |
| Narrative keys | `notebook_finds_header`, `notebook_finds_empty`, `notebook_finds_echo`, `notebook_finds_house_header` (NAR-18). |

Subsystem: `GetFinds()` (BlueprintPure, `FIhFindsVM`). Screen: `FindsTabButton`,
`FindsPage`, `FindsList`, `FindsEmptyText`, `FindsHomesHeaderText`,
`FoundHomesList` (all optional for a designer tree), `OnFindsUpdated`.

## 24. The UI's words live in string tables (UI-28, Localization LOC-07)

Agreed with Localization (Docs/Studios/localization.md, asks UI-LOC-2 and UI-LOC-3).

- **Where the English lives:** `Libs/UI/Strings/UI_<Area>.csv`, Unreal string-table
  CSV (`Key,SourceString,Comment,MaxChars`, sorted by key, LF, minimal quoting).
  Keys are `ui.<area>.<id>`, table id `ItsHistory.UI_<Area>`. Every row has a
  translator comment. Localization copies the files byte for byte into
  `Data/Localization/StringTables/` (gather, pseudo, budgets, translations) and
  Slice registers them in Unreal with the other tables; ItsHistoryUI never
  registers them itself.
- **Patterns:** the FText::Format subset of `Libs/Localization`: `{name}` args,
  `{n}|plural(one=...,other=...)`, `|gender` with three forms (neuter = they).
  Names and numbers are always args. Never glue English pieces in code, and never
  put "Apoth/TP" in a row (pass `{credit}`).
- **Code:** `ih::ui::tr("ui.day.title")`, `tr("ui.day.dare_cooldown", {{"seasons", n}})`
  (`ItsHistoryUI/UIText.h`). A key with no row renders as the key itself.
  Libs/UI links four files of Libs/Localization (Plural, Parse, Format,
  StringTable); Unreal compiles them through `Private/Lib/LocLib_<Name>.cpp`.
- **Loading:** standalone builds (ctest; QA's LibFuzz2 from its PR #270) define `IH_UI_STRINGS_DIR`
  and load on first use. Unreal: `IhUI::LoadUiText()` at `UIhUISubsystem::Initialize`
  reads `Content/ItsHistory/Core/Data/UI/` (staged by ItsHistoryUI.Build.cs) or the
  repo's `Libs/UI/Strings`, then overlays
  `Data/Localization/Translations/<culture or language>/UI_<Area>.csv` when present,
  and picks plurals for that culture.
- **Tests** (`UITextTests.cpp`): every table is canonical, valid and listed in
  `uiTextTables()`; every `"ui.*"` key in Libs/UI code has a row and every row is
  used; plural, overlay and missing-key behaviour.
- **Adding a line:** add the row to the area's CSV (or a new `UI_<Area>.csv` plus its
  stem in `uiTextTables()`), use `tr()`, run the UI tests, and tell Localization
  the file list so `loc.py lint-code --update-baseline` shrinks the ratchet.
- **Done so far (batch 1):** DayPlan, HouseKit, SettingsMenu, SkipOverlay,
  LifeLength, DeathRebirth, Notebook (109 rows; the plural asks of UI-LOC-3 for
  these files, the cooldown "Not again for N seasons", and the house stage that
  used the sim's enum text). Still to move: BuildPanels, GameplayCards,
  AchievementCatalog, TimeSkip, Wheel, UICommon, ContentSafety's display lines,
  Signs, HudPeople's clock.
