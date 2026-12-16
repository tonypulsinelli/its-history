# Build studio (BLD): build and buy mode

*It's History*, a game by **Apoth/TP**. Design doc (Claude Doc):
"It's History: Build mode design", https://claude.ai/artifact/LAZLtNcFs3QnbgugpQRRzr

Adults who own a home can extend and remodel it (rooms, upper floors,
basements, walls, doors, windows, stairs, roofs), add a porch, pool, paving,
fences, garden and trees, and furnish it. Every piece remembers who built it
and their soul, wears with its building, and is kept, renovated, replaced or
torn out by later owners between lives. A later incarnation can recognise
what survives.

## What lives where

| Path | What |
|---|---|
| `Libs/Build/` | `ihb::` library: catalog and rules (`Catalog.h`), lot plan and save text (`Plan.h`), check and apply one action (`Edit.h`), the time-skip and recognition (`History.h`) |
| `Libs/Build/Tools/BuildStory.cpp` | `its_history_build_story`: one soul builds onto 2 Church Lane and comes back twice; read it to judge the feature |
| `Data/Build/catalog.csv` | every piece: footprint, cost, build days, permit, wear rate, keep chance, survivor, signature, kit module |
| `Data/Build/rules.csv` | ages, lot coverage, storeys, permits, demolish and refund shares, the time-skip chances |

Build and test: `cmake -S Libs/Build -B build/bld && cmake --build build/bld && ctest --test-dir build/bld`.
The test prints `Build plan hash`; GCC, Clang and MSVC must print the same.

## Rules the library keeps

- Sim rules (repo `CLAUDE.md`): plain C++17, no engine headers, no exceptions, no RTTI, no `<random>`, no libm.
- All chances are whole basis points and conditions are whole tenths, so no floating-point rounding can split compilers.
- The library never draws random numbers. The sim passes `GapInput::seed` (one draw from `World::rng`);
  each piece's roll is `rollBp(seed, uid, owner * 2 + n)`, so visiting order never matters.
- The library never moves money. `checkAction()` prices an action and says why not; the sim spends through `PlayerApi`.
- Pieces built by the town have no builder or soul, so no player ever "recognises" them.

## What other studios need to do (cards on the board)

| Card | Studio | Ask |
|---|---|---|
| BLD-05 / COL-12, COL-16 | Sim | Store one `ihb::Plan` per building (save text in the run save). Add `PlayerApi` verbs: `buildCheck`, `build` (spend, permit filing with a `permit_days` wait), `demolish`. Seed each building with `startingPlan()`. In `resolveAfterlife()`, call `ageThroughGap()` per building with one `World::rng` draw, the owner households in the gap (wealth, opinion of each builder, kin) and the end condition; raise facts for Demolished/Renovated pieces by souls. On focus, call `recognise()` for the player's soul and raise an Echo fact for strength >= 60. Permits become town hall records. NPC households use `checkAction()`/`apply()` too. |
| COL-14 | Town | Lot size comes from `lots.json` parcels: `lotFromParcel(size[0], size[1], slope, zoning)`, 3 m cells. Pools need `slope` <= 120 cm. |
| BLD-04 / COL-13 | World art | Modules marked `TBD:` in `catalog.csv` (basement, stairs, deck, pool, paths, hedge, garden wall, beds, tree, treehouse, furniture). Built pieces take the same `Wear` parameter as their building, from `Piece::condition10`. Remnants: pool outline, basement hole, initials step, tree. |
| COL-15 | UI | Build and buy panels: `availability()` greys catalog entries, `checkAction()` gives the cost tag, build days, permit fee and `refusalText()`. Echo amber for `recognise()` hits. |
| BLD-03 | Slice + Build | `Game/Source/ItsHistoryBuild/`: cursor, ghost preview, place kit meshes per piece, under-construction scaffolding until `readyOn`. Built after the sim stores plans. |
| COL-16 | Gameplay | When the player may enter build mode (time of day, needs), and how long building takes the player. |

## Using it from Unreal

Call `ihb::checkAction()`, not `ihb::check()`. Unreal's `check` macro would
swallow the old name; `Edit.h` hides it wherever that macro is defined, so
`Edit.h` can be included after `CoreMinimal.h` with no `push_macro` guard.

## Decisions (Apoth/TP, 16 Dec 2026)

