# Street dressing (WLD-07)

*A game by Apoth/TP.* Rules: `../../../Data/World/street_dressing.json`. Props: `../../../Data/World/kit_street.json`
(builders in `../Tools/kit_street.py`). Generator: `../Tools/dressgen.py`. Spawner: `../Editor/ith_dress_street.py`.

The street is where the town's history is most public: the payphone nobody removed, the stop sign that
leans a little more each life, the wagon that has not moved in years. Dressing is dense on purpose
(Art Bible section 10) and its meaning changes with upkeep, not its density.

## Run it

```sh
python3 SourceArt/World/Tools/kitgen.py -q          # street kit meshes (38 modules incl. 4 trees)
python3 SourceArt/World/Tools/dressgen.py           # Wren Street -> Generated/Dressing/wren_street.json + .png
python3 SourceArt/World/Tools/dressgen.py --all     # whole town -> town.json (~13.6k placements, 2-5 s)
python3 SourceArt/World/Tools/dressgen.py --street "Elm Street" --upkeep 0.3 --lot-wear 60   # preview another state
```

In the editor (level open, kit imported with `ith_import_kit.py`):

```
py "<repo>/SourceArt/World/Editor/ith_dress_street.py"                       # Wren Street, preview state
py "<repo>/SourceArt/World/Editor/ith_dress_street.py" town upkeep=0.3 wear=60
py "<repo>/SourceArt/World/Editor/ith_dress_street.py" wren_street skip=surface   # if the level already has curbs/slabs
py "<repo>/SourceArt/World/Editor/ith_dress_street.py" clear
```

It replaces only its own actors (tag `ITH_Dressing`), one HISM actor per mesh in outliner folder
`World/Dressing/<scope>`. Per-instance custom data: **0 = wear bias**, 1 = tint (0..1), 2 = fails_below.

## What goes where

Cross-section, measured from the curb face (road `width` is curb to curb; `sidewalk` lies beyond it):
curb (30 cm) | furniture zone (lamps, hydrants, bins, benches, poles) | clear walk (>= 90 cm) | frontage
strip (planters, shop clutter, bus shelters) | lot. Roads without a sidewalk get props on a 140 cm shoulder.

| Rule | Downtown (Wren) | Arterial | Residential / flats / hill |
|---|---|---|---|
| Lights | acorn post lamps every 15 m, staggered; a cobra head at each block end | cobra every 32 m, alternating | cobra every 42-50 m one side; acorns on the hill |
| Poles and wires | none (downtown is undergrounded) | wood poles every 38 m, right side, spans + transformer every 4th | every 34-40 m, spans, transformers |
| Hydrants | every 50 m, at least 2 a block, alternating | 90 m | 120-150 m |
| Furniture | bins, benches, planters, bike racks, news boxes at block ends, mailbox, payphones | bins, benches, news boxes | none (lots carry the life) |
| Bus stops | - | shelter + flag every 250 m, alternating, 15 m no-parking zone | - |
| Parking | both sides, 6.2 m stalls | both | one side |
| Trees | small maples in iron grates every 15 m, staggered between the lamps | maples in grates every 16 m | maples and oaks behind the walk every 11-16 m |
| Surface | curb tiles 2 m, slabs 1.5 m (scaled to the sidewalk), manholes, curb-inlet drains at block ends | same | same (flats: no curb) |

Junctions (from `roads.json` node `control`): `signal` = a mast per approach on the right-hand curb, arm
over the lanes; `signal_blinking_yellow` = the flasher variant (Wren x Main); `stop_all_way` = stop sign per
approach; `stop_minor` = stop signs for `stopFor` streets (or the lower-class streets); every junction or
bend between two named streets gets a street-name post at the most perpendicular corner. Street props stop
`corner_radius` (4.5 m) past the crossing street's sidewalk; parking stops 5 m further back.

