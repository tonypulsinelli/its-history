# Master materials and Wear (WLD-03)

*A game by Apoth/TP.* Masters live at `/Game/ItsHistory/World/Materials/Masters/`. Instances are made by
`../Editor/ith_make_materials.py` from `../../../Data/World/art_tokens.json`. Graphs are given as text so they can be
reviewed and rebuilt by hand in the editor.

## The one parameter

`Wear` (scalar, **0..1**, 0 new .. 1 ruin) = (100 - sim condition) / 100. At runtime
`AIHBuildingActor::ApplyWear` writes it into a dynamic instance of every material on the actor; in the
editor `ith_set_wear.py <condition>` does the same. Every master reads it; nothing else drives decay.

Instanced kit meshes (HISM / ISM: street dressing, Build mode's pieces) add **per-instance custom data 0**
on top: every master uses `W = saturate(Wear + PerInstanceCustomData[0])`. A plain static mesh component
reads 0 there. So an instanced user either leaves the instance's `Wear` at 0 and writes the piece's wear
(0..1, e.g. `1 - Piece::condition10 / 1000`) into custom data 0, or writes a bias on top of an MI's Wear.

Stage edges in 0..1: new 0.05, kept 0.20, worn 0.40, shabby 0.60, derelict 0.80, ruin 0.95.

Derived masks, computed once in `MF_ITH_WearMasks` and shared by every master:

```
W        = saturate(Wear + PerInstanceCustomData[0])
Fade     = smoothstep(0.05, 0.70, W)                     // paint fades toward bleach_target
Grime    = smoothstep(0.10, 0.80, W) * (1 - VertexColor.G)^2 * Noise(WorldPos * 0.7)   // rises from the ground
EdgeWear = smoothstep(0.05, 0.50, W) * VertexColor.R * Noise(WorldPos * 3)           // chipped chamfers
Peel     = step(1 - smoothstep(0.35, 0.75, W), PeelNoise(UV0 * 1.5))                 // patches show base layer
Moss     = smoothstep(0.30, 0.90, W) * saturate(dot(N, Up)) * AONoise                // on up-faces and corners
Rust     = smoothstep(0.25, 0.80, W) * MetalMask                                     // metal slots only
Cracks   = smoothstep(0.40, 0.90, W)                                                 // blends crack normal + dark
Wetness  = max(SeasonWet, Grime * 0.3)                                               // darkens + raises spec
```

Noise is world-space (`WorldPos` divided by the object scale is NOT used), so modules that touch share
continuous grime and moss across seams. Each building adds `hash(building id)` to the noise offset via a
per-instance random, so no two houses decay identically.

## M_ITH_Building (walls, trim, metal)

Parameters: `BaseColor` (vector, linear, the palette colour), `LayerIndex` (siding 0, brick 1, stone 2,
stucco 3, paint 4, metal 5), `Wear`, `UVScale` (default 1), texture sets per layer.

```
Layer   = TextureArraySample(LayerIndex)        // albedo-grey, normal, ORM per scanned set
Albedo  = Layer.GreyAlbedo * BaseColor          // scans are desaturated so palette stays data-driven
Albedo  = lerp(Albedo, bleach_target * Layer.GreyAlbedo, Fade * 0.6 * SunFacing)   // sun side fades more
Albedo  = lerp(Albedo, BaseLayer(LayerIndex), Peel)       // siding -> grey weathered wood, paint -> primer
Albedo  = lerp(Albedo, Albedo * grime, Grime)
Albedo  = lerp(Albedo, Albedo * 1.25 (lighter), EdgeWear) // chipped edges show lighter base
Albedo  = lerp(Albedo, moss, Moss);  Albedo = lerp(Albedo, rust, Rust)
Normal  = BlendAngleCorrected(Layer.Normal, CrackNormal * Cracks, PeelEdgeNormal * Peel)
Rough   = lerp(Layer.Roughness, 0.95, Grime) - Wetness * 0.35
AO      = Layer.AO * (1 - Grime * 0.25)
```

Texture sets (CC0 / Unreal-licensed, to be logged in `../LICENSES.md`): painted wood siding, red brick,
limestone ashlar, stucco, painted metal, weathered grey wood (peel base), primer, crack normal, moss,
rust, grime. 2K, packed ORM.

## M_ITH_Roof

Shingle / slate / terracotta / tarpaper / copper layers by `LayerIndex`. Wear adds: mottling (per-tile
random darkening from a tile-ID mask), Moss stronger (roofs are up-facing), missing-tile holes as an
opacity-masked layer from `Wear >= 0.6` (shows the underlay/rafters material), copper turning green:
`lerp(copper_new, copper_old, smoothstep(0.1, 0.7, W))`. Winter: snow layer on `dot(N, Up) > 0.5`, amount
from the season parameter collection `MPC_ITH_World.Snow`.

## M_ITH_Glass

Opaque (Nanite-safe), not translucent: a reflection-and-interior trick.

```
Interior = InteriorCubemap(parallax, per-building random room)   // fake rooms behind glass
Color    = lerp(Interior * NightLit, Reflection, Fresnel)
NightLit = MPC_ITH_World.Night * Lit                             // Lit is set per building from the sim:
                                                                // occupied and awake -> 1, else 0
Dirt     = smoothstep(0.2, 0.7, W): blends glass.dirty, adds streaks, lowers reflection
Cracked  = Wear >= 0.4 on seeded panes: crack normal + mask
```

### Window glow (per window, for Interiors)

Per-instance custom data on the window piece drives each window's glow (Interiors' `AIHInteriorActor`
publishes `FIHInteriorWindow.GlassEmissive` / `GlassColor`; whoever owns the window instance writes them
on `OnRoomLightChanged`). Indices 0..2 are taken by wear and street dressing (StreetDressing.md), so glow
starts at 3:

