# Decay dressing with PCG (WLD-05)

*A game by Apoth/TP.* Rules: `../../../Data/World/decay_rules.json`. Materials handle the continuous look (Materials.md);
PCG adds and removes **things**: grass, weeds, ivy, junk, rubble, meadow.

## Graph: PCG_ITH_LotDecay

One PCG component per building actor (`Generation Trigger: On Demand`). Inputs:

- Wear in 0..100, computed as `100 - View.Condition` (or `View.Wear * 100`; the view's `Wear` field is 0..1), and `Generation`, from the actor's `FIHBuildingView`,
- the lot footprint and the building's surface tags (`yard`, `paths`, `facade_base`, `facade`, `roof`,
  `openings`, `interior_floor`, `footprint`), set as component tags on the kit pieces and lot splines,
- `Season` from `MPC_ITH_World`.

For each rule in `decay_rules.json`:

```
ramp     = smoothstep(wear_from, wear_full, Wear) * (1 - smoothstep(fade_from, fade_full, Wear))
points   = SurfaceSampler(surface = rule.on, density = rule.density * ramp * season_boost)
         | or, for 'chance' rules: one candidate per socket, kept if Random(seed) < chance * ramp
points   = DensityFilter(seed = hash(building_id, generation, rule.id))   // deterministic
points   = Exclude(building footprint, paths, door swing, 60 cm around actors' walk paths)
spawn    = StaticMeshSpawner(mesh_set)  or  Decal spawner for decal_* sets
```

Regenerate only when the lot's Wear crosses one of the rule's edges by more than 2 points, or when its
stage changes, never per frame. During a time skip, Slice steps Wear from the before value to the after
value (`OnTimeSkipResolved` gives each building's condition before the gap), and the graph regenerates at
about 8 steps across the animation, so weeds and ivy visibly grow in.

## Determinism

Every random choice is seeded from `hash(building_id, generation, rule_id)`, so the same lot at the same
Wear always looks the same. A player who comes back 30 years later finds the same crack in the same path,
grown longer. This is the visual version of the sim's determinism rule.

## Stage swaps (not PCG)

Done in `OnBuildingViewChanged` when `bStageChanged` (see `stage_swaps` in the JSON): boards at Derelict,
caved roof and broken upper walls at Ruin, everything but the survivor object at Empty lot.

## Mesh sets needed

`grass_short`, `grass_tall`, `flower_beds_pots`, `bike_toy_hose_bbq`, `weeds_small`, `leaves_dead`,
`gutter_bent`, `glass_cracked_taped`, `car_on_blocks_80s` (original designs: no real car brands),
`shrub_wild`, `boards_plywood`, `ivy_climbing`, `rubble_bricks_wood`, `tree_sapling`,
`meadow_wildflowers`, `slab_cracked`, decals `decal_cracks`, `decal_streaks`, `decal_graffiti` (original
tags only, never words or offensive), `decal_roof_holes`. Foliage and scatter mostly from Megascans and
Poly Haven; log each in `../LICENSES.md`.