Lots (by sim kind; workplaces also by name): houses get a driveway beside the house on a seeded side when
the side yard fits, then a car on it, bins at its mouth, a hoop at its head, a kid's bike, hose reel,
picnic table and leaf pile (lot-line fences, house mailboxes and back-yard sets are Town's baked yard
meshes, TWN-16; the side_line rules stay at chance 0); shops get planters, bins, benches and news boxes on the
frontage strip (door kept clear) and bins and bags out back; the Newspaper gets three news boxes, the
Corner Store a payphone, the Auto Shop a yard of tired cars, the School bike racks and hoops.

Nothing is placed on a carriageway (except parked cars, manholes, drains, gutter cones and leaves), on a
driveway (except the car on it), or inside any lot's building footprint; solid props keep 15 cm apart.
Tests check all of it.

## How upkeep and Wear are read

Upkeep and lot Wear are **not inputs** to the generator. Every state is generated, and each placement carries
the band where it exists: `show.upkeep = [lo, hi)` (town upkeep 0..1 = `MPC_ITH_World.Upkeep`, the town
average condition / 100) and `show.lot_wear = [lo, hi)` (building Wear 0..100). The editor script, or later
the runtime, keeps the placements whose bands contain the current values.

- **Litter and roadworks** (garbage bags, leaf piles, cone clusters) appear one by one as upkeep falls below
  each item's seeded threshold (0.6, 0.45, 0.4 downtown).
- **Parked cars** thin out (density 0.8 at full upkeep to 0.3 at zero downtown); the cars that remain at zero
  upkeep get +0.2 wear: they are the ones nobody moves.
- **Missing**: 30% of stop and street-name signs, bus flags, bins, planters, news boxes and payphones are gone
  below 0.35.
- **Tilted**: 30% of poles, lamps, signs and mailboxes lean 3-7 deg below 0.45 (a second, tilted copy).
- **Lights that fail**: half the lamps, payphone headers, shelter lightboxes and signals have custom data 2 =
  fails_below; the light material goes dark or flickers when `Upkeep < fails_below`.
- **Material Wear**: street props `saturate((1 - Upkeep) * 0.9 + bias)`; lot props `saturate(Wear/100 + bias)`.
  Bias = module `age` (payphone +0.2, wagon +0.2, pole +0.15) + seeded jitter +-0.08 + rule extras.
- **Lot clutter** follows the lot's Wear the way `decay_rules.json` does: toys and hoses only on kept lots,
  bags and cones on shabby ones.

Wren Street at the preview state (upkeep 0.7, lot wear 15): 837 of 895 placements visible, 201 of them props
(the rest curb, slabs, manholes, drains). At upkeep 0.1 and lot wear 80 it is still 180 props: fewer cars,
more litter.

## Trees (WLD-09)

Four kit trees in `kit_street.json` (layer `trees`, builders in `kit_street.py`): bark and limbs on the
Wood slot, leaves as separate chunky clumps on the Foliage slot (`M_ITH_Foliage`, see Materials.md), so the
season clips the clumps away and leaves visible bare limbs in winter.

| Module | Size (cm) | Tris | Where | Autumn |
|---|---|---|---|---|
| `SM_StreetTree_Maple` (variants `grate`, `lawn`) | 700 x 700 x 880, 61 clumps | 7.7k / 7.1k | downtown + arterial grates, residential verges, yards | red-leaning (`MI_ITH_Foliage_Maple`) |
| `SM_StreetTree_Oak` (`grate`, `lawn`) | 1000 x 1000 x 1000, 77 clumps | 9.4k / 8.8k | residential verges (too wide for downtown) | orange-brown |
| `SM_YardTree_Birch` | 450 x 450 x 600, 45 clumps, white bark | 5.3k | front and back yards | yellow |
| `SM_Tree_Conifer` | 450 x 450 x 900, 7 tiers + skirt | 1.6k | mostly back yards | evergreen, darker in winter |

Pivot as every kit module (bottom-left-back), so the trunk is at (sx/2, sy/2); `base` is the trunk
footprint (dressgen collision), `crown` the crown diameter (lot placement and the PNG preview).

