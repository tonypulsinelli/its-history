# Interiors bible (INT)

*It's History*, a game by **Apoth/TP**. Look: **Lived-in Real** (scanned surfaces, real light,
our warm palette, per-life grades). Everyone wears conventional dress; nothing intimate is ever
shown (a bed is a bed, made or unmade).

## What a room has to do

A room is the most personal thing a life leaves behind. In *It's History* you can walk back into
a house you lived in forty years ago, as someone else, and the room has to remember you without
saying so. So every interior is built from three layers:

1. **The bones** (hand-dressed slots, `Data/Interiors/slots.csv`). Each piece of furniture has a
   place an interior designer chose: the sofa faces the fire, the sink sits under the window. The
   *place* never changes; *which* sofa stands there depends on who lives here (a floral sofa with
   antimacassars for the widow, brown corduroy for the young family, leather if they're well off).
2. **The story** (`clutter.csv`, `records.csv`). Small things that say who lives here now: toys,
   a school bag, sympathy cards the spring someone died, pill bottles, a half-done crossword, the
   reporter's notebook, muddy mill boots by the back door. Readable records from the sim (a diary,
   a bundle of letters, a sealed letter never sent, the deed) are placed where a person would keep
   them, tucked away while someone lives there, turned out once the house is left.
3. **The years** (`looks.csv`, `params.csv`, Wear columns in `props.csv`). Dust, fading, scuffs,
   damp and peeling paper come from the building's Wear. In an empty house the heirs carry off
   what's worth taking, cover the rest with dust sheets, and things slowly fall over.

And one thread through all of it: **Echo**. If one of the player's past lives lived here, someone
kept something of theirs: a photo on the mantel, a portrait, a tin of keepsakes hidden in the back
room. Echo objects carry the Echo amber glint (`#E8A33D`), the only UI colour allowed in the world.

## The three looks (INT-01)

World art's seven building stages map onto three interior looks (Wear = 100 - sim condition):

| Look | Stages (Wear) | What you see |
|---|---|---|
| **Kept** | new, kept (0-20) | Cared for. Colours rich, floors waxed, lamps all work, curtains open, fresh flowers if anyone here is that sort. Clutter is *current*: today's paper, a mug still warm, toys mid-game. |
| **Worn** | worn, shabby (20-60) | Tired. Wallpaper sun-faded on the window side, rug worn through at the door, scuffs at hand height, a bulb or two gone (Lights 0.78 at Wear 46), cobwebs in the high corners, a damp stain under the bathroom. Still lived in, still loved. |
| **Derelict** | derelict, ruin (60-95) | Left. Dust thick on every top (dust settles on up-facing faces), lights dead, curtains rotten, leaves and broken glass blown in, mail piled under the door, sheets over the sofa and bed, chairs gone, a bookcase face-down. A ruin has lost its upper floor; an empty lot has no interior. |

Material parameters by Wear (`params.csv`, set as scalars on interior materials):
`Dust`, `Fade`, `Grime`, `Scuff`, `Peel`, `Damp`, `Lights` (share of lamps still working; 0 in an
empty house).

## The proof house: one house over three lives

`Libs/Interiors/Tools/Proof.h` dresses World art's House A for three households, so the three
looks also read as one story:

- **Kept (Wear 12):** a young married couple (she works at the Diner and reads; he's at the Lumber
  Mill), their nine-year-old (that's you) and a baby. Playpen where the coffee table was, high chair,
  crib in the back room, bunk bed, planets poster, mill boots by the back door, a diner apron on the
  kitchen hook, ten toys on the floors.
- **Worn (Wear 46):** forty years on, the mother at 74, widowed this spring. Sympathy cards on the
  mantel, the same vase of flowers dead, crossword, knitting, pill bottles on the kitchen counter,
  her diary on the nightstand. The back room is her study now. She kept a photo of the child you were on the mantel,
  and a tin of your keepsakes is still in the back room (Echo).
- **Derelict (Wear 71):** years after her death. Nobody lives here. Her furniture is still hers (the
  floral sofa, under a sheet), 16 pieces carried off, 5 knocked over, cobwebs, damp, peel, glass,
  leaves. Her diary and a letter she never sent lie on the desk in the front bedroom (your old
  room), the deed on her study desk. Your photo is still on the mantel.

Plan of all six floors: [house_a_looks.svg](house_a_looks.svg) (regenerate with
`SourceArt/Interiors/Tools/plan_svg.py`).

## Rules the dresser keeps

- **Deterministic.** Every choice is seeded from `hash(building id, generation, rule, slot)`, never
  from time or a frame. The same house with the same family always dresses the same way; a house
  rebuilt (new generation) dresses fresh. GCC and Clang print the same `Interior hash`; MSVC is
  checked on Tony's PC through Slice's build.
- **The player's things win.** A piece the player placed in build mode (`House::blocked`, from
  `Libs/Build` plans) empties the slot under it. Buyable props name their Build catalog id, so a
  bought sofa and a dressed sofa are the same mesh.
- **An empty house keeps its last owner's things** (`House::lastTags`), not a stranger's.
- **Raised things follow their support.** A lamp whose side table was carried off or knocked over
  is on the floor.
- **Fallen furniture lands inside the room**, or stays standing (it's leaning on the wall).
- **Floor clutter keeps off stairs, door swings and walk lines** (`keepout.csv`).
- **Echo things are one of a kind** (`house_max` 1).

## How it reaches the game

- INT-01 (this card): data, dresser, tests, the proof JSON, and the editor script that builds the
  three looks as a blockout level (`/Game/ItsHistory/Interiors/Levels/L_INT_HouseA_Looks`) and
  renders 13 views. Run on the PC through Slice: `run_script_editor` with `ith_int_house`.
- INT-02: real meshes for `props.csv` (Megascans via Fab, Poly Haven CC0, our own), each logged in
  `../LICENSES.md`. No real brands, band names or products anywhere.
- INT-03: `Game/Source/ItsHistoryInteriors`, a runtime module that fills `ihi::House` from the sim
  (occupants, Building::generation, Records located here, Build plans) and spawns the placements
  as instanced meshes, re-dressing when a time skip resolves.
  - `UIHInteriorsSubsystem` (world subsystem) loads `Data/Interiors/*.csv` (packaged copy in
    `Content/ItsHistory/Core/Data/Interiors`), and dresses each house with an `AIHInteriorActor`
    attached to its building actor. It re-dresses when a house's stage, generation, household,
    living members, records or past selves change (checked on `OnStepped`), on every time-skip
    and on a Build plan change; never per frame. `ReDressAll`, `ReDressBuilding`,
    `GetReadableRecordsInHouse`, `GetHiddenRecordsInHouse`, `SetLampsOn` are Blueprint-callable.
  - `IHInteriorsSimBridge.cpp` is plain C++ over the sim's const `World`, checked headless
    against real runs. Meshes: `SM_INT_<propId>` or the engine cube at the prop's size.
    Per-instance custom data: **0 Dust, 1 Echo, 2 Sheet**; params.csv values go onto every
    component's materials as scalars of the same names. Working lamps are point lights
    (`ihi::litLamps`, the same pick as the blockout script), 8 per house at most.
  - Slice registers the module: `SourceArt/Interiors/Slice/` (patch and README).
- INT-04: interiors for the other recipes (storefront, diner, school).
- Asked of World art (WLD-08): interior kit pieces (interior wall, doorway, floor, House A's L stair).

## Known limits

- House A has no interior walls, upper floor or stairs yet; the blockout draws its own until WLD-08.
- Occupied homes don't yet inherit furniture from the previous household (a new family moving into
  the widow's house brings its own). That needs the sim to remember furnishings; a later card.
- Wealth thresholds (`tuning.csv` wealthy 400, poor 40) are a first guess against the sim's
  starting wealth of 120 per household; tune once QA has wealth spreads from long runs.
