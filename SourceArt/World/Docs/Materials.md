# Master materials and Wear (WLD-03)

*A game by Apoth/TP.* Masters live at `/Game/ItsHistory/World/Materials/Masters/`. Instances are made by
`../Editor/ith_make_materials.py` from `../../../Data/World/art_tokens.json`. Graphs are given as text so they can be
reviewed and rebuilt by hand in the editor.

## The one parameter

`Wear` (scalar, **0..1**, 0 new .. 1 ruin) = (100 - sim condition) / 100. At runtime
`AIHBuildingActor::ApplyWear` writes it into a dynamic instance of every material on the actor; in the
editor `ith_set_wear.py <condition>` does the same. Every master reads it; nothing else drives decay.

Stage edges in 0..1: new 0.05, kept 0.20, worn 0.40, shabby 0.60, derelict 0.80, ruin 0.95.

Derived masks, computed once in `MF_ITH_WearMasks` and shared by every master:

```
W        = saturate(Wear)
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

## Parameter collection MPC_ITH_World

`Night` (0..1, from `AIHAtmosphere::GetNightAlpha`), `Snow`, `Wet`, `Season` (0 spring .. 3 winter),
`Upkeep` (town average condition / 100), `EchoActive`. Slice writes it once per frame from the atmosphere
(a request on the Slice card SLC-03).
