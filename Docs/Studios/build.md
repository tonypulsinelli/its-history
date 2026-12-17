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
| `Libs/Build/` | `ihb::` library: catalog and rules (`Catalog.h`), lot plan and save text (`Plan.h`), check and apply one action (`Edit.h`), undo within a build session (`Undo.h`), the time-skip and recognition (`History.h`), townsfolk fixing up their homes (`Town.h`) |
| `Libs/Build/Tools/BuildStory.cpp` | `its_history_build_story`: one soul builds onto 2 Church Lane and comes back twice; read it to judge the feature |
| `Data/Build/catalog.csv` | every piece: footprint, cost, build days, permit, wear rate, keep chance, survivor, signature, kit module |
| `Data/Build/rules.csv` | ages, lot coverage, storeys, permits, demolish and refund shares, lot price and kit discount, the time-skip chances, town builders |

Build and test: `cmake -S Libs/Build -B build/bld && cmake --build build/bld && ctest --test-dir build/bld`.
The test prints `Build plan hash`; GCC, Clang and MSVC must print the same.

## Rules the library keeps

- Sim rules (repo `CLAUDE.md`): plain C++17, no engine headers, no exceptions, no RTTI, no `<random>`, no libm.
- All chances are whole basis points and conditions are whole tenths, so no floating-point rounding can split compilers.
- The library never draws random numbers. The sim passes `GapInput::seed` (one draw from `World::rng`);
  each piece's roll is `rollBp(seed, uid, owner * 2 + n)`, so visiting order never matters.
- The library never moves money. `checkAction()` prices an action and says why not; the sim spends through `PlayerApi`.
- Pieces built by the town have no builder or soul, so no player ever "recognises" them.

## Move and undo

- `Action::move(uid, x, y, floor, side, rot)` picks up a finished piece and puts it down elsewhere, keeping its uid,
  builder, soul, mark, condition, renovator and `builtOn` (so a later life still recognises it). Free, instant, no
  permit, money not checked. Only `movable()` pieces: furniture (indoors and out) and garden beds. Rooms, walls, doors,
  windows, stairs, roofs, porches, pools, paving, fences, trees (rooted; they grow), surfaces, remnants and pieces still
  being built are refused with `CantMove`. The destination gets exactly the placement checks of placing that piece
  there, on the plan without the piece (a sofa may shift onto its own old spot); person rules as for placing it, at
  both ends (a tenant moves things only within their own room).
- `Undo.h`: a `UndoLog` of the edits made since entering build mode, like Sims: `applyRecorded()` (or `record()` with
  the amount actually paid) keeps the plan text before each edit, `canUndo(log, today)` holds only while the last edit
  was made today, and `undo(log, plan, today, &refund)` restores the plan exactly (next uid too) and returns what was
  paid: positive gives money back, negative takes a furniture refund back. A permit fee comes back only if the caller
  put it into that edit's `paid`; a filed permit is never un-filed. 64 edits at most (oldest dropped); an edit on a new
  day drops the old day's entries; `clear()` when leaving build mode or when anything else changes the plan.

## Buy catalog (BLD-12)

`Data/Build/catalog.csv` is the one buy catalog: 85 pieces. Prices live in its `cost` column.
- Building pieces use the GPL-07 prices (×15).
- Furniture follows Gameplay's tiers in weeks of take-home wage (about 20 a week):
  - everyday 10-30 (poster, plant, lamp, bin)
  - household 40-80 (chairs, desk, wardrobe, toilet)
  - big-ticket 100-200 (sofa, fridge, TV, bathtub)
  - heirloom 500-1000 (piano, grandfather clock, jukebox)

BLD-12 added these pieces:
- 28 indoor pieces matching Interiors' prop groups (props.csv `catalog` links a prop to its buy piece). 26 of them draw Interiors' own prop mesh: their `kit_module` is `INT:<propId>`, which means `/Game/ItsHistory/Interiors/Props/SM_INT_<propId>` at its props.csv size (cm, w across the front, d front to back), never stretched. This follows World's advice, so the house and the buy screen show the same piece. The magazine rack and wall shelves stay `TBD:` until Interiors makes them.
- 8 yard pieces that use World's street kit meshes already (picnic table, basketball hoop, bike rack, planter, hose reel, trash and recycling bins, kid's bike).
- Two tree kinds (birch, pine).

