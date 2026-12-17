# Interiors bible (INT)

*It's History*, a game by **Apoth/TP**. Look: **Lived-in Real** (scanned surfaces, real light,
our warm palette, per-life grades). Everyone wears conventional dress; nothing intimate is ever
shown (a bed is a bed, made or unmade).

## What a room has to do

A room is the most personal thing a life leaves behind. In *It's History* you can walk back into
a house you lived in forty years ago, as someone else, and the room has to remember you without
saying so. So every interior is built from three layers:

1. **The bones** (hand-dressed slots, `Data/Interiors/slots.csv`). Each piece of furniture has a
   place an interior designer chose: the sofa faces the fire, the sink sits under the window. The
   *place* never changes; *which* sofa stands there depends on who lives here (a floral sofa with
   antimacassars for the widow, brown corduroy for the young family, leather if they're well off).
2. **The story** (`clutter.csv`, `records.csv`). Small things that say who lives here now: toys,
   a school bag, sympathy cards the spring someone died, pill bottles, a half-done crossword, the
   reporter's notebook, muddy mill boots by the back door. Readable records from the sim (a diary,
   a bundle of letters, a sealed letter never sent, the deed) are placed where a person would keep
   them, tucked away while someone lives there, turned out once the house is left.
3. **The years** (`looks.csv`, `params.csv`, Wear columns in `props.csv`). Dust, fading, scuffs,
   damp and peeling paper come from the building's Wear. In an empty house the heirs carry off
   what's worth taking, cover the rest with dust sheets, and things slowly fall over.

And one thread through all of it: **Echo**. If one of the player's past lives lived here, someone
kept something of theirs: a photo on the mantel, a portrait, a tin of keepsakes hidden in the back
room. Echo objects carry the Echo amber glint (`#E8A33D`), the only UI colour allowed in the world.

## The three looks (INT-01)

World art's seven building stages map onto three interior looks (Wear = 100 - sim condition):

| Look | Stages (Wear) | What you see |
|---|---|---|
| **Kept** | new, kept (0-20) | Cared for. Colours rich, floors waxed, lamps all work, curtains open, fresh flowers if anyone here is that sort. Clutter is *current*: today's paper, a mug still warm, toys mid-game. |
| **Worn** | worn, shabby (20-60) | Tired. Wallpaper sun-faded on the window side, rug worn through at the door, scuffs at hand height, a bulb or two gone (Lights 0.78 at Wear 46), cobwebs in the high corners, a damp stain under the bathroom. Still lived in, still loved. |
| **Derelict** | derelict, ruin (60-95) | Left. Dust thick on every top (dust settles on up-facing faces), lights dead, curtains rotten, leaves and broken glass blown in, mail piled under the door, sheets over the sofa and bed, chairs gone, a bookcase face-down. A ruin has lost its upper floor; an empty lot has no interior. |

Material parameters by Wear (`params.csv`, set as scalars on interior materials):
`Dust`, `Fade`, `Grime`, `Scuff`, `Peel`, `Damp`, `Lights` (share of lamps still working; 0 in an
empty house).

## The proof house: one house over three lives

`Libs/Interiors/Tools/Proof.h` dresses World art's House A for three households, so the three
looks also read as one story:

- **Kept (Wear 12):** a young married couple (she works at the Diner and reads; he's at the Lumber
  Mill), their nine-year-old (that's you) and a baby. Playpen where the coffee table was, high chair,
  crib in the back room, bunk bed, planets poster, mill boots by the back door, a diner apron on the
  kitchen hook, ten toys on the floors.
- **Worn (Wear 46):** forty years on, the mother at 74, widowed this spring. Sympathy cards on the
  mantel, the same vase of flowers dead, crossword, knitting, pill bottles on the kitchen counter,
  her diary on the nightstand. The back room is her study now. She kept a photo of the child you were on the mantel,
  and a tin of your keepsakes is still in the back room (Echo).
- **Derelict (Wear 71):** years after her death. Nobody lives here. Her furniture is still hers (the
  floral sofa, under a sheet), 16 pieces carried off, 5 knocked over, cobwebs, damp, peel, glass,
  leaves. Her diary and a letter she never sent lie on the desk in the front bedroom (your old
  room), the deed on her study desk. Your photo is still on the mantel.

Plan of all six floors: [house_a_looks.svg](house_a_looks.svg) (regenerate with
`SourceArt/Interiors/Tools/plan_svg.py`).

## Rules the dresser keeps

- **Deterministic.** Every choice is seeded from `hash(building id, generation, rule, slot)`, never
  from time or a frame. The same house with the same family always dresses the same way; a house
  rebuilt (new generation) dresses fresh. GCC and Clang print the same `Interior hash`; MSVC is
  checked on Tony's PC through Slice's build.
- **The player's things win.** A piece the player placed in build mode (`House::blocked`, from
  `Libs/Build` plans) empties the slot under it. Buyable props name their Build catalog id, so a
  bought sofa and a dressed sofa are the same mesh.
- **An empty house keeps its last owner's things** (`House::lastTags`), not a stranger's.
- **Raised things follow their support.** A lamp whose side table was carried off or knocked over
  is on the floor.
- **Fallen furniture lands inside the room**, or stays standing (it's leaning on the wall).
- **Floor clutter keeps off stairs, door swings and walk lines** (`keepout.csv`).
- **Echo things are one of a kind** (`house_max` 1).
- **One recipe, many workplaces.** A slot whose prop depends on the business names a group with
  `job_` variants; a slot only one business has says so in its own `needs`, written so two can
  never both hold (`job_clinic`, `job_newspaper+!job_clinic`, `!job_clinic+!job_newspaper`).

## Workplaces (INT-04)

World art's kit builds every sim building from a recipe (`Data/World/kit.json`
`assembly.sim_kind_to_recipe`). INT-04 dresses the three that people work or learn in, from the same
files as House A (rows with house `storefront`, `diner`, `school` in `rooms.csv`, `keepout.csv`,
`slots.csv`). Ground floors are fully dressed; plans: [storefront_looks.svg](storefront_looks.svg),
[diner_looks.svg](diner_looks.svg), [school_looks.svg](school_looks.svg).

