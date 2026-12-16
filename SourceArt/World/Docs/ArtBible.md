# It's History: world art bible

*A game by Apoth/TP.* World art studio, cards WLD-02 to WLD-05. Status: **draft for Tony's review**.
Data that tools and the engine read lives in `../../../Data/World/`; this page explains it. Where this page and a
JSON file disagree, the JSON wins and this page is the bug.

## 1. The bar

Tony (16 Dec): *maximum quality and immersion, a world you lose yourself in, dense environmental and
level detail, in whatever style we settle on.* Photoreal is not required. Very beautiful, easy and fun
to look at.

The world has one job the player feels every life: **show that time passed, and that what you did
stayed.** Every art rule below serves that: a house you painted, a tree you planted, a headstone you
paid for must be recognisable 40 years later, weathered or cared for.

## 2. Style: "Lived-in Real" (chosen by Tony, 16 Dec 2026)

Physically lit, physically shaded Unreal 5 (Lumen, Nanite, Virtual Shadow Maps) built from real scanned
surfaces, then **art-directed one notch warmer and tidier than life**:

| | Lived-in Real (chosen) | Model Town (was A) | Straight photoreal |
|---|---|---|---|
| Immersion at street level | High: real surfaces, real light | Low: it reads as a tabletop | Highest |
| Readability (who lives where, what changed) | High: curated palette, clean silhouettes | Highest | Low: visual noise hides the story |
| Uses the free asset base (Megascans, Poly Haven, ambientCG) | Yes, directly | No: scans look wrong on toy shapes, everything is custom | Yes |
| Hides a small team's seams | Good: grade and palette unify kits | Best | Worst: every seam and repeat shows |
| Ages well / original | Good: our palette, grades and wear story are the signature | Good | Weak: looks like every UE5 demo |

So: real materials and light for immersion, our own palette and grades for identity, and the story of
wear for meaning. The Model Town look survives as an **optional tilt-shift camera mode** (off by
default, `UIHEraLook::TiltShiftFStop`) for the town overview and the time-skip shot.

### What makes it ours (originality guardrails)

- **The palette of a lived-in American-ish small town that never quite left 1989**: painted clapboard in
  sage, powder blue, butter and salmon; red brick main street; chrome diner; neon only on commerce.
  Exact colours: `../../../Data/World/art_tokens.json`.
- **Wear as storytelling**: every building has a visible history (repainted trim over old colour,
  patched roof, a newer door). See section 6.
- **Per-life grade** (section 8), not a fixed filter.
- **Echo amber** is the only UI colour allowed in the world, and only on past-life objects the player can
  sense.
- No resemblance to any existing game's town, buildings, signage, characters or UI. No real brands,
  logos or shop names; shop names come from narrative data. No copied layouts from reference photos.

## 3. Shape language

- **Big, simple massing; rich surface.** Silhouettes read from the default camera (third-person, 6-12 m
  boom): gable, hip, flat-with-parapet, steeple. Detail lives in surfaces and dressing, not in noisy
  outlines.
- **Edges are softened, never knife-sharp**: 4 cm chamfer on every exposed edge (8 cm on roofs and
  trim). It catches light and sells material thickness at any distance.
- **Slightly generous proportions**: porches a bit deeper, windows a bit taller, eaves a bit wider
  than real. Spaces must fit a third-person camera and characters walking two abreast.
- **Era blend**: modern town with 80s-90s things kept alive: CRT-era video rental with neon, boxy cars
  next to new ones, payphone still standing, wood-panel station wagon, satellite dish on one roof and solar
  panels on the next. No advancing calendar: the town's age shows through wear and renovation, not
  through technology eras.
