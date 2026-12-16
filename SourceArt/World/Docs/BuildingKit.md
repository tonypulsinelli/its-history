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