- **Storefront** (Corner Store, Clinic, Newspaper, and any workplace the kit falls back to it for).
  One recipe, three shop floors, chosen by the `job_` tag: the **Corner Store** by default (aisle
  shelves, wall shelving, two drinks coolers, ice-cream freezer, bread rack, magazine spinner, sweets,
  gumball machine, counter and till), the **Clinic** (`job_clinic`: waiting chairs and table, a
  screened examination couch, scale, trolley, medicine cabinet, eye chart, the doctor's desk and
  files) or the **Newspaper** (`job_newspaper`: four desks with typewriters, a paste-up light table,
  the wire teleprinter, filing cabinets, a cork board, bundles of today's paper). The counter, till,
  back shelves and window displays are one slot each whose prop changes with the job. Behind: a
  stockroom (racks whose contents follow the job) and the back hall with a U stair. Upstairs is the
  owner's flat (front room, kitchen, bedroom, bathroom, dressed by the same house rules) and a
  storeroom over the shop (old stock, or old files). The shop storey is 400 cm (kit
  `storey_commercial_ground`), so the flat's floor is at z 460: `storeys.csv`.
- **Diner**: one storey. Five red vinyl booths (three in the front window, two on the side wall), a
  long counter with seven chrome stools, the back bar (coffee machine, pie case, milkshake mixer),
  jukebox, letter board of made-up dishes, chrome pendants. Behind a swing door the kitchen
  (griddle, fryer, range, prep table, dish sink, reach-in, ticket rail), a washroom and a dry store.
  The two rounded front corners stay clear.
- **School**: front hall (lockers, coat pegs, trophy cabinet, drinking fountain, U stair), the
  infants' classroom and the school hall (stage, piano, benches, wall bars, mats, vaulting box,
  honour board of years) downstairs; the seniors' and juniors' classrooms and the staff room upstairs.
  Each classroom: chalkboard, teacher's desk and chair, twelve pupils' desks and chairs, stationery
  cupboard, reading shelf, map and charts, radiators, strip lights.

Clutter for the new room kinds: stock faced up on shelves and in the window, penny sweets and the
receipt spike on the counter, waiting-room magazines, typed copy and paper bundles; menus, coffee,
sugar pourers, pie and plates in the diner, a fresh pot on the warmer, pans on the line, an apron on
its hook; exercise books on every desk, chalk, a globe, an apple for the teacher, piles of marking,
school bags, balls in the hall, trophies. When a workplace is shut: the shelves picked half bare, stock
(or files, or old editions) knocked onto the floor, stools over, chairs put up on the desks, books
swept off them, a menu or two left out, no coffee. No graffiti, no words anywhere but made-up ones.
Echo: a snapshot of someone you were pinned behind the diner counter; your initials carved in a desk
lid; in the storefront's flat, the same photo rule as a home.

### How Unreal fills `ihi::House` for a workplace

No new fields: a workplace is a House whose household is its staff.

