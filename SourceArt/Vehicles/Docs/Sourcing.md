# Vehicles: art sourcing plan

*It's History*, a game by Apoth/TP. Vehicles studio, 2026-12-16.

Roster ids come from `Libs/Vehicles/Private/Config.cpp`. Licences and URLs are in
`../LICENSES.md`; this file only says what we take from where and what we do to it.

Look: "Lived-in Real", a small New England town, modern mixed with 80s and 90s. Vehicles are
**generic**: no real makes, logos, badges, model names, plate text or police insignia. Plate
holders stay blank (or carry our own made-up town text, never a real state's design).

## The short version

Two outside sources, one master material:

1. **City Sample Vehicles** (Epic, free, UE-only) for the modern cars, the town bus and
   driveable-vehicle setup (physics, wheels, door rigs). High quality, made in UE5.
2. **Daniel Zhabotinsky's generic low-poly cars** (Sketchfab, CC BY 4.0) as base meshes for the
   80s and 90s cars. Good era silhouettes at 15k to 26k triangles, but simple textures: they get
   new UVs and our material, so the look comes from us, not from their textures.
3. **Our own Blender blockouts** for what neither covers (90s family cars, minivan, school bus,
   step van, bikes). Simple, generic shapes are safer from trade dress anyway.
4. **One master material, `M_ITH_Vehicle`**, makes all seven wear looks from Poly Haven (CC0) and
   Megascans (Fab) surfaces.

Stylised packs (Kenney Car Kit, Quaternius Lowpoly Cars, both CC0) are allowed only as traffic
proxies before the real meshes arrive.

## Per-roster plan

"De-brand" always means: remove every badge, emblem, script, plate text and grille logo; change
the grille pattern, headlamp and tail-lamp shapes, and at least one body line (C-pillar,
wheel-arch shape, side crease) so the car does not read as one real model. Then a second person
compares it with photos of the real car it is closest to, and records the check in LICENSES.md.

| Roster id | Name | Primary source | Fallback | Work needed (de-brand, kitbash) | Status |
|---|---|---|---|---|---|
| `sedan_80s` | Boxy sedan | Zhabotinsky "Fairheaven LT '80" | "Kiri '86" stretched; or blockout | Name suggests a real full-size US sedan: restyle the front (grille, quad lamps), tail lamps and C-pillar. New UVs | Candidate: licence not read |
| `hatch_80s` | Little hatchback | Zhabotinsky "Kiri '86" (sedan) | Blockout | Cut the boot, model a hatch and a shorter rear overhang; restyle lamps and grille | Licence read (CC BY) |
| `wagon_80s` | Wood-panel wagon | Zhabotinsky "'80s Generic USA Station wagon" | Blockout from `sedan_80s` | Wood panel = a mask in the UVs (material Paint mask, wood from a Megascans wood surface); blank plate; check front against real early-80s wagons | Licence read (CC BY) |
| `pickup_80s` | Square-body pickup | Zhabotinsky "Doutrive '78" | "Lightbody Lifted '85" lowered | Remove roll cage, rebuild bench and dash, new grille; keep square body | Licence read (CC BY) |
| `panel_van_80s` | Panel van | Zhabotinsky "Shvan '92" | Blockout (a box on the `pickup_80s` chassis) | Delete side and rear glass, add plain panels for town business decals of our own | Candidate: licence not read |
| `sedan_90s` | Rounded sedan | Blockout | City Sample sedan softened with 90s lamps | No free generic 90s sedan with a readable licence found. Kitbash from our blockout kit | Blockout |
| `hatch_90s` | Bubble hatchback | Blockout | City Sample hatchback with 90s lamps and bumpers | Same | Blockout |
| `minivan_90s` | Family minivan | Blockout | none found | Single-box shape, sliding door line, roof rack | Blockout |
| `suv_90s` | Boxy two-door 4x4 | Zhabotinsky "Eugene MK6 '65" | Blockout | Shorten wheelbase and cut to two doors, add spare wheel on tailgate, 90s plastic bumpers | Licence read (CC BY) |
| `pickup_90s` | Work pickup | Zhabotinsky "Lightbody Lifted '85" | City Sample pickup aged and given steel wheels, a headache rack and a toolbox | Lower the lift; new grille | Candidate: licence not read |
| `compact_modern` | Compact hatch | City Sample hatchback | Blockout | Check for badges and resemblance at import | Licence read (UE-only) |
| `sedan_modern` | Midsize sedan | City Sample sedan | Blockout | Same | Licence read (UE-only) |
| `crossover_modern` | Crossover | City Sample SUV | Blockout | Same | Licence read (UE-only) |
| `pickup_modern` | Crew-cab pickup | City Sample pickup | Blockout | Same; confirm it is a crew cab, else extend cab | Licence read (UE-only) |
| `ev_modern` | Electric hatch | City Sample hatchback | Blockout | Closed smooth grille panel, light bar front and back, no exhaust, charge-port door | Licence read (UE-only) |
| `delivery_van` | Step van | City Sample delivery van, if it is a step van | Blockout (the shape is a box with a set-back windscreen: easy) | Contents of the City Sample van not confirmed; plain sides for our own fictional company decals | Unverified |
| `box_truck` | Box truck | Zhabotinsky "LCT 3000 '07" cab + our own box | "LCT 3000 '95" (licence not read); City Sample garbage truck chassis | Model the box body and roll-up rear door ourselves | Licence read (CC BY) for the '07 |
| `town_bus` | Town bus | City Sample bus | Blockout | Remove city route signage and any operator logo; our own destination text ("Town Centre") | Licence read (UE-only) |
| `school_bus` | Classic yellow school bus | Blockout (conventional, hood-forward type) | Sketchfab "Schoolbus" (page did not load) | Must not copy a real bus maker's hood or grille. Lettering: our own generic "SCHOOL BUS" (generic road wording, not a brand) and our district name | Blockout |
| `police_cruiser` | Patrol car | Zhabotinsky "Fairheaven LT '80 Cop Cruiser" | City Sample sedan + our light bar | Our own fictional town police livery and crest; no real department's colours, crest or "POLICE" font copied | Candidate: licence not read |
| `bike_road` | Ten-speed | Blockout in Blender | Sketchfab candidates (unread) | Thin tubes, drop bars, down-tube shifters. No frame lettering | Blockout |
| `bike_bmx` | BMX | Blockout | Sketchfab candidates (unread) | 20 inch wheels, pegs, pad on the bar | Blockout |
| `bike_city` | City bike | Blockout | Sketchfab candidates (unread) | Step-through frame, basket, fenders | Blockout |

## Wear material plan: `M_ITH_Vehicle`

One master material for every car, van, truck, bus and bike body. One parent, few material
instances (body, glass, interior, tyre, chrome), and **per-instance custom data** so one mesh
draws every colour and every wear stage without new instances:

| Custom data | Meaning | Range |
|---|---|---|
| 0 | Wear (World's rule: every instanced master reads wear from slot 0, `W = saturate(Wear + PerInstanceCustomData[0])`) | 0..1 (Wear 0..100 / 100) |
| 1, 2, 3 | Paint RGB (from `Config` paints, e.g. `harvest_tan`, `school_yellow`; converted sRGB -> linear on the CPU) | 0..1 linear |
| 4 | Dirt | 0..1 (sim `dirt`, wear plus a per-car hash) |
| 5 | Headlights on | 0 or 1 |
| 6 | Braking (tail lamps bright) | 0 or 1 |
| 7 | On blocks | 0 or 1 |

World art's rules (16 Dec): `M_ITH_Vehicle` is ours, in `Game/Content/ItsHistory/Vehicles/`.
Read `MPC_ITH_World` (`/Game/ItsHistory/World/Materials/MPC_ITH_World`: Wet, Snow, Night, Season,
Upkeep); Wet and Snow darken and whiten paint as the building masters do. Echo amber `#E8A33D` is
for past-life objects only, never a paint. Meshes: cm, UE axes, pivot on the ground at the centre,
nose +X, Nanite on, material slots named so body paint, trim, glass, tyre and metal are told apart.
Megascans (rust, dirt, leakage): reference World's textures in place at
`/Game/ItsHistory/World/Textures/Megascans/<Slug>/T_ITH_<Slug>_<Map>`, never copy or move them.

**Built (VEH-04, untested in UE until the PC runner logs a pass).** `Game/Scripts/ith_veh_materials.py`
runs `SourceArt/Vehicles/Editor/ith_veh_materials.py`, which builds `M_ITH_Vehicle` (opaque, used with
instanced static meshes and Nanite) and `MI_ITH_Vehicle_Body`, `_Trim`, `_Glass`, `_Tyre`, `_Lights` in
`/Game/ItsHistory/Vehicles/Materials`, and prints `ITH_VEH_MATERIALS=<count>`. One master, a scalar
`Part` (0 Body, 1 Trim, 2 Glass, 3 Tyre, 4 Lights; World's `LayerIndex` blend, no static switch).
Body paint is custom data [1..3] (`BodyColor` only when there is none); Wear fades it toward a bleached
grey (sun side first), adds stone chips, raises roughness and goes dull grey at derelict; rust (RustyCorrugatedMetal)
grows from the sills and arches, chrome first. Dirt [4] and wear lay Dirt grime from the ground up
(height above the mesh pivot: `ObjectPositionWS`) and TileableLeakage streaks. Glass films over with
wear and dirt; tyres grey; lamp lenses cloud. Lights: rear lamps red from [5] (dim) and [6] (bright),
lamps facing +X white from [5]. `MPC_ITH_World` Wet darkens and lowers roughness, Snow whitens up-faces.
Textures are sampled on UV0 (moving cars must not use world-aligned UVs) and found read-only with World's
resolver; a missing scan falls back to UV-space noise. [7] (on blocks) is not read: it needs a mesh swap.
`UIHVehiclesSubsystem::BuildMeshes` puts the instances on each HISM by slot name (see `Docs/Studios/vehicles.md`).

Stage edges are the building ones (`Data/World/wear_stages.json`, `Libs/Vehicles` `wearStage()`):
new < 0.05 <= kept < 0.20 <= worn < 0.40 <= shabby < 0.60 <= derelict < 0.80 <= ruin < 0.95 <=
gone. The material blends smoothly; the stage names are for art review.

| Stage | Wear | Look on a vehicle | Material layers |
|---|---|---|---|
| new | 0 to 0.05 | Showroom gloss, clean glass, dark new tyres | Clearcoat on, roughness low |
| kept | 0.05 to 0.20 | Light road film on sills, a little brake dust | Dirt mask (bottom-up gradient + AO) at low strength |
| worn | 0.20 to 0.40 | Faded clearcoat, sun-bleached roof and bonnet, stone chips on the nose | Bleach toward a lighter, less saturated paint on up-facing normals; chip mask on front faces |
| shabby | 0.40 to 0.60 | Rust bubbles on wheel arches and sills, a dented panel, one mismatched panel colour, cracked lens | Rust layer (Poly Haven Rusty Metal 03) through a cavity and edge mask; vertex-offset dent mask; hashed "odd panel" paint |
| derelict | 0.60 to 0.80 | Heavy rust, flat tyre, broken window, moss in seals, dull grey paint | Rust Coarse 01; tyre mesh swap or morph target for the flat; glass mask; Megascans Mossy Soil in crevices |
| ruin | 0.80 to 0.95 | On blocks (custom data 7), wheels gone, panels rusted through, weeds through the bay | Opacity-masked holes in rust areas; wheel components hidden; blocks mesh shown |
| gone | 0.95 and up | Vehicle not spawned (scrapped) | n/a |

Rules: the effects are driven only by Wear and Dirt, never by a random number in the shader, so the
same saved car looks the same every load. Masks that must differ per car (which panel is dented,
which tyre is flat) use a hash of the vehicle id passed in custom data later if needed (ask the
Vehicles lib owner before adding a slot). Headlights and braking drive emissive on the lamp UV
island only.

Mesh requirements for any source mesh to work with this material: one body UV set without overlap
(for masks), a second tiling UV set (for rust and dirt detail), lamp and glass as separate
material slots, wheels as separate components, and a flat-tyre morph or alternate mesh.

Wear surfaces (all in `../LICENSES.md`): Poly Haven Rusty Metal 03 and Rust Coarse 01 (CC0);
World's already-claimed Megascans Rusty Corrugated Metal, Rust Debris, Dirt and Leakage decals;
candidate Megascans Rusted Metal Plate, Rusty Metal Sheet, Rusty Metal Panel; candidate tyre scans
(Old Tire 8K, Worn & Used Truck Tire) once their licence is read and the sidewall has no brand.

## Blockout plan (no good free source)

For `sedan_90s`, `hatch_90s`, `minivan_90s`, `school_bus`, `delivery_van` (if City Sample's van
is wrong), `box_truck` body, and the three bikes. Done later in Blender, by us:

- A small kit: 3 wheel sizes (car, light truck, bus) and 3 bike wheels, a shared lamp set per era
  (80s rectangular, 90s rounded, modern thin), bumpers per era, mirrors, blank plate holder.
- Bodies built from a box per volume (bonnet, cabin, boot), bevelled and subdivided to the era:
  80s hard creases, 90s soft radii, modern wedges. Match `lenM`, `widthM`, `heightM` from
  Config.cpp.
- UVs and slots as in "Mesh requirements" above, so the master material works at once.
- Bikes: tube frames from curves, one shared drivetrain, no frame lettering.
- Export FBX to `SourceArt/Vehicles/` (via Git LFS), import to `/Game/ItsHistory/Vehicles/`.

## Download steps

Nothing is paid. Nothing is downloaded in this container; all downloads are on Tony's PC.

1. Vehicles lead lists a **batch** (a few rows from LICENSES.md) with their URLs and asks Tony.
   **No download without Tony's OK for that batch.**
2. Tony (or a session he has approved) downloads in **his Brave browser on his PC**:
   - Fab: open the listing, "Add to library" on Tony's Epic account (free only; if a price shows,
     stop). Add to the project from the Epic launcher or Fab plugin.
   - Sketchfab: "Download 3D Model", pick FBX or glTF. Save the page's licence text and author
     with the file (a `.txt` beside it).
   - Poly Haven: download 4K, then 8K only if needed.
3. Before import: re-read the licence on the page at download time, then update the LICENSES.md
   row (move it from "Candidates" to "Approved", add the date and who checked).
4. Raw files stay on Tony's PC (or Git LFS for CC0 / CC BY files); Fab and Epic content is never
   committed raw and never redistributed.
5. De-brand pass and resemblance check before any vehicle appears in a shipped build.