- **Hierarchy of detail**: hero buildings (player's home, diner, school, town hall, cemetery) get
  unique pieces; ordinary houses come from the kit with seeded variation.

## 4. Palette

Source of truth: `../../../Data/World/art_tokens.json`. Rules:

- **Sidings are mid-value pastels** (sage, powder, butter, salmon, mint, lilac, clay, cream). No pure
  white walls, no saturated primaries on walls. Trim is off-white or a dark accent (forest, navy,
  oxblood).
- **Accents (neon, awning red, diner teal) only on commerce**, and never more than one dominant accent
  per facade.
- **Greens are warm** (grass `#86B25C`) and go dry (`grass_dry`) with neglect, not just with season.
- **Wear has its own palette** (`decay`): grime, soot, rust, water stain, and *bleach_target*, the
  sun-faded colour every paint drifts toward.
- **UI colours stay out of the world** except Echo amber on past-life objects (rim light, player-only).
- Value structure at noon: roofs darkest, walls mid, trim and sidewalks light. At night: windows and
  neon are the brightest things; the sky is never pure black.

## 5. Materials

Full spec: [Materials.md](Materials.md). In short: four masters (`M_ITH_Building`, `M_ITH_Roof`,
`M_ITH_Glass`, `M_ITH_Ground`, plus `M_ITH_Sign`), real scanned texture sets (CC0 or
Unreal-licensed, logged in `../LICENSES.md`), and **one scalar `Wear` (0..1) driving everything**,
written by the engine into every material of a building actor.

## 6. Wear: seven stages, one number

The sim keeps `condition` 0..100 per building. Art uses **Wear = 100 - condition** (materials receive
Wear/100). Stages and their looks: `../../../Data/World/wear_stages.json`.

| Wear | Stage | Reads as |
|---|---|---|
| 0-5 | new | fresh paint, crisp edges, clean glass, new asphalt |
| 5-20 | kept | loved: flowerpots, doormat, light edge wear, mown lawn |
| 20-40 | worn | sun-faded paint, mottled roof, stained gutters, weeds in cracks |
| 40-60 | shabby | peeling paint, sagging gutter, taped pane, overgrown hedge, car on blocks |
| 60-80 | derelict | boarded windows, missing shingles, ivy, faded graffiti, tall grass |
| 80-95 | ruin | roof caved, upper walls gone, saplings inside, rubble skirt |
| 95-100 | empty lot | slab, wild meadow, and one **survivor object** |

Continuous effects (paint fade, grime, moss, rust, crack decals) come from the material and PCG, so wear
animates smoothly through a time skip. Discrete swaps (boards, caved roof, empty lot) happen only when the
sim stage changes (`OnBuildingViewChanged`).

**Survivor objects** (front steps, chimney, mailbox post, lot tree, gate posts) are the visual thread
between lives: each lot keeps the same one, seeded by building id, until the lot is rebuilt.

**Renovation** is visible too: when a lot's condition jumps up, it shows new paint in a *different*
colour from the same palette group, with the old colour still visible on one weathered piece (a fence, a
shed). The town remembers.

## 7. Lighting

Lumen GI + reflections, Nanite, Virtual Shadow Maps, sky atmosphere, volumetric clouds, height fog.
Presets per time of day and season: `../../../Data/World/lighting_presets.json`.

- **Golden hour is the hero hour** (title screen, key art, rebirth). Noon is the readable gameplay
  default.
- **Night is alive, not dark**: sodium pools on asphalt, warm windows only in occupied homes (the sim
  decides), neon on main street, moon-blue roofs. A dead town is visibly dark at night.
- **Seasons** change foliage, ground, fog and wetness; winter puts snow on upward faces with a material
  layer, not separate meshes.
- Exposure is locked per preset (no auto-exposure pumping when entering interiors; interiors get their
  own preset).

## 8. Colour grades per life

The era never advances, so **grades are not calendar years**. Each life gets a grade chosen by **how many
years passed since your last life**, softened by town upkeep (`../../../Data/World/grades.json`):

| Gap | Grade | Mood |
|---|---|---|
| first life, 2-14 years | Clear Day | clean cool daylight, honest colour |
| 15-40 | Sunprint | warm saturated slide film, cream highlights |
| 41-60 | Tape Glow | soft magenta-teal bloom, lifted blacks, neon reads hot |
| 61-80 | Goldleaf | amber, muted greens, nostalgic |
| inspecting a past-life object | Echo | world desaturated, Echo-amber objects in full colour |

A run-down town pulls saturation down by up to 25%. The time skip blends through Echo. LUTs are
generated (`../Tools/lutgen.py`, 256x16 UE strips) and plug into `FIHGrade.Lut`; temperature is baked
into the LUT, so `FIHGrade.WhiteTemp` stays 6500 (see grades.json `_doc`). Vignette and grain come from
the `PP_ITH_<id>.json` sidecars. Leave `Tint` white, `Bloom` at its default and `LutIntensity` 1.

Engine gap: `UIHEraLook` picks grades by sim year only. Per-life selection by gap and the upkeep desaturation need a small Slice change (requested); until then Slice can add the chosen grade as an `EraKey` at the new life's start year.

## 9. Camera and composition

- Default: third-person, 6-12 m boom, 35-50 mm equivalent, slight high angle so yards and porches read.
- Town overview / time skip: high orbit, optional tilt-shift (Model Town mode).
- Depth of field only in cinematics and photo mode. Never on the default gameplay camera.

## 10. Detail density (what "lose yourself" means in numbers)

Per 10 m of street frontage at the default camera, a **kept** lot shows at least:
- 3 kinds of ground cover (lawn, bed, path) and 1 tree or large shrub,
- 2 lived-in props from household data (bike, hose, toy, grill, wind chime, newspaper on the step),
- 1 piece of history (repainted trim, patched roof, older fence, initials carved in a post),
- 1 animated thing (laundry, flag, wind in leaves, sprinkler, cat).

Lower-wear lots trade lived-in props for decay dressing (`../../../Data/World/decay_rules.json`), so density never
drops; only its meaning changes. Main street adds signage, awnings, window displays and parked cars.

## 11. Budgets (PC, RTX 3070-class at 1440p, 60 fps target)

- Nanite for all opaque kit and props; masked foliage as Nanite where supported, else HISM with LODs.
- Texture sets 2K for kit (4K for hero surfaces), shared trim sheets; virtual textures for ground.
- One street block (12-16 lots) under 4 GB VRAM total with streaming; World Partition cells 128 m.
- Translucency only on glass that the camera can get close to; distant glass is opaque with a
  reflection cubemap blend (see Materials.md).

## 12. Asset sources

Anything free that we may ship in a sold game (decision WLD-01, Tony 16 Dec): Quixel Megascans and other
Fab content under the Unreal-engine licence terms, Poly Haven (CC0), ambientCG (CC0). No NC, SA or GPL.
Every asset goes in `../LICENSES.md` with its source URL and licence **before** it is committed. Paid assets
need Tony.

## 13. Pipeline

`../../../Data/World/*.json` (contract) -> `../Tools/` (placeholder meshes, LUTs, tests) -> `../Editor/` (UE Python import
and setup) -> `Game/Content/ItsHistory/World/` (assets, our sub-level of Wren Street) -> Slice's
`AIHBuildingActor` subclasses registered in `UIHBuildingKit`. Kit details: [BuildingKit.md](BuildingKit.md).
Decay: [DecayDressing.md](DecayDressing.md). Look-dev preview: `../Preview/index.html`.