Town builders only pick outdoor furniture and trees, so a TBD piece never appears in the town on its own.

**Who renovates between lives (BLD-13).** A gap owner renovates worn pieces only if the household holds `renovate_min_wealth` = 12,000. That is about the richest third of homes in the middle of a run (sim-only run, seeds 1-4: the median household holds about 2k after 10 years and 15k after 80; 12k sits at about the 67th percentile at 40-50 years). Wealth in the sim keeps growing, because nothing spends it down yet (Gameplay has raised this with Sim). So late in a long run, more homes pass the bar. If a wealth sink lands, check this bar again.

## Empty lots (BLD-06)

A player can buy an empty lot and build a whole new house on it (Apoth/TP, 16 Dec 2026). In `Edit.h`:

- `lotPrice(lot, rules)`: cells x `lot_price_per_cell` (90, about a tenth of a room; GPL-07 prices: room 900, permit 225), twice that for shop and civic lots.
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

## Town builders

The town changes around the player: townsfolk households renovate and extend
their own homes over the years, so a later life finds the street different, and
some of it is the player's past-life work, fixed up by someone else.

Library (`Town.h`):

- `townProject(plan, cat, rules, owner, seed)`: at most one project a year for the household
  that lives in (and so owns) the building. `owner` is its eldest adult (soul `kNobody`, the
  household's wealth). Nothing for children, teens, tenants or a household with no money.
  Otherwise a project happens with `town_project_chance_bp` (800 = 8% a building a year) and
  costs at most `town_project_max_cost_pct` (25%) of the household's wealth, whole units, permit
  fee included. Choices use `rollBp`/`mix` only, no floats.
- Need first: a remnant rebuilt (a pool outline becomes a pool again) or a structure or yard
  piece below `town_worn_below_pct` (50%) restored, the most worn most likely. A worn roof the
  town or a townsperson built gets a new roof style; a player's roof is only restored. Decor is
  left alone. Otherwise `town_extension_share_bp` (1000 = 10%) of projects try an extra room
  (ground or upper floor), and the rest a yard thing: porch or deck, pool, paving, fence or hedge,
  garden bed, tree, outdoor furniture (category, then piece, then spot).
- It never demolishes, never places a signature piece, and never replaces a player's piece:
  a player's past-life work is only ever **restored** (`Action::restore(uid)`, new in `Edit.h`),
  which keeps builder, soul and mark and sets `Piece::renovator`, so `recognise()` says
  `restoredByOther`. Restore: a worn piece back to new for the worn share of its price, no permit;
  a remnant rebuilt where it stood for its full price, build days and permit, if the spot is free.
- Permits (decision): with `town_npc_permits` 1 (default) the town grants a townsperson's permit
  by itself; the fee is part of the cost and the piece goes up at once (the household filed it
  during the year). With 0 they never pick permit pieces.
- `townProjectRolls(rules, seed)`: the first roll alone, so a caller can skip loading a plan.
- `applyTownProject(plan, cat, rules, owner, project)`: all or nothing; `Verdict::cost` is the
  whole bill (pieces plus one permit fee).

Unreal (`IHBuildTownBuilders.cpp`): Sim/ can't depend on Libs/, so Build drives it, like ageing.

- Once per in-game year (`HandleStepped` -> `StepTownBuilders`, `World::year()`; a long
  fast-forward catches up at most 5 years): every building with an occupant household that isn't
  the player's and isn't an empty lot rolls with a seed from the run seed, the year and the
  building id. Only on a hit is the plan loaded (`PlanFor`: cached, else the sim's, else the
  town's starting house, stored at once). The project is applied, the household charged,
  `PushPlanToSim`, `OnPlanChanged`.
- Once per gap year in `AgeThroughSkip` (in `OnTimeSkipResolved`, never during the skip worker),
  before `ageThroughGap()`: the household living there at the end of the gap stands in for the
  gap's owners (eldest adult at that year's age, today's wealth less what it spent in earlier gap
  years). Not on a lot that fell and was rebuilt in the gap. Only plans the sim stores (or the
  cache holds) are touched. The same household (eldest adult, wealth) is now the gap's
  `OwnerSpan` instead of the unknown stranger, so it never tears out what it just built.
- Money: the sim can't spend an NPC household's money yet. With `IHB_SIM_SPEND_HH` (below)
  each project is charged and skipped if refused; until then projects are free (the 25% cap still
  limits what they choose). The log says `Build: household N built porch on building M (30)`.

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
| BLD-07 | Sim | Town builders: `bool spendForHousehold(HouseholdId, double amount)` on `Simulation` (or `PlayerApi`): take `amount` from that household's wealth, false and nothing taken if it can't pay. Build calls it for townsfolk renovations (`IHB_SIM_SPEND_HH`). Later: owner history per building for the gap (who lived there which years) and a `World::rng` draw per year, so the gap's projects use the real owners. |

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
from run, life and building and one owner per lived-in building: the household
living there now, or an unknown stranger; a sim `World::rng` draw and the real
owners can be passed in later). Before ageing, the town builders run once per
gap year (see "Town builders"). A lot whose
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
| `IHB_SIM_SPEND_HH` | `bool spendForHousehold(HouseholdId, double amount)` (town builders: a townsfolk household pays for its project; without it projects are free) |