| `House` field | Storefront / Diner (sim `BuildingKind::Workplace`) | School (`BuildingKind::School`) |
|---|---|---|
| `recipe` | `kit.json` `sim_kind_to_recipe.Workplace[Building::name's workplace]` (unknown: `storefront`) | `school` |
| `buildingId`, `generation`, `wear` | as for a house (`wear` = 100 - `Building::condition`) | same |
| `occupants` | living people whose `Person::workplace` is this building, `job` = the workplace name; **empty when `Building::open` is false** | living children of school age (`population.schoolStartAge` .. `schoolEndAge`), empty when the school is closed |
| `extraTags` | always `workplace` and `job_<workplace name in snake case>` (`job_corner_store`, `job_clinic`, `job_newspaper`, `job_diner`), open or shut, so a closed clinic still looks like a clinic | `workplace` |
| `lastTags` | `tagsFor` of the staff on the day it closed (keeps e.g. the doctor's `educated` oak desk) | `tagsFor` of the last pupils |
| `pastSelf` | one of the player's past incarnations worked here | one went to school here |
| `records` | sim Records whose location is this building (the Newspaper's kept editions land on its paste-up table) | same |
| `married`, `hadChildren`, `daysSinceDeath` | leave false / false / -1 | same |
| `wealth` | leave the default 120 (neither `poor` nor `wealthy`) | same |
| `blocked` | Build plans on the lot, as for a house | same |

So `vacant` means *closed*: nobody comes, the heirs of the business carry things off by Wear
(`taken_at`), stools and chairs go over (`tips_at`), dust sheets go on (`cover_at`) and the lights
are dead (`Lights` 0). Re-dress when the sim opens or closes the workplace, as for a time skip.
The tag `workplace` keeps a few home-only rules out (family photos on a school cupboard). The
storefront's flat dresses from the staff's tags: the grocer lives over the shop.

**Library change (INT-04):** one new data file and two accessors, no changed signatures.
`Data/Interiors/storeys.csv` gives each recipe's floor heights (`Storey`, `Data::storeys`,
`Data::floorZ(house, floor)`, `Data::ceilingHeight(house, floor)`; `fileNames()` lists it, so
`loadDir` needs it). The dresser used House A's fixed 40 / 360; a recipe with no rows still gets
those. House A's proof JSON is byte-identical.

## Workplaces in Unreal (INT-06)

**What the sim says a building is.** `ih::BuildingKind` (`Sim/Public/ItsHistory/Types.h`) is
`House, School, TownHall, Cemetery, Workplace`: there is no shop, diner or clinic kind. A business is a
`Workplace` whose `Building::name` is its `TownConfig::workplaces` name (`Config/defaults.json`
`town.workplaces`: Hollow Creek Farms, Lumber Mill, Corner Store, Diner, Clinic, Newspaper, Auto Shop;
`Building::workplaceDef` is the index). The school is the one `School` ("Schoolhouse"). Town's
`Data/Town/lots.json` uses the same kinds and `address` = `Building::name` for sim lots; its `Shop` lots
(Main Street, Wren Street) are `"sim": false` dressing with no sim building, so nothing to staff.
World art's `kit.json` `assembly.sim_kind_to_recipe` maps the same keys to body recipes.

**Kind to recipe: `Data/Interiors/recipes.csv`** (`building_kind,workplace,recipe,job_tag,opens,closes,work_floors,note`).
The row naming the workplace wins, else the kind's `*` row; recipe `-` = no interior. Today: House
`house_a`; School `school`; Corner Store, Clinic, Newspaper `storefront`; Diner `diner`; any other
workplace `storefront` (the kit's fallback); Lumber Mill and Auto Shop `workshop`, Hollow Creek Farms
`farmhouse`, TownHall `town_hall` (INT-09, see "More recipes" below); Cemetery none. C++: `Data::recipes`, `Workplaces.h` (`recipeRow`, `recipeFor`,
`workplaceTags`, `openAt`, `workFloor`); the loader refuses unknown kinds, bad hours or floor lists,
duplicate rows and recipes with no rooms. A test checks every sim workplace name has a row and that
rows agree with `kit.json` where we have the recipe (and where `kit.json` has the recipe at all: it has
no `farmhouse` yet).

**Who is inside** (`IHInteriorsSimBridge.cpp`, the table in "Workplaces" above): staff = living people
whose `Person::workplace` is the building; pupils = every living child of school age (the sim has no
school register; `UIHSimSubsystem` reads it the same way). Nobody while the sim has it shut
(`Building::open`), so it dresses vacant and its `Lights` param is 0. Tags: `workplace`, plus for a
business its `job_` tag from the staff's job, else the row's `job_tag`, else the name in snake case,
so a shut clinic still has `job_clinic`. Shut: `lastTags` from the staff it laid off
(`Person::laidOffOn` after their `careerSince`, `careerWorkplace` still this building) as of that day.
Echo: a past incarnation whose `careerWorkplace` or `workplace` was here (death keeps `careerWorkplace`),
or who was of school age while this generation of the school stood.

**Opening hours.** `opens,closes` (0..24) are when the `work_floors` are lit: the diner 6 to 22 on its
one floor, shops on the ground floor only (the grocer's flat keeps its lamps), the school 8 to 16.
The subsystem passes `UIHSimSubsystem::GetDate().Hour` to every interior on each `OnStepped`
(`AIHInteriorActor::SetClockHour`); outside the hours those lamps' point lights are hidden, with no
re-dress. Lamps are visible when `SetLampsOn` is on and (not a work floor or inside the hours).
`IsOpenNow()` = the sim has it open and the clock is inside its hours.

**Actor.** `AIHInteriorActor` takes floors from `storeys.csv` for its recipe (`GetFloorZ`,
`GetCeilingHeight`, `GetNumFloors`; the storefront's flat is at z 460, not House A's 360) and gives
Lighting `GetWindows()`: `FIHInteriorWindow` per `windows.csv` row (id, room, floor, glass centre local
and world, sill, width, height, azimuth, world azimuth and facing, size, curtain). `SimKind` and
`SimName` say what recipes.csv matched. Config (`DefaultGame.ini`, `[/Script/ItsHistoryInteriors.IHInteriorsSubsystem]`):
`bDressWorkplaces`, `bOpeningHours`, and `HouseRecipe` (now empty = recipes.csv).

**Gaps (asks of Sim).** No per-building "closed on" day or staff snapshot (staff hired elsewhere since
a closure drop out of `lastTags`; a closed school has none); no owner of a business (the storefront's
flat dresses from the staff's tags); no teachers; Town's `Shop` lots have no sim building.

## More recipes (INT-09)

Three more recipes from the same files (rows with house `workshop`, `town_hall`, `farmhouse` in
`rooms.csv`, `storeys.csv`, `keepout.csv`, `slots.csv`, `windows.csv`), each with a kept, worn and
derelict proof and a plan: [workshop_looks.svg](workshop_looks.svg),
[town_hall_looks.svg](town_hall_looks.svg), [farmhouse_looks.svg](farmhouse_looks.svg).

- **Workshop** (kit `workshop`, one 300 cm storey): the work floor, a works office, a parts store and a
  washroom. Two floors in one, chosen by the `job_` tag: the **Lumber Mill** (`job_lumber_mill`, the
  default: saw bench, wood lathe, joiner's benches, sawhorses, a stack of logs, planks stacked on
  bearers, racks of planks) or the **Auto Shop** (`job_auto_shop`: a two-post car lift, engine hoist,
  steel benches, spanner wall, stacks of worn tyres, oil drums, roller tool chest, racks of boxed
  parts). Both have the pot-bellied stove (with a keep-out round it), coat pegs and a safe. Open 7 to
  17 (mill) and 8 to 18 (shop).
- **Town hall** (TownHall kind, kit `town_hall`, two storeys): downstairs the lobby (benches, notice
  rack, a model of the town under glass, the founder's portrait, a public counter with a brass rail),
  the clerks' office, the records room and the council chamber (horseshoe table, chairs, the mayor's
  chair, ballot box); upstairs the rates office, the archive, the mayor's office and a committee
  room. Open 9 to 17 on both floors. Births, marriages and deaths go into a register on the
  archive shelves; deeds, wills, newspapers and almanacs go there too when the building has an
  `archive` surface (`records.csv`; homes have none, so House A is unchanged).
- **Farmhouse** (Hollow Creek Farms): a farm kitchen with a range and a long table and benches, a
  back hall, the farm office, a mud room (boot rack) and a feed store (feed sacks, grain bin, sack
  scale, milk churns) downstairs; bedrooms, a bath, a box room upstairs, dressed by the house rules.
  The farm works the ground floor from 5 to 19; upstairs is a home. **This is our proposal to World
  art**: `kit.json` has no farmhouse recipe. We'd ask for a `"Hollow Creek Farms": "farmhouse"` body,
  about 1200 x 600 inside the walls with a 200 cm porch, storeys 300 (our windows are marked "proposed").

Clutter: sawdust heaps and drifts, offcuts, rags and hand tools on the mill's benches; oil stains,
oil cans and car parts in the shop; notices pinned and fallen, ledgers, files, a water jug, the
gavel and rubber stamps in the town hall; mud, straw, boots and eggs at the farm. Worn and
derelict add old sawdust and oil stains, fallen notices and dust in the archive. Echo: a snapshot
on a bench in the workshop; your name in the town hall's register; your initials carved in the
top of the farm kitchen's dresser. New rules only name new room kinds or job tags, so House A, the storefront,
diner and school proofs keep their hashes.

## How it reaches the game

- INT-01 (this card): data, dresser, tests, the proof JSON, and the editor script that builds the
  three looks as a blockout level (`/Game/ItsHistory/Interiors/Levels/L_INT_HouseA_Looks`) and
  renders 13 views. Run on the PC through Slice: `run_script_editor` with `ith_int_house`.
- INT-02: our own meshes for every `props.csv` row, generated by `Tools/propgen.py` (no licence
  risk; logged in `../LICENSES.md`). One builder per group (sofas with base, cushions, arms and feet;
  beds with frame, mattress, quilt, pillows and boards; CRTs with deep cases and inset screens; ...),
  variants per prop id, bevelled parts, material slots Wood, Fabric, Metal, Ceramic, Glass, Paper,
  Plastic, Leaf, Screen, Emissive. Pivot at the footprint centre, base z 0, front +X, bounds exactly
  w x d x h (tested). Furniture under 3k triangles, clutter under 300. `Editor/ith_int_import_props.py`
  imports them to `/Game/ItsHistory/Interiors/Props/SM_INT_<propId>` with `M_INT_Prop` instances
  (Custom Primitive Data / per-instance data 0 PrimDust, 1 Echo, 2 Sheet); the blockout uses them where
  they exist. Run all three on the PC: `run_script_editor` with `ith_int_props`. Scanned surfaces
  (Megascans, Poly Haven) can replace the flat slot colours later. No real brands, band names or
  products anywhere.
- INT-03: `Game/Source/ItsHistoryInteriors`, a runtime module that fills `ihi::House` from the sim
  (occupants, Building::generation, Records located here, Build plans) and spawns the placements
  as instanced meshes, re-dressing when a time skip resolves.
  - `UIHInteriorsSubsystem` (world subsystem) loads `Data/Interiors/*.csv` (packaged copy in
    `Content/ItsHistory/Core/Data/Interiors`), and dresses each house with an `AIHInteriorActor`
    attached to its building actor. It re-dresses when a house's stage, generation, household,
    living members, records or past selves change (checked on `OnStepped`), on every time-skip
    and on a Build plan change; never per frame. `ReDressAll`, `ReDressBuilding`,
    `GetReadableRecordsInHouse`, `GetHiddenRecordsInHouse`, `SetLampsOn` are Blueprint-callable.
  - `IHInteriorsSimBridge.cpp` is plain C++ over the sim's const `World`, checked headless
    against real runs. Meshes: `SM_INT_<propId>` or the engine cube at the prop's size.
    Per-instance custom data: **0 Dust, 1 Echo, 2 Sheet**; params.csv values go onto every
    component's materials as scalars of the same names. Working lamps are point lights
    (`ihi::litLamps`, the same pick as the blockout script), 8 per house at most.
  - Slice registers the module: `SourceArt/Interiors/Slice/` (patch and README).
- INT-04: interiors for the other recipes (storefront, diner, school); see "Workplaces" above.
- INT-06: the runtime module dresses workplaces and the school too; see "Workplaces in Unreal" below.
- INT-07: room light, window light, TV glow and lit glass from the Lighting studio's model; see
  "Room light from Lighting" below.
- INT-08: window glow onto World's glass, porch lights at front doors (`Data/Interiors/doors.csv`) and the
  hand-off with Lighting's night lights; see "INT-08 Window glow and porches" below.
- INT-09: the workshop (Lumber Mill, Auto Shop), town hall and farmhouse (Hollow Creek Farms), 62 more
  props (317 in all, plus Build's two home buy pieces magazine_rack_home_wood and wall_shelf_home_pine = 319); see "More recipes" below. `ith_int_props` should now import 319 meshes.
- Asked of World art (WLD-08): interior kit pieces (interior wall, doorway, floor, House A's L stair).

## Known limits

- The storefront, diner and school bodies are our reading of `kit.json` (body plus deepest front
  extra centred in the lot, as House A); World art hasn't built their Blueprints yet. If they seat
  a body differently, shift that recipe's rows. The blockout level and its 13 views are House A only.
- The storefront's optional third storey stays shut; the cemetery has no interior.
- The farmhouse is our proposal: `kit.json` has no farmhouse body, so until World art adds one the
  farm's building is the storefront body (floor 1 at z 460, not our 360). The workshop's and town
  hall's side windows are estimates.
- The sim staffs no TownHall, so in the game the town hall always dresses as shut (dark, Wear
  carrying things off) and its Echo never fires; the proof dresses it as if it had a mayor and clerks.
- A busy town hall holds more records than its shelves have room for; the overflow isn't shown.

- House A has no interior walls, upper floor or stairs yet; the blockout draws its own until WLD-08.
- Occupied homes don't yet inherit furniture from the previous household (a new family moving into
  the widow's house brings its own). That needs the sim to remember furnishings; a later card.
- Wealth thresholds (`tuning.csv` wealthy 400, poor 40) are a first guess against the sim's
  starting wealth of 120 per household; tune once QA has wealth spreads from long runs.

## Windows (for Lighting)

`Data/Interiors/windows.csv` lists every window of every recipe: room, floor, wall centre (x, y), sill height, glass width and height in cm, `azimuth` (the way the glass faces outward, degrees clockwise from north in the actor's own frame: +Y north 0, +X east 90, the front (-Y) 180, -X west 270; in the world that is the azimuth minus the lot's Unreal yaw, since a positive yaw turns +X toward +Y: `AIHInteriorActor::GetWindows` gives `WorldAzimuth` and `WorldFacing`) and `size` (glass area / 6 m², capped at 1). `curtain` names the curtain slot hung on it. C++: `ihi::Data::windows`. Diner and school rows are estimates from the room boxes until World art's blueprints for those recipes fix them. The `windows` test keeps each window in its room's outer wall and each curtain facing into the room.

## Room light from Lighting (INT-07)

The Lighting studio's room model (LGT-08, `Libs/Lighting` `Interior.h`) lights our rooms; we own the
calls, Lighting adds no component. `AIHInteriorActor::UpdateRoomLight` asks
`AIHLightingAtmosphere::Get(this)->EvaluateRoomLight(RoomKind, bOccupied, bAsleep, WindowAzimuthDeg, WindowSize, Upkeep, HouseId)`
for every rooms.csv room of the recipe, once per window (`WorldAzimuth` from `GetWindows`, windows.csv
`size`), and lights the room from the window with the brighter `Daylight` (first on a tie); a room
with no window is asked once with size 0. Engine-free parts: `Libs/Interiors` `RoomLight.h`
(tests: `interiors_roomlight_tests`).

- **RoomKind**: rooms.csv `kind` through `ihi::lightingRoomKind`. Lighting's kinds (kitchen, living,
  dining, bedroom, bath, hall, landing, basement, back_room, workplace, classroom) pass through; ours map
  to the nearest: back_hall, corridor = hall; washroom = bath; storeroom = back_room; diner_kitchen =
  kitchen; shop, diner, staff_room = workplace. A test fails if a rooms.csv kind has no mapping or
  Lighting stops reading one of those names.
- **bOccupied / bAsleep** (`ihi::roomPresence`): a home is occupied while its household has a living
  member; a workplace's work-floor rooms (recipes.csv `work_floors`) while the sim has it open *and*
  the clock is inside its opening hours (nobody sleeps at work); the storefront's flat like a home, by
  its staff. Asleep = everyone in is asleep (`ihi::householdAsleep`). Bedtimes are not ours: the NPC
  studio's `Data/NPC/townsfolk.json` `stages` wake/bed per life stage (without the per-person jitter),
  what the townsfolk actually do; a test checks our copy against the file. Stages come from age with
  the sim's `World::stageOf` cut. The hour is Lighting's own clock (`AIHAtmosphere::GetHour`, which
  follows the sim and `SetLightOverride`), so bedtime and dusk agree. (Gameplay's player bedtimes in
  `gameplay.json` are for the player, not the town.)
- **Upkeep** = sim `Building::condition` / 100 (Lighting reads 0..1). **HouseId** = sim building id.
- **When**: on the existing sim-step path, never per frame: each `OnStepped` the subsystem gives every
  interior who is in (`SimBridge::presence`: people, their stages, upkeep; no re-dress) and each
  re-asks Lighting once Lighting's clock moved `RoomLightHourStep` hours or who is in, the opening
  hours or `SetLampsOn` changed. Forced after every dress, on `SetClockHour` crossing the hours, and by
  `RefreshRoomLight` / `UIHInteriorsSubsystem::RefreshRoomLights` (shots after `SetLightOverride`).
- **Lamps**: the same working lamps as before (`ihi::litLamps`, `MaxLampsPerHouse`), now shown only
  while Lighting has the room's `Lamps` on, at its `LampCandela` (Lighting already multiplies it by
  `Lamps`, so we don't again) in `LampColor`; table and floor lamps at `SmallLampShare` of it.
  `SetLampsOn(false)` and the INT-06 opening hours still switch them off. `LampFlicker` (run-down
  houses) is animated by one timer per interior (`FlickerInterval`), running only while a flickering
  lamp or a TV is visibly on.
- **Windows**: one rect light per window, just inside the glass, facing into the room, the glass's
  size, at `Daylight x WindowLightCandela x (1 + SunPatchBoost x SunPatch)` in `DaylightColor` (that
  window's own call), hidden at night and beyond `WindowLightDrawDistance`.
- **TV**: a point light in front of each room's first upright `tv` prop, `Tv x TvCandela` in `TvColor`,
  flickering on the same timer.
- **Glass from the street**: we have no glass mesh (the windows are World art's kit pieces), so each
  `FIHInteriorWindow` from `GetWindows()` carries `GlassEmissive` / `GlassColor` (the room's
  `WindowEmissive` / `WindowColor`; 0 when `SetLampsOn(false)` unless a TV is on), plus that window's
  `Daylight` and `SunPatch`. `OnRoomLightChanged` fires after every evaluation: the building's
  Blueprint (or World art's window material, as a per-window dynamic parameter) reads them there.
  `GetRoomLights()` lists each room's inputs and answer (`FIHInteriorRoomLight`).
- **Switches** (`[/Script/ItsHistoryInteriors.IHInteriorsSubsystem]`): `bRoomLightFromLighting`,
  `SmallLampShare`, `bWindowLights`, `WindowLightCandela`, `SunPatchBoost`, `WindowLightRadius`,
  `WindowLightDrawDistance`, `bWindowLightShadows`, `bTvLights`, `TvCandela`, `TvRadius`,
  `FlickerInterval`, `RoomLightHourStep`. Without Lighting (the module builds with `IHI_LIGHTING=0`
  when `Game/Source/ItsHistoryLighting` or its API isn't there, as `IHI_BUILD_PIECES` detects Build),
  with the plain `AIHAtmosphere`, or with the switch off, everything stays as INT-03/06 had it.
- **Cost**: about 10 calls per House A per re-ask, ~14 us each on this container (Lighting evaluates
  the outdoor light inside every call), so a town of 40 interiors costs ~5 ms once per sim day
  (2.4 s at Normal pace). Asked of Lighting: a batch call that evaluates the outdoor state once.

### Proof run (`-ihintproof`)

The Interiors twin of Lighting's `-ihlightproof` (`AIHLightProof`), for Slice's PC runner:

```
ItsHistory.exe /Engine/Maps/Entry -game -ihintproof -ihseed=1 -ResX=1920 -ResY=1080 -windowed [-ihshotsdir=<dir>]
UnrealEditor.exe Game/ItsHistory.uproject /Engine/Maps/Entry -game -ihintproof -ihseed=1 -ResX=1920 -ResY=1080 -windowed
```

`UIHInteriorsSubsystem::OnWorldBeginPlay` spawns `AIHInteriorProof` when the command line has
`-ihintproof`. Don't combine it with `-ihlightproof` or `-ihshots`: each drives the camera and Lighting's
override. `-ihseed=1` makes the town repeatable (without it `IHGameMode` rolls a seed).

1. Waits 6 s, for shader jobs to finish, for the sim's phase to be `Living`, and (up to
   `InteriorWaitSeconds`, 40 s) for both buildings to be dressed. Then it pauses the sim (no step re-dresses
   or re-asks Lighting while it shoots), hides the HUD and puts a `CameraActor` in as the view target.
2. Buildings: **House A** = the player's home if it is a `house_a`, else the `house_a` interior with
   the lowest building id; the **storefront** = the `storefront` interior with the lowest id. A missing
   one is logged (`IH_INTPROOF_SKIP house_a: ...` / `IH_INTPROOF_SKIP storefront: ...`) and skipped.
3. Views, in the interior actor's space (front door on -Y): `street` stands at (0, -1400, 350) and
   looks at (0, 0, 300), FOV 65; `living` stands 40 cm in from the corner of the rooms.csv box farthest from
   the room's first window, 160 cm above storeys.csv's floor top, and looks at the box's centre 120 cm
   above the floor, FOV 90 (`ihi::streetProofCamera`, `ihi::roomProofCamera` in `RoomLight.h`; tests
   `proof_cameras`). House A's room is `living` (camera (45, 250, 200)), the storefront's `up_living` on
   floor 1 (camera (540, 90, 620)).
4. Shots: for each building, view, hour of `ihi::proofHours()` (12, 19.5, 21.5, 23.5) and occupancy
   (occupied, then vacant): `AIHInteriorActor::ForceOccupied` = 1 / 0 on that interior,
   `AIHLightingAtmosphere::SetLightOverride(1, Hour, 0)` (season 1 Summer, clear), and after
   `RefreshDelaySeconds` (0.5 s, once Lighting's clock took the hour) the interior's `SetClockHour(Hour)`
   (a workplace's opening hours follow the shot) and `UIHInteriorsSubsystem::RefreshRoomLights()`. At
   `SettleSeconds` (4 s, Lighting's proof wait) `FScreenshotRequest::RequestScreenshot` to
   `<dir>/<building>_<view>_<HHMM>_<occ|vac>.png` (`ihi::proofShotName`), default dir `Saved/IntProof`.
   Only the room light changes: nothing re-dresses. 2 buildings x 2 views x 4 hours x 2 = 32 shots.
5. At the end it clears the overrides, logs `IH_INTPROOF_DONE <count>` and quits with
   `FPlatformMisc::RequestExit(false)`, as Lighting's proof does.

**`ForceOccupied`** (`AIHInteriorActor`, `int32`, Transient): -1 none (the sim's people), 0 vacant,
1 occupied. Only the room light reads it (`ihi::forcePresence`): vacant = not occupied and not asleep;
occupied keeps asleep as computed (a household in bed at 23.30 stays asleep; an empty house has nobody
to be asleep). Call `RefreshRoomLight` after setting it. No effect without Lighting.

Log lines (category `LogItsHistoryInteriors`, verbosity Display), in this order:

```
IH_INTPROOF_START dir=<dir> IHI_LIGHTING=<0|1> IHI_WINDOW_GLOW=<0|1> IHI_HOUSE_WINDOWS=<0|1> IHI_NIGHT_LIGHTS=<0|1>
IH_INTPROOF_BUILDING house_a id=<id> playerHome=<0|1> hash=<InteriorHash>
IH_INTPROOF_BUILDING storefront id=<id> name=<sim name> hash=<InteriorHash>
IH_INTPROOF_PLAN <n> shots, seed <seed>, lighting=<0|1>
IH_SHOT <name> <path>                                  (per shot, as Lighting's proof)
IH_INTPROOF building=<house_a|storefront> view=<street|living> hour=<h.hh> occ=<occ|vac|cur> fromLighting=<0|1> lampLights=<n> windowLights=<n> glass=<sum> room=<living|up_living> roomOcc=<0|1|-1> roomAsleep=<0|1|-1> roomLamps=<0..1> skyHour=<h.hh> id=<building id> file=<path> [glassMatched=<n>/<windows> porch=<candela>]   (street views, INT-08)
IH_INTPROOF_DONE <count>
```

- `fromLighting` = `IsRoomLightFromLighting()`; `lampLights` = lamp point lights visible in the whole
  building (`GetVisibleLampLightCount`); `windowLights` = window rect lights on (`GetLitWindowLightCount`);
  `glass` = the sum of `GlassEmissive` over the building's windows (`GetWindows`); `room*` = that
  living room's `FIHInteriorRoomLight` (`bOccupied`, `bAsleep`, `Lamps`; -1 when Lighting never answered);
  `skyHour` = Lighting's `GetHour()` when the shot was taken (should equal `hour`).
- With Lighting the 32 shot names are, in order, for `<b>` = `house_a` then `storefront` and `<v>` = `street`
  then `living`: `<b>_<v>_1200_occ`, `<b>_<v>_1200_vac`, `<b>_<v>_1930_occ`, `<b>_<v>_1930_vac`,
  `<b>_<v>_2130_occ`, `<b>_<v>_2130_vac`, `<b>_<v>_2330_occ`, `<b>_<v>_2330_vac`; the run ends with
  `IH_INTPROOF_DONE 32`.
- What to expect: at 12.00 `windowLights` > 0 in both occupancies; at 19.30, 21.30 and
  (unless the household is asleep, `roomAsleep=1`) 23.30 occupied shots have `lampLights` > 0 and
  `glass` > 0; every vacant shot has `roomOcc=0`, and `lampLights=0` and `glass=0` unless Lighting keeps a
  light on in empty rooms. `fromLighting=1` throughout.
- **Without Lighting** (`IHI_LIGHTING=0`, or no `AIHLightingAtmosphere` in the world) it logs
  `IH_INTPROOF_NOLIGHTING built without ItsHistoryLighting (IHI_LIGHTING=0): shots at the current hour, no occupancy override`
  (or `IH_INTPROOF_NOLIGHTING no AIHLightingAtmosphere in the world (...)`), takes one shot per view at the
  sim's current hour named `<b>_<v>_<HHMM>_cur` with `occ=cur fromLighting=0 windowLights=0 glass=0.000
  roomOcc=-1 roomAsleep=-1`, and ends with `IH_INTPROOF_DONE 4`.

**No-Lighting build without renaming files:** set the environment variable `IHI_NO_LIGHTING=1` before
building; `ItsHistoryInteriors.Build.cs` then defines `IHI_LIGHTING=0` (and prints
`ItsHistoryInteriors: IHI_NO_LIGHTING=1, building with IHI_LIGHTING=0`). Any other value, or unset: detected
as usual. UBT caches its makefile, so build with `-NoUBTMakefiles` (or touch the Build.cs) when flipping it.

## INT-08 Window glow and porches

The house from the street: World art's window glass glows with our rooms' light, each front door gets a
porch light, and Lighting's night lights (LGT-17) leave the houses we dress to us. Engine-free parts:
`Libs/Interiors` `Exterior.h` (tests: `interiors_exterior_tests`).

**Doors (`Data/Interiors/doors.csv`, `ihi::Data::doors`).** Columns `house,id,floor,x,y,z,width,height,facing,kind,note`:
the doorway's centre on the wall line (the same line as windows.csv, the rooms' outer edge), `z` = the
threshold (storeys.csv's top of that floor), the opening's width and height, `facing` as windows.csv's
azimuth but only 0, 90, 180 or 270, `kind` = `front` (the street door: porch light) or `back`. One front door
per recipe (the workshop has two roller doors, both front), plus a back door where keepout.csv has a
`back_door` swing (House A, the farmhouse). Positions come from `Data/World/kit.json`'s facades (cells along
actor X centred at +-150, +-450, ...: the `SM_Wall_Door_1x1` cell, or the `SM_Portico`'s centre) and agree with
each recipe's `front_door` keep-out:

| recipe | front door x, y | kit.json |
| --- | --- | --- |
| house_a | 150, -180 | house facade `[Window, Door]`: cell +150 |
| storefront | 150, -220 | `[Shopfront, Shopfront, Door, Shopfront]`: cell +150 |
| diner | 0, -220 | `[Corner, Band, Door, Band, Corner]`: the centre |
| school | -150, -310 | `[Window, Portico, Window, Window]` over 5 cells: the portico spans -300 and 0 |
| workshop | -150 and 150, -430 | `[Solid, Door, Door, Window]`: two roller doors (variant `double`) |
| town_hall | 0, -310 | `[Window, Portico, Window]` over 4 cells: the portico spans -150 and +150 |
| farmhouse | 150, -180 | `[Window, Window, Door, Window]`: cell +150 (kit.json's `_note`) |

Every opening size is an estimate (kit.json gives the 300 x 300 door module, not its opening), and so are
both back doors (kit.json has no back door); the `note` column says which. The loader refuses a facing other
than the four, a kind other than front/back, an empty opening, a recipe with no rooms, a duplicate id, and
(`ihi::checkDoors`, run by `loadDir` and logged by the game) a door off its floor's outer wall or overhanging
it, or a recipe recipes.csv names without a front door. A test keeps doors clear of the windows on their wall:
it moved the diner's three ribbon-window estimates off the kit's door cell (`dn_ribbon_w` x -310,
`dn_ribbon_c` x -120 and 100 wide, `dn_ribbon_e` x 170 and 200 wide). The dresser doesn't read doors.csv,
so every proof hash is unchanged. `AIHInteriorActor::GetDoors()` (Blueprint) lists them with world location,
world azimuth and facing, where the porch light hangs, and Lighting's porch as of the last evaluation
(`FIHInteriorDoor`).

**Window glow.** After every room-light evaluation (`UpdateRoomLight`, and `StopRoomLight`) the interior
writes each window's `GlassEmissive` / `GlassColor` onto the glass of the building it is attached to:
`AIHBuildingActor::SetWindowGlow(LocalPos, Glow, Color, GlassMatchDistCm)`, LocalPos = the window's centre in
the building's actor space (x, y from windows.csv, z = storeys.csv floor top + sill + height / 2). That writes
World's `M_ITH_Glass` per-instance custom data on the nearest kit window instance (3 = driven, 4 = glow,
5..7 = RGB; `SourceArt/World/Docs/Materials.md` "Window glow"). A window is rewritten only once its glow or a
colour channel moved more than `GlassGlowEpsilon` (`ihi::glowNeedsWrite`), and not at all until Lighting first
answers (the glass stays undriven, World's old look). Each house logs once
`Building <id> (<recipe>): window glow found World's glass for <n> of <total> windows (<missed> missed).`
`GetGlassMatchedCount()` says how many matched at their last write.

**Porch lights.** One point light per front door, `PorchOutCm` (40) out from the doorway's centre and
`PorchUpCm` (230) above the threshold (`ihi::porchLightSpot`), `PorchRadius` 700, no shadows. Lit from
`AIHLightingAtmosphere::EvaluateHouseWindows(HouseId, bOccupied, bAsleep, FrontAzimuthDeg, Upkeep)`, once
per house per evaluation: `PorchCandela` (Lighting already multiplies it by the darkness) in `PorchColor`.
bOccupied/bAsleep are the door's floor's (`ihi::roomPresence`, with `ForceOccupied`): a home's household, a
workplace's staff inside its hours. `FrontAzimuthDeg` = the first front door's facing (`ihi::frontAzimuth`)
in the world, as windows. `SetLampsOn(false)` puts the porch out with the lamps. `GetPorchCandela()` sums the
porch lights shining now. Back doors get no light yet.

**Hand-off with Lighting.** When we dress a house we call
`UIHNightLightsSubsystem::Get(this)->SetHouseLitByInteriors(HouseId, true)` (Lighting then hides its own porch
for that house and stops writing its windows); when we stop dressing it (the subsystem destroys the interior:
a new run, the building lost its recipe or its actor; `EndPlay` with reason Destroyed, not a world teardown) we
write glow 0 on every window we wrote and call it with `false`. Glow 0 is deliberate: `SetWindowGlow` always
sets data 3 (driven) to 1, and "undriven" would mean World's old every-window-lit-at-night look, so the
house is dark (`ihi::handBackGlow`) until Lighting's next refresh writes it (it forgot its state for the house
when we took it). A re-dress of the same recipe keeps the writes; a recipe change darkens the old windows first.

**Build switches** (`ItsHistoryInteriors.Build.cs`, by header text, like `IHI_LIGHTING`; UBT prints all five):

| define | detects | on main today |
| --- | --- | --- |
| `IHI_WINDOW_GLOW` | `bool SetWindowGlow(FVector LocalPos, float Glow, FLinearColor Color, float MaxDistCm` in `ItsHistorySim/Public/IHBuildingActor.h` | 1 |
| `IHI_HOUSE_WINDOWS` | `IHI_LIGHTING` and `FIHHouseWindows EvaluateHouseWindows(int32 HouseId, bool bOccupied, bool bAsleep, float FrontAzimuthDeg, float Upkeep) const;` in `IHLightingAtmosphere.h`, `PorchCandela`/`PorchColor` in `IHLightingTypes.h` | 1 |
| `IHI_NIGHT_LIGHTS` | `IHI_LIGHTING` and `static UIHNightLightsSubsystem* Get(const UObject* WorldContext);` and `void SetHouseLitByInteriors(int32 HouseId, bool` in `ItsHistoryLighting/Public/IHNightLightsSubsystem.h` | 0 until Lighting's PR #284 merges |

`IHI_NO_LIGHTING=1` turns the last two off with `IHI_LIGHTING`. Without `IHI_WINDOW_GLOW` nothing is written
and the house isn't claimed (Lighting's night lights keep lighting it); without `IHI_HOUSE_WINDOWS` there are no
porch lights (`GetDoors` still lists the doors, `Porch` 0).

**Config** (`[/Script/ItsHistoryInteriors.IHInteriorsSubsystem]`): `bWindowGlow`, `GlassGlowEpsilon` (0.01),
`GlassMatchDistCm` (100), `bPorchLights`, `PorchOutCm` (40), `PorchUpCm` (230), `PorchRadius` (700),
`bPorchShadows`. All of it only with `bRoomLightFromLighting`.

**Proof run.** Each `view=street` `IH_INTPROOF` line ends with ` glassMatched=<n>/<windows> porch=<candela>`;
`IH_INTPROOF_START` also prints `IHI_WINDOW_GLOW`, `IHI_HOUSE_WINDOWS` and `IHI_NIGHT_LIGHTS`. Expect `porch`
> 0 on some evening shots (Lighting picks per house and night whether the porch is on; occupied houses more
often) and 0 at 12.00.

**Known limit (asked of World art / Slice).** `SetWindowGlow` looks only at `UInstancedStaticMeshComponent`s whose
mesh name contains "Window" and measures to each instance's pivot. World's House Blueprint
(`Game/Scripts/ith_world_house.py`) places `SM_Wall_Window_1x1` as plain `StaticMeshComponent`s, and the kit's
pivot is the module's bottom-left-back corner, about 220 cm from the glass centre we pass (farther than the
neighbouring storey's pivot). Until World instances its windows (or `SetWindowGlow` measures to the glass
centre and covers plain components through custom primitive data), expect `glassMatched=0/<n>` and the old
undriven glass: nothing breaks, nothing glows from our data.

## Bad data (QA-LF-INT-1/2)

The loader refuses nan/inf and numbers past ±1e6, floors outside 0..9, and rooms on a storey `storeys.csv` doesn't list for their recipe. `dress()` treats a NaN wear as 0 and caps it at 100, JSON escapes control characters, and a job with no letters gives no `job_` tag.