Rules (`classes.<class>.trees` in `street_dressing.json`, `Dresser.dress_trees`): street trees go in after
lights, hydrants, bus stops and furniture, so they fill the gaps between them.

- **Downtown / arterial**: zone `furniture`, a 120 cm tree grate 38 cm behind the curb face (walk of >= 90 cm
  left behind it); downtown at the lamp spacing with phase +0.5 and the same stagger, so trees fall between
  the acorn lamps; small maples (scale 0.80-0.92) for the narrow sidewalks.
- **Residential, hill, flats**: zone `verge`, 130 cm behind the back of the sidewalk (Town has no separate
  tree lawn and the 180 cm residential walk is too narrow for a grate), maples 3 : oaks 2, `lawn` variant.
- Kept clear of: junction sight lines (`junction_clear`, 6-8 m past the usual corner clearance), driveway
  curb cuts and driveways (a 60 cm ring around the trunk), bus-stop zones, hydrants (3 m), buildings,
  carriageways, and every solid prop by 80 cm. A blocked station tries +-2 m and +-4 m along the street.
- **Yard trees** (House lots): `pool:yard_trees` in the back yard (two tries, 80 %; birch 3 : conifer 3 :
  maple 1) and `pool:yard_trees_front` in the front yard (50 %); trunks 120 cm off the house, driveway and
  road, and 40 % of the crown kept off the house and the parcel edge. Lot trees use the module's
  `lot_variant` (`lawn`, never a sidewalk grate) and are layer `trees`.
- Trees never vanish with upkeep; they wear: material Wear `= saturate(Wear + custom data 0)` browns and
  thins the crown (a dead street tree at low upkeep / high lot wear).