| index | meaning | not written |
| --- | --- | --- |
| 0 | wear added to `Wear` (every kit master) | 0 |
| 1, 2 | street dressing: tint, fails_below (other masters) | 0 |
| 3 | 1 = this window's glow is driven | 0 |
| 4 | glow strength, 0..1+ (`GlassEmissive`) | 0 |
| 5, 6, 7 | glow colour, linear RGB (`GlassColor`) | 0 |

```
Glow   = data3 == 0 ? MPC Night                       // not driven: old look, every window lit at night
                    : data4 * lerp(0.15, 1, Night)    // driven: 0 = dark; daylight dims it to 15%
Colour = data3 == 0 ? LIT_WINDOW : (data5, data6, data7)
Emissive = Colour * Glow * 3 * (not boarded, not broken)
```

This works on instanced meshes (ISM/HISM): `SetNumCustomDataFloats(8)`, then `SetCustomDataValue(Instance,
3..7, ...)`. Unwritten floats are 0 (= not driven), so an instancer with fewer floats (Build #162: 1, street
dressing: 3) or a plain `UStaticMeshComponent` keeps the old look. Write the colour whenever you set data 3
to 1, or the window glows black.

Boarded windows at Derelict are a mesh swap, not a material state. Close-up translucent glass
(`M_ITH_GlassClose`) only for interiors the camera enters.

## M_ITH_Ground (lots, sidewalks, streets)

Runtime virtual texture blend of grass / dry grass / soil / asphalt / concrete. Reads `Wear` of the lot
(lots are separate components) to dry the grass (`grass -> grass_dry` from 0.2), add bare patches (0.4),
and widen asphalt cracks; streets read the town's average upkeep from `MPC_ITH_World.Upkeep`.

## M_ITH_Sign

Emissive neon and painted sign bands. `Neon` intensity from night alpha; at `Wear >= 0.4` letters flicker
and drop out (seeded per letter, via a letter-index mask); at `>= 0.6` neon is off and the paint is
faded. Sign text comes from narrative data as a texture or text-render, never baked in.

## M_ITH_Foliage (leaves, WLD-09)

Leaves follow the season; bark does not (limbs are on the Wood slot, `M_ITH_Building` with the
`MI_ITH_Wood_Foliage_Bark` / `_BarkBirch` instances). Built by `Game/Scripts/ith_world_house.py`
(`MASTERS["M_ITH_Foliage"]`, kind `foliage`, `_build_foliage_graph`) as a **Masked, two-sided** placeholder
master; it is never a scanned master, so the house script's placeholder loop always covers it.