- Room grid of 3 m cells; furniture on a 50 cm snap.
- A whole new house on an empty lot: yes (phase 2, once the sim sells lots).
- Cash only for now; loans and mortgages are a later phase (ops card for the next gate review).
- Teens (13-17): any interior work anywhere in the home (catalog pieces marked `teen`), no additions.
- Heritage listing: a rare civic event can list a building (`GapInput::listed`); later owners then
  remove only `listed_keep_pct` (25%) as often.

## Unreal module (BLD-03): `Game/Source/ItsHistoryBuild/`

Built with Slice. Registering it in `Game/ItsHistory.uproject` and both targets is
Slice's change: `SourceArt/Build/Slice/register-build-module.patch` has it ready
(`git apply` it). For packaged builds, Slice copies `Data/Build/*.csv` (and Town's
`Data/Town/lots.json`) into `Content/ItsHistory/Core/Data/`; the editor reads the
repo's `Data/` directly.

| Type | What |
|---|---|
| `UIHBuildSubsystem` (GameInstance subsystem) | One `ihb::Plan` per sim building, seeded with `startingPlan()` from Town's parcel (`lots.json`, by address) or the building actor's footprint. `BeginBuildMode(BuildingId)` / `EndBuildMode()`, `GetCatalog()` (with `availability()`), `CheckAction()` / `DoAction()` (`checkAction` + `apply`; a piece that needs a permit files one first, granted after `permit_days` sim days), `GetPieces()`, `GetLotCells()`, `GetEchoes()` (past-life work), `GetSpendableWealth()`, `GetPlanText()` / `SetPlanText()`. Events `OnPlanChanged`, `OnBuildModeChanged`. |
| `AIHBuildPreview` | Spawned at the building actor in build mode. Draws every piece as a placeholder block (one instanced component per look; custom data 0 = Wear). Remnants pencil grey, unfinished pieces scaffold yellow, past-life work Echo amber. Cursor: `SetTool(Piece)`, `SetDemolishTool()`, `Rotate()`, `SetFloor()`, `SetMark()`, `AimFromRay(Origin, Dir)` or `AimAt(World)`, `Confirm()`; the ghost is green (allowed), ink blue (allowed once the permit comes through) or red, and `GetCursorVerdict()` carries price, days and reason for UI. |
| `FIHBuildAction`, `FIHBuildVerdict`, `FIHBuildCatalogItem`, `FIHBuildPieceView`, `FIHBuildEcho`, `EIHBuildCategory`, `EIHBuildSide` | Blueprint views of the library types (`IHBuildTypes.h`). |

**Who ages plans: Build.** `Sim/` can't depend on `Libs/`, so the sim only stores
each plan's text. After a time-skip with years in it, the subsystem reads every
stored plan, runs `ageThroughGap()` and writes it back (today with a seed hashed
from run, life and building and one unknown owner per lived-in building; a sim
`World::rng` draw and the real owners can be passed in later). A lot whose
`Building::generation` changed is aged through its fall first (survivors become
remnants), then gets the town's new house; old pieces are kept as `Replaced`.

**Stand-ins until BLD-05 lands.** Without the sim hooks the subsystem keeps the
plans itself and keeps a per-household spending ledger subtracted from the sim's
wealth. `ItsHistoryBuild.Build.cs` switches each over to the sim when its
signature appears in `Sim/Public/ItsHistory/Simulation.h`. Payments are made
before the build and refused as `CantAfford` if `spendOnBuilding` says no:

| Define | Signature the sim adds (on `PlayerApi` or `Simulation`) |
|---|---|
| `IHB_SIM_PLAN_GET` | `std::string buildingPlanText(BuildingId) const` (empty = no plan yet) |
| `IHB_SIM_PLAN_SET` | `void setBuildingPlanText(BuildingId, const std::string&)` |
| `IHB_SIM_SPEND` | `bool spendOnBuilding(double amount)` (negative = refund to the player's household) |

The subsystem talks to the sim only through those calls: it writes plans and
spending to the sim once the SET and SPEND hooks exist, and otherwise reads
`ih::Simulation` read-only, never held, and never during the time-skip (no plan
is cached while the sim can't be read). Build mode closes when the player stops
living (death, end of run, new run), and plans age only when a skip passed years.

**Input** is Slice's (controller) and UI's (panels): neither is wired yet. The
cursor needs a mouse ray each frame (`AimFromRay`) and a click (`Confirm`).
