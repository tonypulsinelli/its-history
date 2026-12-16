# UI studio

*It's History* — a game by **Apoth/TP**.

Creator: Apoth/TP

The UI for *It's History*: HUD, life overview (people), Notebook,
interaction wheel, death card, time-skip, rebirth card, achievements and
accessibility settings. Screen designs (the source for every `WBP_*` below):
**[UI design canvas](https://claude.ai/artifact/HJf9aPYMFVU5Ld8UQ8cbUK)**.

Folder ownership is in [STUDIOS.md](../STUDIOS.md); the Unreal contract is
[INTEGRATION.md](../INTEGRATION.md). The UI studio owns:

| Folder | What it is |
|---|---|
| `Libs/UI/` | Plain C++17 view-model library under the sim core's rules (no engine headers, no exceptions, no RTTI, deterministic). Builds view models from a **const** `ih::World`. Own `CMakeLists.txt`, tested with `ctest`. |
| `Game/Source/ItsHistoryUI/` | UE 5.8 runtime module: CommonUI screens, MVVM view models, the radial menu (Slate), theme data asset, accessibility settings, input, and `UIhUISubsystem`, the UI's door into `ItsHistorySim`. |
| `Game/Content/ItsHistory/UI/` | Widget Blueprints, theme asset, fonts, textures (Git LFS). |
| `SourceArt/UI/` | Source files and `LICENSES.md` for every font and image. |
| `Docs/Studios/UI.md` | This page. |

```
Libs/UI/
  CMakeLists.txt                 standalone: compiles ../../Sim into a private static lib
  Public/ItsHistoryUI/           ContentSafety.h LifeLength.h Settings.h Theme.h ViewModels.h
  Private/                       builders (*.cpp) + UICommon.h
  Tests/UICoreTests.cpp          18 tests (TestFramework.h from Tests/, policies from Runner/)
Game/Source/ItsHistoryUI/
  ItsHistoryUI.Build.cs          IH_UI_USE_RAW_SIM switch, Libs/UI wrappers
  Public/   ItsHistoryUIModule.h IhUITypes.h IhUISubsystem.h IhUISettings.h IhViewModels.h
            IhActivatableScreen.h IhPrimaryLayout.h IhScreens.h IhRadialMenu.h SIhRadialMenu.h
            IhUITheme.h IhAccessibilitySettings.h
  Private/  matching .cpp files, IhUIConverters.h/.cpp (Libs/UI <-> UE, module-private)
  Private/Lib/  IhUILibInclude.h + one UILib_<Name>.cpp wrapper per Libs/UI/Private/<Name>.cpp
```

## 1. Building and testing the library

```sh
cmake -S Libs/UI -B build-ui -DCMAKE_BUILD_TYPE=Release
cmake --build build-ui -j
ctest --test-dir build-ui          # or ./build-ui/its_history_ui_tests [name-filter]
```

The library compiles `Sim/Private/*.cpp` itself (into `ItsHistoryUISimCore`,
with the sim's flags: `-fno-exceptions -fno-rtti -ffp-contract=off`, or
`/GR- /EHs-c- /fp:precise` on MSVC), so it builds without the root project.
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

- **Sim**: mark the API with `IH_API` (already requested by Slice). Then we
  flip `IH_UI_USE_RAW_SIM` to 1 (§5).
- **Slice**: a `UIHSimSubsystem::SetLifePreset(EIHLifePreset)` would be
  cleaner than our `GetMutableDefault<UIHSettings>()->LifePreset = ...` in
  `UIhUISubsystem::StartNewRun` (session only, never saved). Also wanted: a
  way to pick the next birth (birth choice from omens), and needs, if the
  slice grows them.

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
| `HudScreenClass` ... `SettingsScreenClass` | `/Game/ItsHistory/UI/Screens/WBP_<Name>` (table below) |
| `Theme` | `/Game/ItsHistory/UI/Theme/DA_UITheme` |
| `bAutoCreateLayout` | on: layout + HUD for the first local player when a run starts |
| `bAutoScreens` | on: life-beat screens and the wheel open by themselves |
| `bAddInputMappingContext`, `InputMappingPriority` | on, 1 |

Until `WBP_PrimaryLayout` exists the UI stays out of the way and the
placeholder HUD keeps drawing.

## 5. The `IH_UI_USE_RAW_SIM` switch

The Libs/UI builders read `ih::Simulation` directly. They link inside Unreal
only once `Sim/` exports its API with `IH_API` (ItsHistorySim defines
`IH_API=ITSHISTORYSIM_API`; today `Sim/` doesn't use it). So:

- **`IH_UI_USE_RAW_SIM=0` (default, links today).** Only the sim-free Libs/UI files
  are compiled: `AchievementCatalog`, `ContentSafety`, `LifeLength`,
  `Settings`, `Theme`. Every screen is fed from the `IHTypes.h` views. What
  you lose: kin labels (parent, sibling, crush) in People and the wheel, the
  full legacy ledger (children living, remembered by, records written,
  headstone), the time-skip's "people you knew" and culture shifts, parents on
  the rebirth card, birth candidates, and the long ink-topic list (the
  contract offers the 3 newest ink facts plus one past-life slip).
- **`IH_UI_USE_RAW_SIM=1`.** All of Libs/UI is compiled and the builders run on
  `UIHSimSubsystem::GetSimulation()` (never during `TimeSkip`), filling the
  gaps above.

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
handling closes them).

## 7. Widget Blueprints to author

All screens derive from a `UIhActivatableScreen` subclass. **BindWidget**
names are required; *optional* ones may be left out. Layouts, styles and
motion follow the [design canvas](https://claude.ai/artifact/HJf9aPYMFVU5Ld8UQ8cbUK).

| Blueprint (`/Game/ItsHistory/UI/...`) | Parent class | Layer | BindWidget | BindWidgetOptional |
|---|---|---|---|---|
| `Layout/WBP_PrimaryLayout` | `UIhPrimaryLayout` | n/a | `GameLayer`, `GameMenuLayer`, `MenuLayer`, `ModalLayer` (CommonActivatableWidgetStack) | |
| `Screens/WBP_Title` | `UIhTitleScreen` | Menu | `NewRunButton` | `ContinueButton`, `SettingsButton`, `AchievementsButton`, `QuitButton`, `CreatorText` |
| `Screens/WBP_NewRun` | `UIhNewRunScreen` | Menu | `ShortButton`, `StandardButton`, `LongButton`, `BeginButton` | `LifeLengthText` |
| `Screens/WBP_Hud` | `UIhHudScreen` | Game | | `NameText`, `AgeText`, `DateText`, `TimeText`, `TownText`, `SpeedText`, `ActionsText`, `EchoIndicator`, `PauseButton`, `NormalSpeedButton`, `FastSpeedButton`, `FasterSpeedButton`, `NotebookButton`, `LifeOverviewButton` |
| `Screens/WBP_Wheel` | `UIhWheelScreen` | GameMenu | `RadialMenu` (UIhRadialMenu) | `TargetNameText`, `RelationText`, `ReasonText`, `ActionsText`, `EchoText` |
| `Screens/WBP_People` | `UIhPeopleScreen` | GameMenu | | `CountText` |
| `Screens/WBP_Notebook` | `UIhNotebookScreen` | GameMenu | | `InkTabButton`, `PencilTabButton`, `OmensTabButton`, `InkCountText`, `PencilCountText`, `BirthChoiceText` |
| `Screens/WBP_Death` | `UIhDeathScreen` | Menu | `ContinueButton` | `NameText`, `YearsText`, `CauseText`, `EpitaphText`, `LedgerText`, `RunEndText` |
| `Screens/WBP_TimeSkip` | `UIhTimeSkipScreen` | Menu | `ContinueButton` | `GapTitleText`, `YearsText`, `PopulationText` |
| `Screens/WBP_Rebirth` | `UIhRebirthScreen` | Menu | `ContinueButton` | `GapTitleText`, `NameText`, `BirthText`, `ParentsText`, `HouseText` |
| `Screens/WBP_Achievements` | `UIhAchievementsScreen` | Menu | | `CountText` |
| `Screens/WBP_Settings` | `UIhSettingsScreen` | Menu | | `TextScaleSlider`, `UIScaleSlider`, `PaletteButton`, `PaletteText`, `HighContrastCheck`, `ReduceMotionCheck`, `PlainNotebookFontCheck`, `SubtitlesCheck`, `HoldToToggleCheck`, `NarrationCheck`, `AutoPauseCheck`, `FlashingOffCheck`, `ApplyButton` |
| `Theme/DA_UITheme` | `UIhUITheme` (data asset) | | | |

Buttons are `UCommonButtonBase`, text is `UTextBlock`, sliders `USlider`,
toggles `UCheckBox`. Lists (people, ink, pencil, omens, topics, time-skip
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
sold game; record them in `SourceArt/UI/LICENSES.md` when added.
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
  source to say it." and never selectable. The one exception is the
  contract's own past-life **slip** (`FIHVerbOption::bPastLife`): drawn in
  pencil, flagged "A slip: they'll wonder how you could know.", and
  selectable when the sim says it's available.
- **Echo notes are player-only** (EchoAmber), never character knowledge.
- **No romance with minors.** Romance is zeroed in People unless both are
  adults, and the wheel drops `Flirt` unless both the player's character and
  the target are `EIHLifeStage::Adult` or older (the contract's `GetVerbsFor`
  offers it from `Adolescent`; Slice/Sim are asked to match).
- **The town is discovered, not listed.** The time-skip shows at most 5
  building changes, 8 people you knew and 3 headlines.
- **Creator credit** is exactly "Apoth/TP" (`UIHSettings::CreatorCredit`,
  shown on the title screen).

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
- Needs (hunger etc.) and omens have no source in the sim or the contract yet:
  `SetNeeds` and `PushOmen/FulfillOmen` are Blueprint-callable for whoever adds them.
- Birth choice: `UIhRebirthScreen::ChooseCandidate` reports the pick; nothing
  can force the chosen birth yet.
- Text from the sim is runtime English (`FText::FromString`), not localizable.