Counts: Wren Street 17 maples (Wren is downtown and has no house lots); the whole town 836 trees (608
street, 228 yard). `ith_dress_street.py` spawns them like every other placement (one HISM per tree mesh,
the module's `materials` overrides on the component).

## Determinism

Seeds are `sha256(seed | road, node or lot id | rule | index)` fed to `random.Random`; no `hash()`, sorted
iteration, and the tests run the generator under two `PYTHONHASHSEED`s and compare bytes. The same street
always dresses the same, so a later life finds the same leaning sign.

## Known gaps

- Town data has no driveways: dressgen derives them (houses only). Town should own driveways (and curb cuts)
  in `lots.json`; dressgen will read them when they exist.
- Z comes from the road shape and lot transform, not the landscape; on slopes snap to ground after spawning.
  Wire spans do not pitch with the slope.
- Chain-link mesh is modelled as wires (opaque Metal); a masked chain-link material would be cheaper.
- Slab and curb pieces may duplicate surfaces Slice built by hand on Wren Street: spawn with `skip=surface`.

## Slice handoff: kit trees on Wren Street (WLD-09)

Today `AIHTownDirector::BuildGround` (`Game/Source/ItsHistory/Private/IHTownDirector.cpp`, the two
`TreeT`/`TreeC` pairs in the lamp-and-tree loops, ~line 258 for the slice rows and ~line 356 for the
roads.json streets) spawns a cylinder trunk and a green sphere, so trees are full and green in winter.
Smallest change (Slice owns the file; World art did not touch it):

1. In `BuildGround`, once: `UStaticMesh* TreeMesh = LoadObject<UStaticMesh>(nullptr,
   TEXT("/Game/ItsHistory/World/Kit/SM_StreetTree_Maple.SM_StreetTree_Maple"));` (the `grate` variant;
   `nullptr` if World's kit is not imported -> keep today's primitives as the fallback).
2. In both tree branches, when `TreeMesh` is set, replace the two `Add(...)` calls with one component that
   does **not** go through `Add` (that lambda overrides slot 0 with BasicShapeMaterial; the kit mesh must
   keep its own slot materials: `MI_ITH_Wood_Foliage_Bark`, `MI_ITH_Foliage_Maple`, iron grate):

   ```cpp
   const float TS = 0.85f;                                           // downtown size, as dressgen
   const FRotator TR(0.f, float((k * 7919 + S * 104729) % 360), 0.f);  // any stable yaw
   const FVector TAt = At + Outward * 60.f;                         // 100 cm from the road edge: the grate clears the curb
   UStaticMeshComponent* T = NewObject<UStaticMeshComponent>(this, *(TEXT("Tree") + N));
   T->SetupAttachment(Root);
   T->SetStaticMesh(TreeMesh);
   T->SetRelativeScale3D(FVector(TS));
   T->SetRelativeRotation(TR);
   T->SetRelativeLocation(TAt - TR.RotateVector(FVector(350.f, 350.f, 0.f) * TS));   // kit pivot is the corner
   T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
   T->RegisterComponent();
   ```
   (`Outward` = the unit vector from the road toward that pavement: `Side * (S == 0 ? 1 : -1)` in the
   roads.json loop, `FVector(0, Side == 0 ? 1 : -1, 0)` in the row loop; `N`/`k`/`S` as in the loops.)
3. Editor, once: run `Game/Scripts/ith_world_house.py`, then `Game/Scripts/ith_world_trees.py`
   (runner `run_script` names, no args). The second builds `M_ITH_Foliage` if missing and imports the four
   tree modules with all their variants (`SM_StreetTree_Maple`, `SM_StreetTree_Maple_Lawn`, oak, birch,
   conifer) into `/Game/ItsHistory/World/Kit`.

The leaves then follow `MPC_ITH_World.Season`, which `AIHLightingAtmosphere::WriteWorldParameters` already
writes; nothing else is needed at runtime. Alternative with no C++ beyond deleting the two tree branches:
dress the level with `ith_dress_street.py wren_street layers=trees` (17 maples between the acorn lamps, as
HISM), but that bakes trees into the level instead of the director's runtime layout.


## Runtime street dressing (WLD-10)

The packaged game builds the town at runtime, so the dressing now ships as data, not level actors.

- `python3 SourceArt/World/Tools/dressgen.py --runtime` writes `Data/World/dressing_town.txt`. It holds the
  whole town (about 13,500 placements) as compact tab-separated text, with every state's props and their
  visibility bands. Rerun it whenever `Data/Town/roads.json`, `lots.json`, `Data/World/street_dressing.json` or
  the kit changes. `ctest` in `Libs/World` fails while the file is stale (`--check-runtime`).
- `Libs/World` (C++17, sim-core rules) parses the file (`ihw::parse`) and picks the props for a town state
  (`ihw::select(d, upkeep, lotWear[])`). Bands are `[lo, hi)`. A lot with no wear entry uses the file's
  preview wear. `ihw::instanceWear` is the custom-data-0 value: `saturate((1 - upkeep) * 0.9 + wear_bias)`
  for street props, the bias alone for trees (M_ITH_Foliage folds upkeep in itself).
- `Game/Source/ItsHistoryWorld` spawns `AIHStreetDressing` in every game world (`UIHWorldSubsystem`). It
  makes one HISM per kit mesh from `/Game/ItsHistory/World/Kit/` with no collision, 3 custom data floats
  (wear, tint, fails_below), and small props culled past 90 m. It refreshes at most once a second on
  `UIHSimSubsystem::OnStepped`, rebuilding only meshes whose shown set changed, and keeps what stands
  while the time-skip worker owns the sim. `ih.world.dressing 0` or `-ihnodressing` turns it off.
- Default `ExcludeLayers = surface, lighting, trees, parking` and `ExcludeMeshPrefixes = SM_Car_`: the town
  director still draws pavements, lamp posts and street trees itself, and cars (street parking and driveways)
  belong to the Vehicles studio's fleet (#182). When the director drops those primitives, clear the list (keep the director's
  point lights; the kit lamps carry no lights).
- Needs: the kit imported (`Game/Scripts/ith_world_kit.py`) and `Data/World/` staged to
  `Content/ItsHistory/Core/Data/World/` like the other studios' data (fallback in the editor:
  `<Project>/../Data/World/`).