Parameters: `BaseColor` (summer green), `Wear` (0..1), `Evergreen` (0/1), `LeafHue` (centre of the autumn
gradient: 0 yellow, 0.5 orange, 1 red), `LeafHueVariation` (per-clump spread around it), the placeholder
tag, and `SeasonPreview` only when `MPC_ITH_World` is missing.

Inputs per pixel:

- `s` = `MPC_ITH_World.Season` (0..4: whole part 0 Spring, 1 Summer, 2 Autumn, 3 Winter; the fraction is
  the overnight blend into the next season, `seasonBlendHours` = 3 in Libs/Lighting).
- `r` = **vertex colour B**: kitgen writes one stable random in 0.02..0.98 per Foliage solid, and every
  leaf clump of the kit trees, hedges and saplings is one solid (`kitgen.PART_RANDOM_SLOTS`), so `r` is
  constant over a clump. No world-position noise is needed for the clump order. `h2 = frac(r * 7.31)` is a
  second, decorrelated per-clump value for colour.
- `t` = per-tree random: `frac(PerInstanceRandom + Noise(ObjectPositionWS))` (HISM instances and plain actors).
- `G` = vertex colour G (height in the mesh): crown tops turn first.
- `W = saturate(Wear + PerInstanceCustomData[0])` (dressgen's wear bias; 0 on non-instanced meshes).

Season weights: `wSum = ramp(s, 0, 1)`, `wAut = ramp(s, 1, 2)`, `wWin = ramp(s, 2, 3)`, `wSpr = ramp(s, 3, 4)`.
A clump shows while `r > drop` (opacity mask, clip 0.333):

```
seasonal = 0.15 wAut + 0.95 wWin - 1.10 wSpr + 0.16 (t - 0.5)(wAut - wSpr)
drop     = seasonal * (1 - Evergreen) + 0.85 * ramp(W, 0.3, 1.0)
mask     = saturate((r - drop) * 1000)
```

| Season value | Deciduous leaves | Evergreen (conifer, hedge, ivy) |
|---|---|---|
| 0 Spring | fresh light green (`foliage.spring`), every clump | BaseColor + 18 % spring tint |
| 0..1 | spring green -> BaseColor | tint fades |
| 1 Summer | BaseColor (full green), every clump | BaseColor |
| 1..2 (overnight) | crown tops first, clumps turn to the autumn gradient (yellow `autumn_c` -> orange `autumn_a` -> red `autumn_b`, by `LeafHue + (h2 - 0.5) LeafHueVariation + (t - 0.5) 0.3`) | unchanged |
| 2 Autumn | full autumn colour, about 5-22 % of clumps already down (varies per tree) | unchanged |
| 2..3 | what is left browns toward `dead_leaf`; clumps drop by `r` until none is left | darkens |
| 3 Winter | **bare**: every clump clipped, the Wood-slot limbs remain | 45 % toward a dark grey-green |
| 3..4 | buds back: returning clumps are spring green, highest `r` first | spring tint returns |

Also: clump brightness `x (0.85 + 0.3 h2)`; **Wear** browns from 0.2 (`dead_leaf`, 85 % at 0.8) and thins
from 0.3 (85 % of clumps gone at Wear 1, evergreens too: a dead tree); **Snow** (`MPC_ITH_World.Snow`)
whitens up-facing leaves (`ramp(N.z, 0.2, 0.8)`, 90 %). Snow on bare branches comes from the Wood slot's
master: the scanned `M_ITH_Building` settles snow on up-faces; the placeholder one does not.

Instances (`ith_make_materials.FOLIAGE_PRESETS`; the season drives colour, so there are no per-season
presets): `MI_ITH_Foliage` (slot default, deciduous), `MI_ITH_Foliage_Deciduous`, `_Maple` (LeafHue 0.75),
`_Oak` (0.45, narrower spread), `_Birch` (0.05, yellow), and `Evergreen = 1`: `_Conifer`, `_Hedge`, `_Ivy`.
Kit modules name their instance in `materials`; `ith_import_kit.py` makes it the mesh's slot default, so a
tree spawned as a plain static mesh is already right.

Graph check without Unreal: `SeasonalFoliageTests` records the graph through a stub `unreal`, then evaluates
it per clump to assert the table above (bare at 3, evergreen kept, monotonic drop, colours).
`/mnt/project-files/world-art/wld09-tree-seasons.png` shows a maple rendered with the evaluated graph.

## Parameter collection MPC_ITH_World

`Night` (0..1, from `AIHAtmosphere::GetNightAlpha`), `Snow`, `Wet`, `Season` (0 spring .. 3 winter, 0..4 float: the
fraction blends into the next season overnight; read by `M_ITH_Foliage`),
`Upkeep` (town average condition / 100), `EchoActive`. Slice writes it once per frame from the atmosphere
(a request on the Slice card SLC-03).

## Scanned masters (WLD-06)

The placeholder graphs drove every wear mask from world-space noise, which read as "leopard print". The
scanned masters (`../Editor/ith_scanned_masters.py`, tag scalar `Scanned1`) drive the same masks from the
real Megascans surfaces in `../../../Data/World/surfaces.json`: each wear-layer **role** (wall_paint_new,
wall_paint_peel, wood_bare, brick_new, brick_worn, concrete, metal_rust, grime_dirt, rain_streak_mask,
moss_soil, roof_shingle, lawn_kept, soil, asphalt, ...) names its Megascans asset (name + Fab uid, all in
`../LICENSES.md`), the maps it uses and its tile size. Noise is now only layout (which 2 m patch goes
first); the shape of every edge comes from a scan's height, AO or cavity, so peel, grime and moss look
like the photographs they come from.

Built for M_ITH_Building, M_ITH_Roof and M_ITH_Ground; M_ITH_Glass and M_ITH_Sign stay placeholder. All
placeholder parameters are kept (`Wear`, `BaseColor`, `LayerIndex`, `Survivor`, `BuildingHeight`), plus
`UVScale` (texture density multiplier, default 1) and `WorldAligned` (1 = world planar UVs that match
kitgen's box projection, so modules share continuous texture across seams; 0 = mesh UV0, 1 UV = 1 m).
Texture parameters are named `<Role>_<Map>` (e.g. `WallPaintNew_BaseColor`) so an instance can swap a
scan. All samplers use shared wrap (past the 16-sampler limit; M_ITH_Building samples ~46 textures, a
later pass can split layers into static-switch permutations if it costs too much).

```
gate(src, w0, w1, t_new, t_old, k) = saturate((src - lerp(t_new, t_old, ramp(W, w0, w1))) * k)
                                     // src grows past a threshold that slides down as W rises
Layer    = per-LayerIndex weights (siding 0, brick 1, stone 2, stucco 3, paint 4, metal 5)
Painted  = siding/stucco/paint: scan luminance * BaseColor * PaintTintGain (2.2) -- palette stays data
Brick    = lerp(brick_new, brick_worn, gate(1 - brick_worn.Height, .20,.75, 1.1,.35, 4))   // mortar first
Stone    = lerp(concrete, concrete_damaged, gate(1 - concrete_damaged.Height, .40,.90, 1.1,.30, 4))
Fade     = ramp(W, .05,.70) * 0.6 on painted layers, toward decay.bleach_target
Peel     = gate(0.75*(1 - wall_paint_peel.Height) + 0.25*Noise, .35,.85, 1.05,.30, 12)
           // paint lifts where the Flaked Paint scan is low; its normal shows the flake rims (softer gate)
           // reveals wood_bare (desaturated * wood.weathered) on siding/trim, brick_worn under stucco
EdgeWear = gate(0.8*VertexColor.R + 0.2*Cavity + 0.2*(1 - PeelHeight), .05,.55, 1.15,.55, 8)
           // kit chamfers + the scan's exposed high points chip first: lighter base / bare wood
Rust     = gate(0.5*(1 - Cavity) + 0.3*VertexColor.R + 0.4*Noise, .25,.80, 1.1,.25, 6) on metal (LayerIndex 5)
Leaks    = rain_streak_mask (Tileable Leakage, world-aligned, stretched 2x down) * column noise * ramp(W, .2,.9)
Grime    = (ramp(W,.1,.8) * (0.9*(1-hgt)^2 + 1.2*(1 - Cavity)) + 0.9*Leaks) * (0.55 + 0.9*Dirt.Height)
           // hgt = (WorldZ - ActorZ) / BuildingHeight; colour and roughness from the Dirt scan
Moss     = max(ramp(N.z,.6,.9) * gate(0.6*MossySoil.Height + 0.4*(1-Cavity), .35,.85, 1.0,.35, 5),
               gate(0.9*(1-hgt) + 0.25*MossySoil.Height + 0.15*(1-Cavity), .60,1.0, 1.35,.75, 6))
           // up-faces from worn; creeping up the walls from the ground at derelict+
Macro    = lerp(0.86, 1.08, 0.6*Noise(4 m) + 0.4*Dirt luminance at 7x tile)   // breaks tiling
Wet      = MPC Wet: albedo * 0.55 and roughness -> 0.18, more where grimy; Snow: MPC Snow on N.z > 0.5
Standing = the placeholder's break-away (walls 0.80-0.99, Survivor parts never), unchanged
```

Roof: Wood Roof Shingles tinted 60 % toward the palette `BaseColor`; whole shingles darken by
`gate(0.6*Noise + 0.4*(1 - Height), .2,.8, 1.0,.35, 6)`; grime in the shingle cavities; moss stronger
(from `N.z > 0.3`); missing tiles keep the placeholder's opacity-mask rule from ~0.65 with edges set by the
shingle height, ringed by dark rotten wood. Ground: Lawn Grass and Grass Lawn blended by macro noise, dried
toward `ground.grass_dry` (0.08-0.45), Soil patches where its height and noise agree (0.3-0.8), Mossy Soil
at derelict+; `LayerIndex` 1 / 2 switch to Asphalt Road -> Dried Asphalt / Dirty Sidewalk Tiles when those
are in (nothing sets it yet: lots and streets get their own instances later).

Fallbacks: a role with missing textures uses its `fallback` role (trim_paint -> wall_paint_new, brick_new
<-> brick_worn, ...), then constants. A master whose **required** roles are missing (surfaces.json
`masters`) is not built: it stays placeholder and the run says so. Normal maps on world-aligned UVs use
the mesh tangents; on facades whose module U runs opposite to world U the scan's normal X is mirrored
(subtle on these scans; fix with per-face sign if it shows).

### How the PC run works

1. Get the surfaces into the project, either way (both can mix):
   - **Fab plugin:** in the UE editor, Fab window > My Library > each surface in `../LICENSES.md` > Add to
     project. They land under `/Game/Fab/Megascans/...`; the script finds them by name, whatever the
     folder layout, and reads packed `ORDp`/`ARD`/`ORM` textures by channel.
   - **Zips:** download each surface from fab.com (any resolution; 4K is plenty, the importer caps at
     4096) and drop the zips, unopened, into `%USERPROFILE%\Downloads\ItsHistoryMegascans` (or set
     `ITH_MEGASCANS_DIR`). They are imported to `/Game/ItsHistory/World/Textures/Megascans/<Slug>/`.
     Normals are green-flipped (Megascans sources are OpenGL); set `ITH_MEGASCANS_FLIP_GREEN=0` if a
     download was already DirectX.
2. Run the runner's `run_script` step with `Game/Scripts/ith_world_house.py` as before. After the kit and
   the MPC it imports/finds the surfaces, writes `Saved/ITH/megascans_report.json` (found/missing per
   asset, role and master) and builds the scanned masters; masters with missing surfaces stay
   placeholder. `ITH_SCANNED=0` skips all of this; `ITH_REBUILD_MASTERS=1` forces a rebuild. Instances,
   BP_ITH_House_A and the wear proof are unchanged.
3. Run the slice with `-ihwearproof` for the 7 renders (condition 100/88/70/50/30/12/2) and judge them.
   Nothing is ever downloaded by the scripts, and raw scan files are never committed.
