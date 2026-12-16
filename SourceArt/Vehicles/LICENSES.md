# Vehicles studio: outside assets and their licences

*It's History*, a game by Apoth/TP.

Rule (Docs/STUDIOS.md "Binary assets", Tony 2026-12-16): any source is allowed if it is **free** and
we may **sell the game with it inside**. No NC (non-commercial), SA (share-alike), ND
(no-derivatives), GPL or "editorial use only" licences, and nothing paid without Tony's OK.
Vehicles extra rule: **no real makes, model names, logos, badges, licence plates or police
insignia**, and no mesh that copies a real car's design closely enough to be trade dress. A
licence that allows the file does not make a copied design safe: every mesh gets a de-brand pass
(Docs/Sourcing.md) before it ships. Record every outside asset here **before** it lands in the repo
or the Unreal project.

Status (2026-12-16): **nothing downloaded or imported yet.** Licences below were read on the
asset's own page on 2026-12-16 unless the row says otherwise. Downloads happen on Tony's PC, in his
Brave browser, one batch at a time with his OK (see Docs/Sourcing.md, "Download steps").

## Approved to ship (licence read and fine)

| Asset | Used for (roster ids) | Source URL | Author | Licence | Commercial game OK | Credit / notes | Checked |
|---|---|---|---|---|---|---|---|
| City Sample Vehicles (13 driveable vehicles: sedan, coupe, SUV, hatchback, sports car, pickup, semi, garbage truck, taxi, bus, delivery van) | `compact_modern`, `sedan_modern`, `crossover_modern`, `pickup_modern`, `ev_modern` (kitbash), `town_bus`, maybe `delivery_van`; chassis/physics reference for all | https://www.fab.com/listings/2909157b-ddfa-4cef-a925-69dc2467021f | Epic Games | "UE-Only Content - Licensed for Use Only with Unreal Engine-based Products" (listing text; Unreal Engine EULA) | Yes, inside our Unreal game only; never sold or shared as files (forum answer: https://forums.unrealengine.com/t/can-i-use-the-vehicles-in-city-sample-vehicles-in-my-own-game/1528806) | Free. Listing says "Allows usage with AI: Yes". **Design check pending**: Epic names no real makes, but nobody has yet looked at each body for badges, plate text or a real car's silhouette; do it at import and record it here | 2026-12-16 |
| '80s Generic USA Station wagon - Low poly model ("Fairheaven SW", formerly "Pioneer SW80") | `wagon_80s` | https://sketchfab.com/3d-models/80s-generic-usa-station-wagon-low-poly-model-aa0becb6e854422596cac6b21bf79787 | Daniel Zhabotinsky | CC BY 4.0 (Sketchfab licence field) | Yes, with credit | 19.5k tris. Author: generic early-80s US mid-size wagon. Credit: "'80s Generic USA Station wagon" by Daniel Zhabotinsky, CC BY 4.0, modified | 2026-12-16 |
| Kiri '86 - Low poly model | `hatch_80s` (rebuild tail as a hatch), fallback `sedan_80s` | https://sketchfab.com/3d-models/kiri-86-low-poly-model-5c17c582ef9549798f694b660feea42a | Daniel Zhabotinsky | CC BY 4.0 | Yes, with credit | 20.3k tris, textured interior. Author: "typical compact Japanese sedan from the 80s". Trade-dress risk: medium (looks like a real 80s compact; restyle grille, lamps, C-pillar) | 2026-12-16 |
| Doutrive '78 - Low poly model | `pickup_80s` | https://sketchfab.com/3d-models/doutrive-78-low-poly-model-30700a84311c4bea9ef722f0773ce92a | Daniel Zhabotinsky | CC BY 4.0 | Yes, with credit | 24.6k tris. 70s US light pickup with stripped interior and roll cage: remove cage, rebuild bench seat and dash | 2026-12-16 |
| Eugene MK6 '65 - Low poly model | `suv_90s` (shorten to two doors) | https://sketchfab.com/3d-models/eugene-mk6-65-low-poly-model-22732575b0644cc9b65cf21857288189 | Daniel Zhabotinsky | CC BY 4.0 | Yes, with credit | 26.2k tris. "Classic SUV with extended wheelbase". Era is early; it is a base mesh only | 2026-12-16 |
| LCT 3000 '07 - Low poly model | `box_truck` (cab and chassis; box body is ours) | https://sketchfab.com/3d-models/lct-3000-07-low-poly-model-3be03b6a43aa41898c9ca806b8787052 | Daniel Zhabotinsky | CC BY 4.0 | Yes, with credit | 15.8k tris. "Generic Japanese-made small-cabin truck". The '95 version on the author's profile fits the era better (licence not read yet, see candidates) | 2026-12-16 |
| Rusty Metal 03 (texture) | rust layer, shabby to ruin | https://polyhaven.com/a/rusty_metal_03 | Amal Kumar | CC0 | Yes | Yellow paint over heavy rust, flaking: good paint-to-rust transition reference and mask | 2026-12-16 |
| Rust Coarse 01 (texture) | full-rust layer, derelict and ruin | https://polyhaven.com/a/rust_coarse_01 | Dimitrios Savva, Rico Cilliers | CC0 | Yes | Up to 16K | 2026-12-16 |
| Megascans already claimed by World (shared, not re-claimed): Rusty Corrugated Metal, Rust Debris (decal), Dirt, Leakage / Tileable Leakage (decals) | rust, grime, rain-streak masks | see SourceArt/World/LICENSES.md for each Fab URL | Quixel / Epic | Fab Standard Licence (free) | Yes, inside the built game only | Read from Tony's Fab library; never commit raw files | 2026-12-16 (World's check) |