The subsystem talks to the sim only through those calls: it writes plans and
spending to the sim once the SET and SPEND hooks exist, and otherwise reads
`ih::Simulation` read-only, never held, and never during the time-skip (no plan
is cached while the sim can't be read). Build mode closes when the player stops
living (death, end of run, new run), and plans age only when a skip passed years.

**Kit meshes in build mode (BLD-04, Unreal).** `AIHBuildPreview` draws each piece with World art's kit mesh from `/Game/ItsHistory/World/Kit/<name>`, one instanced component per mesh with Wear in custom data 0. The kit table (`Private/IHBuildKit.{h,cpp}`) is read once from `Data/World/kit.json` plus its `module_files`. The catalog's `kit_module` picks the module: the first of an `A+B` composite is the main mesh, the rest go at the same spot. Heights follow World's BuildingKit.md "Floors": the ground storey's walking level is the plinth top (40 cm; the plinth stands on grade, the 20 cm floor sits inside it 1 cm proud), each storey 300 above; walls, doors, windows, stairs and indoor furniture stand on the storey base, yard pieces and fences on grade. Wear goes in per-instance custom data 0 (the kit masters read `saturate(Wear + PerInstanceCustomData[0])`). `catalog_variant` picks the variant (`pool_small` → `SM_Pool_Small`). Remnants, and pieces at `ruin` or `empty_lot`, use `<id>_Remnant` / `<id>_<Size>Remnant` when it exists. Rotation 0 faces the street; edge pieces sit centred on their cell edge facing out; below-grade modules sit at grade minus `grade_z`. A mesh is scaled only if its footprint is off by more than 1 cm (logged once). A piece whose mesh isn't imported falls back to the coloured block, with one warning per mesh. Under construction shows a yellow scaffold frame; remnants (grey) and past-life work (echo amber) get a thin outline. `ih.build.kitmeshes 0` switches back to blocks only.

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
change the floor (-1 basement to 3); **Delete** picks the demolish tool; **M** picks the move tool
(click picks up furniture or a garden bed, click again puts it down, free and
instant); **Ctrl+Z** undoes today's last edit in this session for a full refund
(`CanUndo` / `GetUndoLabel` / `UndoLastEdit` on the subsystem for UI's button;
`ih.build.move`, `ih.build.undo` on the console; a used permit isn't given back, so an undone room needs a new filing; moving in, a new day or leaving build mode makes the work final); **B** leaves
build mode. Esc stays UI's back action, so closing the build-buy screen should call
`EndBuildMode`. **Build camera:** while it drives, the preview also blends the view
(0.35 s) to its own `AIHBuildCamera` over the lot (pitch -50°, arm 2200) and back to
the previous view target on leaving. Its keys sit in `IMC_ItsHistoryBuildCamera` (same
priority, only while the camera is up, so they shadow Slice's camera keys):
**WASD / arrows** pan, **mouse wheel** (or = / -) zoom, **Q / E** turn 45°, **Home**
re-centres, **right-drag** orbits, **middle-drag** pans. The focus stays on the lot
(plus 6 m) and follows the working floor. Move input is ignored while building. UI
buttons: the subsystem's `SetBuildCameraZoom(0..1)`, `RotateBuildCamera(Steps)`,
`RecentreBuildCamera()`. `ih.build.camera 0` keeps the player's camera. Console: `ih.build.begin [BuildingId]` (default: the player's home),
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
