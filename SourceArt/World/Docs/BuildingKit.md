# Modular building kit (WLD-02)

*A game by Apoth/TP.* Contract: `../../../Data/World/kit.json`. Placeholders: `python3 SourceArt/World/Tools/kitgen.py`
(42 .glb files, tested). Final meshes replace placeholders **with the same names, sizes, pivots and
material slots**, so recipes and actors never change.

## Grid

- Units cm, UE axes. Cell 300 x 300, snap 50, storey 300 (commercial ground floor 400), wall 20, plinth 40.
- Module space: X out of the facade, Y along it, Z up, pivot bottom-left-back.
- Chamfer 4 cm on every exposed edge, 8 cm on roofs and trims. Pieces that tile along Y keep sharp
  ends so neighbours join without a groove.
- Vertex colour: R = edge mask (chamfer faces), G = height 0..1 (for grime rising from the ground).
  The masters read both (Materials.md).
- UV0 world-scale, 1 UV = 100 cm, for tiling scans; UV1 for lightmaps is unused (Lumen).

## From modules to a building actor

Engine contract (Slice, `Docs/INTEGRATION.md`): subclass `AIHBuildingActor`, turn off
`bUsePlaceholder`, stay inside `GetFootprint()`, pivot at ground centre, front door facing local -Y.
Facade rows are placed with yaw -90 deg. Register each class in the `UIHBuildingKit` data asset (workplaces by the sim's names in `Config/defaults.json`).

Cells are given as deep x wide. Body + deepest front extra + 50 cm yard on every side must fit the lot; `Tools/tests` checks every recipe against the lot sizes. Houses are small boxes for now: bigger homes come from L-plans and side wings in the final kit, still inside 800 x 800.

| Sim kind | Lot (cm) | Recipe | Body (cells) | Notes |
|---|---|---|---|---|
| House | 900 x 900 | house | 2 x 2, 1-2 storeys + 200 cm porch | gable or hip; variants by `AppearanceSeed`, new design when `Generation` changes |
| School | 1800 x 1300 | school | 3 x 5, 2 storeys | brick, portico, flagpole, parapet |
| TownHall | 1700 x 1400 | town_hall | 3 x 4, 2 storeys | stone, hip roof, clock cupola (survivor); records live here |
| Cemetery | 1900 x 1500 | cemetery | 4 x 6 | iron fence and gate; headstones placed by the sim |
| Workplace "Corner Store", "Clinic", "Newspaper" | 1300 x 1100 | storefront | 2 x 4, 2-3 storeys | brick, shopfront glass, sign band, awning |
| Workplace "Diner" | 1300 x 1100 | diner | 2 x 4, 1 storey | chrome, rounded corners, ribbon windows, rooftop neon |
| Workplace "Lumber Mill", "Auto Shop" | 1300 x 1100 | workshop | 3 x 4, 1 storey | barn-like shed, roller doors |
| (dressing) | - | church | 5 x 3 | stone nave, steeple, lancets; not a sim building, lives in our Wren Street sub-level |

## Modules

28 modules (`kit.json` `modules`), grouped:

- **Structure**: Plinth, Floor, Wall Solid / Window (double-hung, picture, bay*) / Door (panel, half-glass,
  double) / Shopfront / Lancet / Band, Corner Round.
- **Roofs**: Gable section, Gable end, Hip end, Flat, Parapet, Steeple.
- **Commerce**: Sign band, Awning (striped, solid, frame only), Diner roof sign.
- **Domestic**: Porch, Steps, Chimney, Mailbox, Picket fence.
- **Civic and cemetery**: Portico, Headstone (round, square, cross, flat marker, obelisk), Iron fence,
  Iron gate, Mausoleum.

Variant meshes are named `<id>_<Variant>` (e.g. `SM_Headstone_Obelisk`); the plain `<id>` is the first variant.

\* *Bay* needs more than a 20 cm wall; for now it is a wide triple window. A real bay becomes its own
module `SM_Bay_1x1` (60 cm deep) in the final kit.

### Known kit gaps (to close in the final meshes)

1. `SM_Roof_Gable_1x1` spans one 300 cm cell in X, but houses are two cells deep: add
   `SM_Roof_GableSlope_1x1` (one slope) and build the roof from two mirrored slopes.
2. Church `steep_gable` needs `SM_Roof_SteepGable_1x1` (60 deg pitch).
3. `SM_Roof_Hip_Corner` is a hip **end**; an L-shaped inside corner (`SM_Roof_Valley`) is needed for L
   plans.
4. Wear-stage meshes: `SM_Wall_*_Broken`, `SM_Roof_*_Caved`, `boards_plywood`, `door_boarded`,
   `step_broken`, `slab_cracked` (see DecayDressing.md stage swaps).

## Interior pieces (WLD-08)

For Interiors (INT-01), House A. Contract: `Data/World/kit_interior.json` (merged via `module_files`),
builders `Tools/kit_interior.py`, tests `InteriorKitTests`. Same grid, axes and pivot (bottom-left-back)
as the exterior kit.

| Module | Size X x Y x Z (cm) | Slots | Variants (mesh suffix) |
|---|---|---|---|
| `SM_Wall_Interior_1x1` | 20 x 300 x 300 | Plaster, Trim | `plain` (base), `chair_rail` |
| `SM_Wall_InteriorDoorway_1x1` | 20 x 300 x 300 | Plaster, Trim, Metal | `door` (base), `open` |
| `SM_Floor_Interior_1x1` | 300 x 300 x 20 | Floor, Wood, Plaster | `wood` (base), `carpet`, `tile`, `linoleum` |
| `SM_Stairs_L` | 300 x 600 x 400 (rise 300) | Trim, Floor, Metal | `wall` (base), `open` |

- **Partitions**: 12 cm plaster core at module X 4..16, baseboard (10 cm) and crown moulding on both
  faces, so the module is 20 cm like the exterior walls. Centre it on a cell line: module X = line - 10
  (faces at line +/- 6). Z = storey base (top of the floor). Crown sits under the ceiling at Z 268..280;
  Z 280..300 hides inside the floor above. Ends are sharp so pieces tile along Y; a partition that meets
  an exterior wall may run into it (the overlap is hidden). `chair_rail`: rail at 84..92 cm.
- **Doorway**: rough opening Y 105..195, Z 0..210, jamb lining 2 cm -> **clear 86 x 208** (82 cm past the
  hinges and stops with the door open). Architrave 7 cm on both faces with plinth blocks; baseboards stop
  at it. `door` = closed six-panel leaf on the stop line (X 8..12), hinges on the -Y jamb, knob on the +Y
  side, so mirror the module (yaw 180) to swap the swing side. An opening door needs a separate leaf mesh.
- **Floors**: 20 cm like `SM_Floor_1x1`. Place at Z = storey base - 20, so the top is the walking level
  and the underside (Plaster ceiling board) is the ceiling of the room below at 280. On the ground storey
  use Z = plinth - 19 (1 cm proud of the plinth top, no z-fighting). Finish Z 18..20 in the Floor slot,
  plywood and joists (40 cm centres along Y, they tile) in Wood. Suggested Floor-slot MIs per variant:
  `variant_materials` in the JSON (wood -> `MI_ITH_Wood_Wood_Fresh`, carpet / linoleum -> Fabric pastels,
  tile -> `MI_ITH_Floor_Masonry_Stone`).
- **New slot `Plaster`**: M_ITH_Building, `paint` layer (`stucco` for textured plaster); MIs
  `MI_ITH_Plaster` (trim white) and `MI_ITH_Plaster_Siding_<Pastel>` from `ith_make_materials.py`. The
  exterior `Wall` slot follows the recipe's siding/brick layer, so it can't serve interior paint.
- **Stairs (`SM_Stairs_L`)**: 17 equal risers of 17.65 cm, going 28.57 cm (200 cm per 7 treads, the same
  going as `SM_Stairs_1x1`, which is now 16 x 18.75 cm; both within the 19 cm / 25 cm limits), 100 cm
  flights. Footprint is a **1 x 2 cell strip** (X 300, Y 600). Flight 1 climbs +Y along the back wall
  (X 0..100) from Y 271 to a quarter landing in the corner (X 0..100, Y 500..600, Z 159); flight 2 climbs
  +X along the end wall and **arrives at X 300, Y 500..600** onto the floor of the neighbouring cell. On the
  upper storey, **floor cell Y 0..300 as usual** (headroom over flight 1 is 244 cm); **leave cell Y 300..600
  open**: the module includes the well's fascia and gallery guard on its -Y and +X edges (Z 280..400), which
  is why its bounding box is 400 tall. Place at Z = storey base. `wall` expects walls at X 0 and Y 600
  (skirt boards, wall rails on brackets, the skirt continues as baseboard to Y 0); `open` has balustrades
  on every side. For the other hand, mirror in Y (scale Y -1, then offset by 600).
- **Not in the kit yet**: an interior lining for the inside face of exterior walls (their X 0 face still
  shows the exterior `Wall` layer), a separate swinging door leaf, a straight stair, an upper-storey guard
  for wells not made by `SM_Stairs_L`.

## Variation without repetition

- House: siding colour from `siding`, trim from `trim`, roof from `roof_pick`, porch on/off, chimney side,
  window variant per storey, picket fence or hedge, all from `hash(building_id, generation)`.
- No two neighbouring lots share siding colour and roof colour.
- Renovation (condition jumps up) re-rolls colour within the same palette group and keeps one older
  piece in the old colour.

## Making the final meshes

- Model to the placeholder's bounding box and pivot; keep material slot names exactly.
- Nanite on for everything opaque. Glass is Masked/Opaque (Nanite has no translucency), see Materials.md.
- Surfaces from scanned sets (Megascans/Poly Haven/ambientCG) applied through the masters; no baked
  colour in the mesh, so palette and Wear stay data-driven.
- Every new third-party asset: add a row to `../LICENSES.md` first.