Licence fine but **not for the final look** (stylised low poly). Allowed as blockout proxies or
silhouette references only; never as shipped vehicles:

| Asset | Source URL | Author | Licence | Notes |
|---|---|---|---|---|
| Car Kit (45 files, v3.0) | https://kenney.nl/assets/car-kit | Kenney | CC0 (asset page) | Toy-like style. Proxy for traffic tests before real meshes exist |
| Lowpoly Cars ("Realistic Car Pack - Nov 2018") | https://quaternius.itch.io/lowpoly-cars | Quaternius | CC0 (page links CC0 1.0) | Free tier only; the Patreon Cop SUV is not approved (licence not stated) |

## Candidates, not yet downloaded (licence or contents not yet read)

| Asset | Would cover | Source URL | Author | What is unverified |
|---|---|---|---|---|
| Fairheaven LT '80 and Fairheaven LT '80 Cop Cruiser | `sedan_80s`, `police_cruiser` | author profile https://sketchfab.com/DanielZhabotinsky (model page URL not found yet) | Daniel Zhabotinsky | Licence and triangle count not read (his other cars are CC BY 4.0, but each page must be checked). Name hints at a real full-size US sedan: high trade-dress risk, restyle front and rear |
| Shvan '92 (and Shvan '92 Ambulance) | `panel_van_80s` (full-size van; delete side glass) | author profile, as above | Daniel Zhabotinsky | Licence, body type and tri count not read |
| Lightbody Lifted '85 | `pickup_90s` or second `pickup_80s` | author profile, as above | Daniel Zhabotinsky | Licence and body type not read. Lifted stance must be lowered |
| LCT 3000 '95, Negotiator '80, Riverside '88, Tiara GT '83 | `box_truck` ('95), extra 80s sedans/coupes for variety | author profile, as above | Daniel Zhabotinsky | Licence and body types not read |
| Schoolbus | `school_bus` | https://sketchfab.com/3d-models/schoolbus-abda632d240a4fe7bdff22bbe621a4a0 | unverified | Page did not load: author, licence, quality all unread |
| Bicycle candidates on Sketchfab | `bike_road`, `bike_bmx`, `bike_city` | https://sketchfab.com/3d-models/bicycle-6c326d37745641ecb1a73e8cecbc3ec1, https://sketchfab.com/3d-models/bicycle-170340bff97144d498cd9bdb71ea1df7, https://sketchfab.com/3d-models/gray-bmx-bike-with-brown-leather-seat-animated-84c45a42d23743a9a05ca6140cee41e4 | unverified | Pages did not load: nothing read. Plan is to model bikes ourselves (Docs/Sourcing.md) |
| Megascans Rusted Metal Plate | rust layer | https://fab.com/listings/f9a8d857-7461-474e-9643-0e218bcc175d | Quixel | Megascans are Fab Standard Licence (World's check), but this listing's licence field did not show in our read: confirm at claim time |
| Megascans Rusty Metal Sheet | rust layer | https://www.fab.com/listings/54c7decd-5aac-491c-ad3f-cdfde8d4b1c8 | Quixel | As above |
| Megascans Rusty Metal Panel (decal) | rust patches on panels | https://www.fab.com/listings/bd95e23b-76ec-49e6-bf43-20f177654dc9 | Quixel | Listing shows Free; licence field shows "-": confirm at claim time |
| Old Tire, 8K PBR (scan, 90k-tri low mesh) | flat-tyre and worn-tyre look, junkyard prop | https://www.fab.com/listings/1782d6c4-d30d-4cb0-9e8e-0dd70f1f6438 | unverified | Seller, price and licence not shown in our read. Check tyre wall for brand lettering |
| Worn & Used Truck Tire (photogrammetry, 5.3k-tri retopo) | truck and bus tyres, prop | https://www.fab.com/listings/85d6fff4-652f-4154-b953-90f507f53d81 | CootooZ | Price and licence not shown in our read. Check tyre wall for brand lettering |
| Unreal Engine VehicleTemplate (SportsCar, OffroadCar) and ChaosVehicles plugin content | physics setup, wheel blueprints only (not art) | ships with Unreal Engine 5 | Epic Games | UE EULA, Epic content; same rule as World's "Unreal Engine sample content". Not a roster fit as art |

## Rejected (and why)

| Asset | Source URL | Why |
|---|---|---|
| Commercial Vehicles (Driveable): Cargo Van, Passenger Van, Pickup 2 | https://www.fab.com/listings/2ef52723-be60-41b0-959b-47a96dc21ae4 | No price or licence shown on the listing; most likely paid. Revisit only if it is free and the licence reads Fab Standard |
| Brown sedan, free raw scan | https://sketchfab.com/3d-models/brown-sedan-free-raw-scan-7356fa53585a4ec286311f4ba95ab68b | CC BY 4.0, but it is a 3D scan of a real 1970s car (its exact design = trade dress), 2.5M raw tris, and carries a NoAI notice. Not usable as a generic car |
| Low Poly Car - Chevrolet C10 Pickup 1963 | https://sketchfab.com/3d-models/low-poly-car-chevrolet-c10-pickup-1963-679354c151984747bb74310ec5af8995 | Real make and model in the title |
| School bus "bluebird tc2000 inspired" | https://www.cgtrader.com/3d-models/vehicle/bus/school-bus-bluebird-tc2000-inspired | Real make and model; also a paid store |
| Santa Cruz V10 downhill mountain bicycle | https://sketchfab.com/3d-models/santa-cruz-v10-downhill-mountain-bicycle-65e16e9785de4a019e35f599e47c9ee6 | Real brand |
| "90s Generic Sedan", "American 90s Generic Sedan", "90s Generic School Bus" (RenderHub / CGTrader) | https://www.renderhub.com/veaceslav-condraciuc/90s-generic-sedan | Paid stores; nothing paid without Tony's OK |
| Quaternius Patreon "Cop SUV" | https://quaternius.itch.io/lowpoly-cars | Paid tier, licence not stated |
| Any model titled with a real make (Ford, Chevrolet, Toyota, VW, Nissan, ...) on any site | | Brand rule, whatever its licence |

## Credits text (for the credits screen, once the rows above are imported)

- Vehicle base meshes by Daniel Zhabotinsky (https://sketchfab.com/DanielZhabotinsky), CC BY 4.0, modified by Apoth/TP.
- Textures from Poly Haven (CC0) and Quixel Megascans (Fab).
