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
| `Data/Build/rules.csv` | ages, lot coverage, storeys, permits, demolish and refund shares, lot price and kit discount, the time-skip chances |

Build and test: `cmake -S Libs/Build -B build/bld && cmake --build build/bld && ctest --test-dir build/bld`.
The test prints `Build plan hash`; GCC, Clang and MSVC must print the same.

## Rules the library keeps

- Sim rules (repo `CLAUDE.md`): plain C++17, no engine headers, no exceptions, no RTTI, no `<random>`, no libm.
- All chances are whole basis points and conditions are whole tenths, so no floating-point rounding can split compilers.
- The library never draws random numbers. The sim passes `GapInput::seed` (one draw from `World::rng`);
  each piece's roll is `rollBp(seed, uid, owner * 2 + n)`, so visiting order never matters.
- The library never moves money. `checkAction()` prices an action and says why not; the sim spends through `PlayerApi`.
- Pieces built by the town have no builder or soul, so no player ever "recognises" them.

## Empty lots (BLD-06)

A player can buy an empty lot and build a whole new house on it (Apoth/TP, 16 Dec 2026). In `Edit.h`:

- `lotPrice(lot, rules)`: cells x `lot_price_per_cell` (20, about a third of a room), twice that for shop and civic lots.
- `houseKit(plan, cat, rules, rooms, storeys)`: place actions for a compact starter house (`rooms` ground rooms, each
  upper floor over the whole footprint, stairs, a street-facing front door, windows, a gable roof). Same layout code as
  `startingPlan()`: centred just behind the setback, moved aside or back if a tree or fence is in the way, shrunk to the
  coverage and storey rules. Empty when not even one room fits.
- `priceKit(plan, cat, rules, who, kit)`: one price for the lot of actions, `kit_discount_pct` (10%) off the pieces,
  longest build time, one permit fee for the whole kit if any piece needs one (reported, not refused), and the first hard refusal (NotOwner,
  TeenInteriorOnly, Occupied, CantAfford on the total...). On an empty lot the building's condition doesn't matter.
- `applyKit(...)`: all or nothing; needs `permitGranted` like `apply()`.
- `habitable(plan, cat, today, &why)`: a finished ground room, a finished door from it to the outside, a finished roof.
  Remnants don't count. `why` is a short reason for the UI.

The library still never moves money: the sim charges `lotPrice` and the kit's cost.

## What other studios need to do (cards on the board)

