# Marrow Falls: the town plan

*It's History, a game by Apoth/TP.* Town studio (level design), cards TWN-01 to TWN-05.

One town, forever. Every life is lived on these streets, so the plan has to hold up
for a hundred years of wear, rebuilding and dying out, and still read at a glance from
the Sims-style camera. This page is the design; the data is in `Data/Town/`.

![plan](../Preview/town_plan.svg)

## What lives where

| File | Who writes it | What it is |
|---|---|---|
| `Data/Town/town_plan.json` | Town, by hand | The skeleton: river and Falls, terrain rules, streets as centre lines, road classes, parcel styles, landmarks, districts, family anchors, sightlines, parks |
| `Data/Town/lots.json` | `towngen.py` | Every parcel (277): address, kind, building transform and footprint, parcel box, district, `sim` / `reserve` / `wren_street` flags |
| `Data/Town/roads.json` | `towngen.py` | Street graph: 22 junction nodes with traffic controls, 27 edges with shape, class, width, sidewalk, lanes, speed |
| `Data/Town/levels.json` | `towngen.py` | District id to Level Instance path, district camera anchors, landmark sites |
| `Data/Town/street_dressing.json` | `streetdress.py` | Street furniture positions (hints since TWN-16, nothing baked): lamps, power poles and their wires, hydrants, stop and signal posts, street-name signs, parked-car spots, two bus stops (type, cm, yaw, district; parked cars add rise_x/rise_y tilt angles). Car rows are spot hints only: Vehicles parks the real fleet at runtime, so no car is baked into the meshes |
| `Data/Town/yard_dressing.json` | `yards.py` | House-lot yards (baked, except the car rows: spot hints for Vehicles): fences, front walks, driveways, mailboxes, car spots (hints for Vehicles, not baked), garden beds, clotheslines, swing sets (type, cm, yaw, address, district; walk and driveway slabs and cars add rise_x/rise_y tilt angles, slabs a base height) |
| `Data/Town/wild.json` | `wild.py` | Land outside the lots: trees, shrubs, reeds (type, cm, yaw, scale, zone) and field, meadow and orchard areas. Baked, except the street_trees rows (hints for Slice's town director) |
| `Data/Town/kit_buildings.json` | `kitdress.py` | District buildings built from World's kit (TWN-17): kind (shop, garage, shed, garden, church), lot, district, level, actor location (cm) and yaw, wear bias, module count |
| `SourceArt/Town/Tools/towngen.py` | Town | The generator. Pure Python, no randomness: same inputs, byte-identical outputs |

Names are Narrative's (`Data/Narrative/town.json`), including the streets, paths and
parks this plan added: Hollow Creek Road, Quarry Track, Rivoli Lane, Marrow's Walk,
Hundred Steps, Founders' Green and Falls Overlook (adopted by Narrative on 16 Dec). The
generator always takes the name from `town.json` by id; a plan-side `name` with
`"proposal": true` is only a placeholder until Narrative adopts it.

## Coordinates

UE centimetres in every generated file, metres in the hand-written plan. +X east, +Y
north, +Z up, matching the slice: Wren Street's centre line is the origin, running
along +X, civic side north. UE is left-handed, so a top-down camera with north at the
top of the screen shows east on the left; the plan's compass is still the one the sun
and the story use (sun rises over the East Slope, sets behind the cemetery).

The whole valley is one 2017 x 2017 m Landscape at 100 cm per vertex
(`towngen.py --heightmap out.r16` prints the import location and Z scale). The town
itself fills about 1 km x 1 km in the middle; the rest is woods, fields and river, so
the camera never sees an edge.

## The shape of the town

The Marrow runs north to south down the west side. At the north end it drops 7.9 m
(twenty-six feet) over a limestone shelf: the Falls. Everything else hangs off that.

| District | Ground | Streets | Character |
|---|---|---|---|
| **Downtown** | flat, 6 m | Main Street (storefront core, Y -100..+100), Wren Street (Slice's set piece) | Town Hall, the Courier, Clinic, Lucky's, the Big Dipper all on Wren. Main is brick shopfronts with flats over them, then houses north towards the Falls |
| **The Flats** | low, 2 to 4 m | River Street (houses on the town side only, docks on the water), Mill Road (Falls to the mill), the east end of Church Lane | Tight 15 m worker lots, porches, no curbs. The Undertow on pilings, the mill and its log pond at the south end |
| **The Bluff** | 30 m, steep | Church Lane from the cemetery gates down to the Iron Bridge | Big 24 m old-money lots, St. Agnes halfway down, the cemetery on top facing the Falls. Numbering starts at the gates, so 2 Church Lane is the house nearest the dead |
| **East Slope** | climbs 8 m per 100 m | Elm Street (old elms, 20 m lots), Oak Avenue (24 m suburb lots, phase one that never got a phase two) | The school and the Pikes' field, the water tower on the skyline |
| **Outskirts** | fields and woods | New Road (the growth loop), Hollow Creek Road, Quarry Track, Rivoli Lane | Auto Shop on the road in, the Co-op and its grain elevator, the mall, the drive-in, the quarry lake |

**Founders' Green** fills the ground south of Wren between Main and Elm: bandstand,
founders' stone, Little League diamond, Founders' Day picnic. It keeps the core from
reading as a grid of houses and gives the camera a calm middle.

### The 18 landmarks

All 18 from `town.json` are placed, each in its narrative district (tests enforce it).
Ten are sim buildings with a lot whose address equals the sim's `Building::name`:
Town Hall, Schoolhouse, Cemetery, and the seven workplaces. Eight are set pieces with a
site box and no sim state: the Falls, the Iron Bridge (`pike_bridge`, Church Lane's single-lane span),
St. Agnes, the Undertow, the water tower, the Rivoli, the quarry lake and the mall.
Set pieces still age: they read the town's overall decline (population and treasury)
through World art's decay rules, so a dying town's church and drive-in rot with it.

### The 12 founding families

The sim picks which families found the town at random, so the plan never assigns a
family a house. `familyAnchors` instead puts each family's lore somewhere you can find
it: GARROW & SONS on the mill gable, REYES on the Big Dipper's neon, the Ellery
stonecutter's yard by the cemetery gate, Thorne names on the biggest pews. Each is
dressed only when the seed founds that family.

## Lots and parcels

A **lot** is where a sim building stands. The contract with Slice:

- `transform.location` is the building's ground centre (Z from the terrain), `yaw` turns
  local -Y (the front door) toward the street.
- `footprint` is X along the frontage, Y in depth, and for sim buildings it is exactly
  `Data/World/kit.json` `lot_footprints_cm` (House 900 x 900 and so on).
- `parcel` is the whole plot around it (yard, drive, fence line) plus `slope`, the height
  difference across it, so the building actor can raise its plinth on a hillside.

Every parcel is one of:

| Flag | Count | Meaning |
|---|---|---|
| `sim: true` | 130 | The sim's 46 founding houses, its 74 possible New Road houses (94..240 New Road), and 10 civic buildings and workplaces |
| `reserve: true` | 104 | House parcels across the street from sim houses that the sim does not use yet. Dressed as yards, gardens, garages and vacant lots |
| `zoning: shop` | 42 | Downtown shopfronts on Main and Wren with flats above, numbered from 100. Not sim buildings |
| `wren_street: true` | 19 | Lots on Wren Street. Slice dresses them in SLC-04; Town never edits inside Wren's box |

**The sim reads its addresses from `lots.json`** (since SIM-14, `ih::applyTownLots`):
founding houses (`simPhase: founding`) in file order, then growth houses (`growth`) as the
town builds, and it checks every civic and workplace lot names a building it has. Its
house counts come from these lists. The plan keeps the names the sim used before it read
the file (and still uses as a fallback without it): founding houses dealt round-robin over
Elm, Mill, Church, River, Oak and Main, numbered 2, 4 ... 16; New Road from 94. Even
numbers are on the right walking from a street's first point, odd on the left (River
Street flips this, because its right side is the river). The tests run the same checks
as the sim's loader.

A lot keeps its address and place for the whole run. When the sim's building ages,
falls to ruin, becomes an empty lot and is rebuilt (generation + 1), the lot does not
move; only what stands on it changes. That is the promise the reincarnation loop needs:
the house you died in is where you left it.

Now that the sim reads the file, Town can promote reserve parcels or Wren Street flats to
sim lots, or renumber New Road, by editing the plan alone.

## Roads, traffic and paths

`roads.json` is a graph of the town's streets. Road classes set width, sidewalks,
curbs, lanes, speed and parking:

| Class | Width | Sidewalk | Where |
|---|---|---|---|
| arterial | 10.4 m | 2.8 m | Main Street |
| downtown | 8.4 m | 2.6 m | Wren Street (Slice's numbers) |
| residential | 7.2 m | 1.8 m | Elm, Oak, New Road |
| flats | 6.6 m | 1.5 m, no curb | Mill Road, River Street |
| hill | 6.0 m | 1.5 m | Church Lane |
| bridge | 4.2 m, one lane | 0.9 m | The Iron Bridge: yield, honk before you cross |
| county / track / path | | | Hollow Creek Road, Quarry and Rivoli tracks, Marrow's Walk, Hundred Steps |

Junction controls come from the plan where the canon names them (the Main and Wren
light that blinks yellow forever, the working light at Main and Church Lane) and
otherwise from road class: the lower road stops. Signals and all-way stops get
crosswalks. In Unreal the graph drives road splines, intersection meshes, the light
and sign props, and the lanes that ambient cars and walkers follow (ZoneGraph lanes
for cars; sidewalks and paths feed the nav mesh). People in the sim travel between
lots by name; the graph only has to make that trip look right.

## Reading the town from the camera

- Directions below are on the plan's map (north up, east right), not the UE top viewport,
  which shows the same town mirrored left to right.
- **Every district has one camera anchor** (`levels.json`): the overview height and
  pitch that frames it. Downtown frames the Main and Wren crossing with the clock tower
  in the top third; the Flats keep the river on the left and the Falls at the top; the
  Bluff looks east from behind the headstones, so the dead get the view and so does the
  player.
- **Sightlines** in the plan are views the layout must keep open: Main's north bend
  frames the Falls, Wren looks east up to the water tower, the cemetery gate faces the
  Falls, and coming in from the south the town hall clock is the first civic thing you
  see. PCG tree scatter keeps a clear corridor along each.
- **Districts read by silhouette and ground**, not signs: brick and shopfront rhythm
  downtown, low porches and bare dirt verges in the Flats, big trees and stone walls on
  the Bluff, lawns and driveways on the slope, fields and pole lines in the outskirts.
- **Landmarks are tall where it helps:** the clock tower, St. Agnes' steeple, the
  grain elevator, the water tower and the drive-in screen are the five vertical marks
  that tell you where you are from any height.

## Building it in Unreal (TWN-04, TWN-05)

1. **Landscape** (TWN-05, built): `Game/Scripts/ith_town_terrain.py` writes the
   heightfield and calls `UIHTownEditorLibrary::BuildTownLandscape` (C++, editor only) to
   build a 2017 x 2017 Landscape labelled `ITH_Town_Landscape` into the Town-owned level
   `/Game/ItsHistory/Town/Levels/L_Town_Terrain`, which Slice streams under its map. Z 0 is
   Wren Street, so lot Z values land on the ground.
2. **Streets and water** (TWN-09): `Game/Scripts/ith_town_streets.py` runs
   `Tools/townmesh.py`, which drapes every street but Wren on the terrain. Asphalt has a
   3 cm crown. Curbs are 15 cm with raised sidewalks where the road class has curbs, and
   gravel verges where it doesn't. Junction pads cover the sidewalks, and streets ease into
   them over their last 8 m. The corners between the streets at a pad are paved
   (TWN-14): road out to a rounded curb, then a raised sidewalk (flush verge where a street
   has no curb) to where the two sidewalks' outer edges meet; straight across the far side
   of a T, and on an arc round the outside of a bend. Corners never enter Wren's box. Slice hand-builds Wren over X -85..+85; the end junctions at
   X +-92 (Main, Elm) and Wren's 7 m stubs from X +-85 out to them are Town's (pads cut
   at X +-85). Street and pad skirts run down to the ground however high the street rides. The Iron Bridge deck is a 0.5 m
   slab that meets the bank-top junctions with a 0.6 m arch. The river follows
   `river.centre` and drops 7.9 m at the Falls; for now the drop is a 12 m ramp (the
   terrain's `aboveFallsRise` blend), and the real curtain is the TWN-08 set piece. The
   quarry lake sits just under the lowest point of its rim, over a flat pit floor
   (`depthM` under that point; the terrain carves it). Both meshes import under
   `/Game/ItsHistory/Town/Meshes/<Name>/` (Interchange's layout, kept so re-runs import
   over the same asset) and are placed in `L_Town_Terrain`. The script refuses to run if
   the landscape was built from an older plan. Their slots are Road, Curb, Sidewalk, Verge, Path, BridgeDeck,
   Water and Falls, ready for World art's materials. The UE Water plugin (spline river
   with flow) can replace the water mesh later; that needs Slice to enable the plugin.
   **Water material** (TWN-13): `Game/Scripts/ith_town_water.py` builds
   `/Game/ItsHistory/Town/Materials/MPC_ITH_Water` and the materials `M_ITH_Town_River`
   (slot Water: river, plunge pool, quarry lake) and `M_ITH_Town_Falls` (slot Falls),
   and sets them on the water mesh; `ith_town_streets` sets them again after each
   re-import. The MPC holds Lighting's water model (`ihl::evaluateWater`): scalars
   RiverLevel, RiverSpeed, Turbidity, Ripple, RiverIce, FallsFlow, FallsIce, Icicles and
   the vector Tint, defaulting to a summer afternoon. RiverLevel raises or drops the
   calm water by up to 0.6 m; RiverIce grows ice in from the banks, because the water
   mesh's UV V is metres in from its edge (the edge runs 2 m under the banks) and U is
   metres downstream.
3. **One persistent map owned by Slice** (World Partition). Each district is a Level
   Instance the Town studio owns under `Game/Content/ItsHistory/Town/Levels/`, path in
   `levels.json`. Slice loads them from that list; two studios never edit one `.umap`.
   District blockouts (TWN-07): `Game/Scripts/ith_town_districts.py` runs
   `Tools/districts.py` and builds each district's level (`LI_Town_Downtown`, `_Flats`,
   `_Bluff`, `_EastSlope`, `_Outskirts`) with one mesh holding what the sim doesn't build:
   - Main Street's shopfronts: two or three storeys, a parapet, a glass storefront band
     and a sign band.
   - Reserve-lot dressing: a hedge, a garage, a shed or nothing, picked by a hash of the
     address.
   - St. Agnes (nave and spire), the Undertow on pilings, the water tower, the Rivoli's
     screen and booth, the Falls Mall, and the Iron Bridge's truss.
   Since TWN-17 the shopfronts, reserve-lot dressing and St. Agnes are built from World's
   kit instead (`Tools/kitdress.py`, placed by `Editor/ith_town_kit.py` from the same
   script): the `storefront` recipe (4 cells wide, a 400 cm shop storey with shopfronts, a
   door and steps, one or two flats, flat roof and parapet, sign band and awnings), two-bay
   garages and sheds with a front gable, `SM_Hedge_1x1` runs along the gardens' fronts and sides, and the
   `church` recipe (three-cell nave with lancet sides, steep gable, a four-storey tower
   before the door, `SM_Steeple`). Each district level gets one HISM actor per kit mesh and
   material set (tag `ITH_TownKit`, folder `Town/Kit`, custom data 0 = wear bias). A
   plinth under each body reaches 30 cm below the lowest ground. The blockout mesh keeps
   only the Undertow, the water tower, the Rivoli, the Falls Mall and the bridge truss
   (Downtown and the Bluff have no blockout mesh left). Needs World's kit imported first
   (`Game/Scripts/ith_world_kit.py`). Prints `ITH_TOWN_KIT=3383`.
   Sim buildings and Wren Street stay Slice's. Slice streams each level like
   `L_Town_Terrain` (`ULevelStreamingDynamic::LoadLevelInstance` at the origin).
4. **`UIHTownLayout`** (GameInstance subsystem, `Game/Source/ItsHistoryTown`) loads
   `lots.json` and answers `FindLot(Address, OutTransform, OutFootprint)`. Slice's
   follow-up: register the module (uproject, both Target.cs files), call `FindLot` at
   the top of `AIHTownDirector::LotTransform` with its rows as the fallback, and stage
   `Data/Town` into `Content/ItsHistory/Core/Data/Town` for packaged builds.
5. **Dressing beyond Wren Street** (TWN-10/11/12): `Game/Scripts/ith_town_dressing.py`
   runs `streetdress.py`, `yards.py` and `wild.py`, in that order (yards keep off street
   pieces, trees keep off both). One owner per layer (TWN-16, agreed with World): Town
   bakes the yards (front walks, driveways, fences, house mailboxes and back-yard props,
   `SM_ITH_Town_Yard_<District>` in each district's level) and the wild land
   (`SM_ITH_Town_Wild_<Zone>` in `L_Town_Terrain`). The rest is placed at runtime by its
   owner and stays in the JSON as measured position hints: signs, poles and wires,
   hydrants and bus stops by World's `AIHStreetDressing` (WLD-10; it also adds bins, bikes
   and hoops to lots, and leaves lot fences to Town); lamps and street trees by Slice's
   town director (Lighting drives the lamps); cars by Vehicles. Full editor only (runner step
   `run_script_editor`). Rules the three share:
   - Lamps, hydrants and signs stand on the sidewalk at the curb on curbed streets (z is
     the sidewalk top); on uncurbed streets they stand just off the verge and slide off
     each house's front-walk band. No piece or parked car stands in a front walk or
     driveway mouth (`yards.drive_axis` is the shared rule). Heights come from
     `townmesh.Surface`, a ray against the built street mesh. Parked-car spots sit on the road (hints for Vehicles, which parks the real fleet at runtime; no car is baked).
   - Yard pieces keep 0.2 m off every street piece's ground footprint (`ground_cm`: the
     post, not the lamp arm); every sim house keeps its front walk and mailbox. Walks and
     driveways are one continuous ribbon each. Each edge follows its own profile, max(the
     ground there, a ramp of 0.2 per metre up from the sidewalk's top at that offset), so
     the mouth meets a sloped sidewalk flush at both corners. Their 2.4 m slab rows carry z
     and tilt (kit slabs meet at the centre line of every seam, within a few cm at the
     edges; a flat slab over a ramp's bend can sit up to about 15 cm off the ribbon mid-slab,
     which the kerb covers) and the lowest ground under them (`base_cm`), so the kit pass can add a kerb
     where a walk ramps above its yard. Cars carry the tilt of what they stand on; mailboxes
     stand at the height of the walk beside them, with `base_cm` where their post meets the ground.
   - Trunks keep 0.4 m (trunk side) off every street and yard piece, and off sightlines.
     Street trees stand in the tree lawn (0.9 m in from the curb) on the sidewalk top, out of
     walk and driveway mouths, with crowns clear of Wren's box. The Iron Bridge's stop sign
     stands on its deck sidewalk between the truss posts (the bank beside it is cut away).
   The JSON files are the contract for the PCG pass below, which swaps the grey boxes for
   kit meshes and dresses by Wear.
6. **PCG, driven by the data:**
   - *Street* graph per road edge: curbs, gutters, street lights every 30 m, hydrants,
     power poles on the Flats and outskirts (wires, not buried). Parked cars are
     not dressing: Vehicles parks the town's real fleet at runtime, on the spots the
     dressing JSON lists.
   - *Parcel* graph per lot: fence line, path to the door, driveway, yard dressing by
     zoning and by the building's Wear (mown to overgrown, toys to rust), using
     `Data/World/decay_rules.json`. Reserve parcels get gardens, garages, sheds or a
     vacant lot, chosen by a hash of the address so they never change between runs.
   - *Wild* graph outside lots: woods on the bluff and valley sides, fields south,
     riverbank reeds, with exclusion corridors for sightlines.
7. **Landmark blockouts** (TWN-08): `Game/Scripts/ith_town_landmarks.py` runs
   `Tools/landmarks.py` and places grey-box set pieces in `L_Town_Terrain`, with named
   anchors in `Data/Town/landmarks.json` (cm, UE axes) for Gameplay, Narrative, VFX and
   Slice:
   - *The Falls* (the Came Up Laughing spot, sim place `the_falls`). The water slides
     0.3 m over a limestone lip and drops 7.9 m almost straight down
     (`river.falls.curtainY`). Behind the curtain is a 5 m deep cave with a ledge 0.9 m
     above the pool, and a stone stair is cut into the town bank up to the overlook. The
     terrain carves the cave floor and the stair's trench, because a Landscape can't
     overhang. The valley floor climbs 7.9 m between y 300 and 360 (`aboveFallsRise`,
     not on the bluff top), and above the crest the banks near the water are lifted to
     1.5 m over the upper river (`bankBoost`), so it never floods them. Mill Road's
     houses start below the climb (`lotsFrom`). Anchors: `dare_rock`, `dare_witness`, `behind_the_curtain`,
     `stair_top`, `railing_carving` (TWENTY-SIX FEET...), `coin_viewer`, `curtain_top`,
     `spray`, `plunge_pool`, plus a `placeVolume` for the sim's place.
   - *The Pikes' field* behind the Schoolhouse. It is graded level into the East Slope
     (`terrain.grading`), with home bleachers in the east bank facing west over the field
     to the town and the Falls, a press box, goalposts, lights and a fence.
   - *The cemetery grounds* behind the gate lodge. A fieldstone wall runs round them,
     broken where roads and the lodge are. Twelve founders' stones stand at the top,
     facing the Falls, with gravel aisles between. `cemeteryPlots` lists 2,894 graves in
     burial order (founders first, then rows downhill), each stone facing the Falls, so
     headstones can be placed as the sim buries people.
   - *Town Hall* gets anchors only, because it stands on Slice's Wren Street and its
     building is World's `town_hall` recipe.
8. **Hand-built set pieces** for the landmarks: the Falls (mesh, spray, the curtain kids
   stand behind, carved railing), the Iron Bridge, St. Agnes, the cemetery terraces, the
   Undertow on pilings, the mill and log pond, the water tower, the Rivoli, the mall,
   the quarry. Each is its own Level Instance inside its district.

Assets: free and commercially shippable only (Fab Standard / Megascans, CC0), every one
logged in `SourceArt/Town/LICENSES.md` before import.

## Rebuilding the data

```sh
python3 SourceArt/Town/Tools/towngen.py              # rewrite Data/Town/*.json
python3 SourceArt/Town/Tools/towngen.py --check      # fail if they are stale
python3 SourceArt/Town/Tools/landmarks.py            # rewrite Data/Town/landmarks.json (+ .glb)
python3 SourceArt/Town/Tools/streetdress.py          # rewrite Data/Town/street_dressing.json (+ .glb)
python3 SourceArt/Town/Tools/yards.py                # then yard_dressing.json (reads street_dressing.json)
python3 SourceArt/Town/Tools/wild.py                 # then wild.json (reads both)
python3 SourceArt/Town/Tools/towngen.py --svg SourceArt/Town/Preview/town_plan.svg
python3 SourceArt/Town/Tools/towngen.py --heightmap Generated/marrow_falls.r16
python3 -m unittest discover SourceArt/Town/Tools/tests
```
