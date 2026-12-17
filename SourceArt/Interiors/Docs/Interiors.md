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

## Bad data (QA-LF-INT-1/2)

The loader refuses nan/inf and numbers past ±1e6, floors outside 0..9, and rooms on a storey `storeys.csv` doesn't list for their recipe. `dress()` treats a NaN wear as 0 and caps it at 100, JSON escapes control characters, and a job with no letters gives no `job_` tag.