| Card | Studio | Ask |
|---|---|---|
| BLD-05 / COL-12, COL-16 | Sim | Store one `ihb::Plan` per building (save text in the run save). Add `PlayerApi` verbs: `buildCheck`, `build` (spend, permit filing with a `permit_days` wait), `demolish`. Seed each building with `startingPlan()`. In `resolveAfterlife()`, call `ageThroughGap()` per building with one `World::rng` draw, the owner households in the gap (wealth, opinion of each builder, kin) and the end condition; raise facts for Demolished/Renovated pieces by souls. On focus, call `recognise()` for the player's soul and raise an Echo fact for strength >= 60. Permits become town hall records. NPC households use `checkAction()`/`apply()` too. |
| BLD-06 | Sim | Lot ownership per building, separate from living there (an empty lot can be owned by a household that lives elsewhere). `PlayerApi::buyLot(BuildingId)` charging `ihb::lotPrice()`. `PlayerApi::moveHome(BuildingId)` (Build checks `habitable()` first). A building leaves the EmptyLot stage (and its condition resets) once its plan is habitable. |
| COL-14 | Town | Lot size comes from `lots.json` parcels: `lotFromParcel(size[0], size[1], slope, zoning)`, 3 m cells. Pools need `slope` <= 120 cm. |
| BLD-04 / COL-13 | World art | Done (#106): every catalog piece has a kit module (`Data/World/kit_build.json`; `pool_small` uses `SM_Pool` variant small). New pieces need a module too, or a `TBD:` prefix until they have one. Built pieces take the same `Wear` parameter as their building, from `Piece::condition10`. Remnants: pool outline, basement hole, initials step, tree. |
| COL-15 | UI | Build and buy panels: `availability()` greys catalog entries, `checkAction()` gives the cost tag, build days, permit fee and `refusalText()`. Echo amber for `recognise()` hits. |
| BLD-03 | Slice + Build | `Game/Source/ItsHistoryBuild/`: cursor, ghost preview, place kit meshes per piece, under-construction scaffolding until `readyOn`. Built after the sim stores plans. |
| COL-16 | Gameplay | When the player may enter build mode (time of day, needs), and how long building takes the player. |

## Using it from Unreal

Call `ihb::checkAction()`, not `ihb::check()`. Unreal's `check` macro would
swallow the old name; `Edit.h` hides it wherever that macro is defined, so
`Edit.h` can be included after `CoreMinimal.h` with no `push_macro` guard.

## Decisions (Apoth/TP, 16 Dec 2026)

- Room grid of 3 m cells; furniture on a 50 cm snap.
- A whole new house on an empty lot: yes (phase 2, once the sim sells lots). Library side done (BLD-06).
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
| `IHB_SIM_LOT_OWNER` | `HouseholdId lotOwner(BuildingId) const` (BLD-06: owner of a lot, lived in or not) |
| `IHB_SIM_BUY_LOT` | `bool buyLot(BuildingId, double price)` (BLD-06: Build passes `ihb::lotPrice`; without it the sim charges its default) |
| `IHB_SIM_MOVE_HOME` | `bool moveHome(BuildingId)` (BLD-06: Build checks `habitable()` first) |
| `IHB_SIM_MARK_BUILT` | `void markBuilt(BuildingId)` (BLD-06: called each step for a habitable plan on an empty or ruined lot) |

The subsystem talks to the sim only through those calls: it writes plans and
spending to the sim once the SET and SPEND hooks exist, and otherwise reads
`ih::Simulation` read-only, never held, and never during the time-skip (no plan
is cached while the sim can't be read). Build mode closes when the player stops
living (death, end of run, new run), and plans age only when a skip passed years.

**Empty lots (BLD-06).** `GetLotPrice`, `BuyLot`, `CheckHouseKit(Rooms, Storeys)`,
`BuildHouseKit(Rooms, Storeys)` (one permit filing for the whole house, then all
or nothing), `IsHabitable` and `MoveIn`. Buying and moving answer "not in the game
yet" until the sim's hooks above exist. On an empty lot the building's condition
doesn't block building.

**Playing it.** While build mode is open, `AIHBuildPreview` drives itself from the
first local player (`bDriveFromLocalPlayer`, on by default; Slice can call
`SetDriveFromLocalPlayer(false)` and feed `AimFromRay` / `Confirm` itself). Each
tick it projects the mouse onto the working floor. It pushes its own Enhanced Input
context, `IMC_ItsHistoryBuild` (priority 2, above Slice's 0 and UI's 1): **left
mouse** places, files the permit or demolishes; **R** rotates; **PageUp / PageDown**
change the floor (-1 basement to 3); **Delete** picks the demolish tool; **B** leaves
build mode. Esc stays UI's back action, so closing the build-buy screen should call
`EndBuildMode`. Console: `ih.build.begin [BuildingId]` (default: the player's home),
`ih.build.end`, `ih.build.tool <pieceId>` (no id lists the catalog),
`ih.build.demolish`, `ih.build.plan [BuildingId]`. Refusals are logged in plain words.

**How UI binds** (to `UIHBuildSubsystem` only): `OnBuildModeChanged(BuildingId)`
opens the build-buy screen (-1 closes it); `OnPlanChanged(BuildingId)` →
`GetBuildContext(BuildingId, Plan, Who)` → `UIhBuildBuyScreen::SetBuildContext`;
the screen's `OnPieceChosen` → `SetToolFromUI`; `OnBuildCursorChanged(Action,
Verdict)` → `SetHoveredDemolish(Action.PieceUid)` when `Action.bDemolish`, else
`SetHoveredPlacement(Action.Piece, Action.X, Action.Y, Action.Floor, Rot)` with Rot
= `int32(Action.Side)` for edge pieces (N/E/S/W = 0..3) and `Action.Rotation` for
the rest. An empty `Piece` with `bDemolish` false means `ClearHovered`.
