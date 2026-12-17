# Build and buy pieces: world art plan (BLD-04 / COL-13)

*It's History, a game by Apoth/TP.* Build studio's `Data/Build/catalog.csv` (PR #30) names a kit
module for every piece. This is World art's plan for the ones marked `TBD:`. Existing references
(`SM_Plinth_1x1`, `SM_Floor_1x1`, walls, roofs, `SM_Porch_1x1`, `SM_Steps_1x1`, fences, `SM_Mailbox`)
already exist in `Data/World/kit.json`.

## Wear contract for built pieces

- Every built piece uses the same masters and the same `Wear` scalar as buildings.
- `Wear = 1 - Piece::condition10 / 1000` (condition10 is 0..1000; buildings use condition 0..100).
- Stage names match `Data/World/wear_stages.json`. Ranges are `[wear_min, wear_max)`: a value exactly on
  a boundary is in the *higher* stage, as in `ihb::wearStage` (aligned in BLD-04; `ith_common.wear_stage`,
  the preview and the tests follow it). Sim `Building::stage()` still keeps condition 20.0 exactly in
  Derelict; only exact edges differ.
- `wear_pct` (catalog) changes how fast condition falls, not how a Wear value looks. Art never reads it.
- Survivors (`survivor=1`) need a remnant look at `ruin`/`empty_lot`: listed per piece below.

## What exists now (BLD-04)

- `Data/World/kit_build.json` lists a module for every `TBD:` piece in the catalog, with size, slots,
  `use`, and `catalog` (the piece ids). Builders: `SourceArt/World/Tools/kit_build.py` (kitgen picks
  them up via `register_builder_modules()`); `python3 SourceArt/World/Tools/kitgen.py` writes them.
- Size = `[catalog d, catalog w, height]` in cm (w along module Y, d along X; furniture faces +X with
  its back to a wall at X 0). Exceptions: hedge and garden wall are edge pieces like the fences
  (`mount: edge`, X = thickness); poster and height chart are wall-mounted (`mount: wall`).
  `SM_Pool` is 1200x900 (pool_large, base mesh) with variant `small` (900x600, mesh `SM_Pool_Small`)
  for pool_small (`variant_sizes`, `catalog_variant`).
- Basement and pool sit below grade: pivot at the bottom, `grade_z` says where ground is (place at
  Z = -grade_z).
- Survivors have a `remnant` variant (`<id>_Remnant`, pool `SM_Pool_LargeRemnant` / `_SmallRemnant`)
  for ruin and empty_lot: basement, pool, garden wall, tree, treehouse. Existing survivors
  (`SM_Fence_Iron_1x1`, `SM_Steps_1x1`, `SM_Mailbox`) have no remnant mesh yet.
- New slots (in kit_build.json `material_slots`, made by `ith_make_materials.py`): Floor
  (M_ITH_Building stone), Wood (siding layer), Fabric (paint layer), Foliage (M_ITH_Foliage, seasonal, WLD-09), Water
  (M_ITH_Glass), Decal (M_ITH_Sign). Slots per module differ a little from the plan below (e.g.
  garden bed is Wood/Ground/Foliage, pool adds Trim coping and a Metal ladder); kit_build.json wins.
- Tests: `BuildCatalogKitTests` in `Tools/tests/test_tools.py` checks the catalog against the kit.

## Yard and structure modules (kitgen placeholders first, then scanned materials)

Sizes: yard pieces in 3 m cells (300 cm), furniture in 50 cm units, as in the catalog.

| Module | Size (cm) | Slots | Remnant (ruin / empty lot) | Surfaces (Megascans claimed 16 Dec) |
|---|---|---|---|---|
| SM_Basement_1x1 | 300x300, 250 deep below plinth | Wall, Floor | open pit with block walls, water at bottom | Smooth Concrete, Concrete Damaged |
| SM_Stairs_1x1 | 300x300x300, switchback, 16 x 18.75 cm risers, 28.57 going + rail | Trim, Floor | stringers only | Painted Planks |
| SM_Deck_1x1 | 300x300x60, joists + boards | Trim, Floor | joists with gaps | Painted Wooden Planks |
| SM_Pool | 2x3 or 3x4 cells, coping + shell + water plane | Wall, Floor, Water | cracked empty shell, leaves, then outline in grass | Smooth Concrete, Dirt, Leakage |
| SM_Path_1x1 | 300x300x5 stepping slabs | Floor | slabs sunk in grass | Dirty Sidewalk Tiles, Lawn Grass |
| SM_Driveway (1x2) | 300x600x5 | Floor | cracked, weeds through | Asphalt Road, Dried Asphalt |
| SM_Patio_1x1 | 300x300x10 | Floor | tilted slabs | Dirty Sidewalk Tiles |
| SM_Hedge_1x1 | 300x80x150 | Foliage (`MI_ITH_Foliage_Hedge`, evergreen) | overgrown then gone (no remnant) | later a hedge scan |
| SM_GardenWall_1x1 | 300x40x120, coping | Wall, Trim | broken courses | Brick Wall Worn, Red Brick Wall |
| SM_GardenBed_1x1 | 300x300x30 timber edge + soil | Trim, Floor | soil mound with weeds | Soil, Mossy Soil |
| SM_Tree_Sapling | grows, does not wear (`wear_pct 0`) | Foliage | stays (survivor) | needs a free tree set (Fab/Megascans or PCG) |
| SM_Treehouse | platform + walls in a tree, name carved (signature) | Trim, Wall | platform boards and the carved name survive | Painted Planks |
| SM_HeightChart | decal on a door frame | Decal | survives while the frame does | our own decal (pencil marks) |

## Furniture

Bed single/double, sofa, armchair, dining table, desk, bookcase, CRT TV, record player, poster,
fridge, stove, grandfather clock, upright piano, garden bench, grill, swing set.

- Look: modern with 80s-90s pieces (CRT, record player), conventional, lived-in.
- Source order: free Fab assets that ship under the Standard Licence, then Megascans 3D, then our own
  meshes. Every asset gets a row in `LICENSES.md` before import.
- All furniture uses the same masters, so `Wear` fades fabric, scuffs wood and rusts the grill with one
  value. Kept pieces (`keep_pct` high: clock, piano) also get the Echo amber outline when they belong to
  a past life.

## Order of work

1. kitgen placeholders for the yard and structure table (same pivot rules as buildings), plus kit.json
   entries, so Build's previews stop showing gaps.
2. Real scanned surfaces in the masters (WLD-03 next step), which these pieces share.
3. Furniture sourcing pass with licence rows, then the tree set.
