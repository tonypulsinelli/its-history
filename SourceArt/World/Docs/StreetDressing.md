# Street dressing (WLD-07)

*A game by Apoth/TP.* Rules: `../../../Data/World/street_dressing.json`. Props: `../../../Data/World/kit_street.json`
(builders in `../Tools/kit_street.py`). Generator: `../Tools/dressgen.py`. Spawner: `../Editor/ith_dress_street.py`.

The street is where the town's history is most public: the payphone nobody removed, the stop sign that
leans a little more each life, the wagon that has not moved in years. Dressing is dense on purpose
(Art Bible section 10) and its meaning changes with upkeep, not its density.

## Run it

```sh
python3 SourceArt/World/Tools/kitgen.py -q          # street kit meshes (34 modules, 2 with variants)
python3 SourceArt/World/Tools/dressgen.py           # Wren Street -> Generated/Dressing/wren_street.json + .png
python3 SourceArt/World/Tools/dressgen.py --all     # whole town -> town.json (~12.7k placements, 5 s)
python3 SourceArt/World/Tools/dressgen.py --street "Elm Street" --upkeep 0.3 --lot-wear 60   # preview another state
```

In the editor (level open, kit imported with `ith_import_kit.py`):

```
py "<repo>/SourceArt/World/Editor/ith_dress_street.py"                       # Wren Street, preview state
py "<repo>/SourceArt/World/Editor/ith_dress_street.py" town upkeep=0.3 wear=60
py "<repo>/SourceArt/World/Editor/ith_dress_street.py" wren_street skip=surface   # if the level already has curbs/slabs
py "<repo>/SourceArt/World/Editor/ith_dress_street.py" clear
```

It replaces only its own actors (tag `ITH_Dressing`), one HISM actor per mesh in outliner folder
`World/Dressing/<scope>`. Per-instance custom data: **0 = wear bias**, 1 = tint (0..1), 2 = fails_below.

## What goes where

Cross-section, measured from the curb face (road `width` is curb to curb; `sidewalk` lies beyond it):
curb (30 cm) | furniture zone (lamps, hydrants, bins, benches, poles) | clear walk (>= 90 cm) | frontage
strip (planters, shop clutter, bus shelters) | lot. Roads without a sidewalk get props on a 140 cm shoulder.

| Rule | Downtown (Wren) | Arterial | Residential / flats / hill |
|---|---|---|---|
| Lights | acorn post lamps every 15 m, staggered; a cobra head at each block end | cobra every 32 m, alternating | cobra every 42-50 m one side; acorns on the hill |
| Poles and wires | none (downtown is undergrounded) | wood poles every 38 m, right side, spans + transformer every 4th | every 34-40 m, spans, transformers |
| Hydrants | every 50 m, at least 2 a block, alternating | 90 m | 120-150 m |
| Furniture | bins, benches, planters, bike racks, news boxes at block ends, mailbox, payphones | bins, benches, news boxes | none (lots carry the life) |
| Bus stops | - | shelter + flag every 250 m, alternating, 15 m no-parking zone | - |
| Parking | both sides, 6.2 m stalls | both | one side |
| Surface | curb tiles 2 m, slabs 1.5 m (scaled to the sidewalk), manholes, curb-inlet drains at block ends | same | same (flats: no curb) |

Junctions (from `roads.json` node `control`): `signal` = a mast per approach on the right-hand curb, arm
over the lanes; `signal_blinking_yellow` = the flasher variant (Wren x Main); `stop_all_way` = stop sign per
approach; `stop_minor` = stop signs for `stopFor` streets (or the lower-class streets); every junction or
bend between two named streets gets a street-name post at the most perpendicular corner. Street props stop
`corner_radius` (4.5 m) past the crossing street's sidewalk; parking stops 5 m further back.

Lots (by sim kind; workplaces also by name): houses get a driveway beside the house on a seeded side when
the side yard fits, then a car on it, bins at its mouth, a hoop at its head, a kid's bike, hose reel,
picnic table, leaf pile, chain-link side fence; shops get planters, bins, benches and news boxes on the
frontage strip (door kept clear) and bins and bags out back; the Newspaper gets three news boxes, the
Corner Store a payphone, the Auto Shop a yard of tired cars, the School bike racks and hoops.

Nothing is placed on a carriageway (except parked cars, manholes, drains, gutter cones and leaves), on a
driveway (except the car on it), or inside any lot's building footprint; solid props keep 15 cm apart.
Tests check all of it.

## How upkeep and Wear are read

Upkeep and lot Wear are **not inputs** to the generator. Every state is generated, and each placement carries
the band where it exists: `show.upkeep = [lo, hi)` (town upkeep 0..1 = `MPC_ITH_World.Upkeep`, the town
average condition / 100) and `show.lot_wear = [lo, hi)` (building Wear 0..100). The editor script, or later
the runtime, keeps the placements whose bands contain the current values.

- **Litter and roadworks** (garbage bags, leaf piles, cone clusters) appear one by one as upkeep falls below
  each item's seeded threshold (0.6, 0.45, 0.4 downtown).
- **Parked cars** thin out (density 0.8 at full upkeep to 0.3 at zero downtown); the cars that remain at zero
  upkeep get +0.2 wear: they are the ones nobody moves.
- **Missing**: 30% of stop and street-name signs, bus flags, bins, planters, news boxes and payphones are gone
  below 0.35.
- **Tilted**: 30% of poles, lamps, signs and mailboxes lean 3-7 deg below 0.45 (a second, tilted copy).
- **Lights that fail**: half the lamps, payphone headers, shelter lightboxes and signals have custom data 2 =
  fails_below; the light material goes dark or flickers when `Upkeep < fails_below`.
- **Material Wear**: street props `saturate((1 - Upkeep) * 0.9 + bias)`; lot props `saturate(Wear/100 + bias)`.
  Bias = module `age` (payphone +0.2, wagon +0.2, pole +0.15) + seeded jitter +-0.08 + rule extras.
- **Lot clutter** follows the lot's Wear the way `decay_rules.json` does: toys and hoses only on kept lots,
  bags and cones on shabby ones.

Wren Street at the preview state (upkeep 0.7, lot wear 15): 820 of 878 placements visible, 184 of them props
(the rest curb, slabs, manholes, drains). At upkeep 0.1 and lot wear 80 it is still 180 props: fewer cars,
more litter.

## Determinism

Seeds are `sha256(seed | road, node or lot id | rule | index)` fed to `random.Random`; no `hash()`, sorted
iteration, and the tests run the generator under two `PYTHONHASHSEED`s and compare bytes. The same street
always dresses the same, so a later life finds the same leaning sign.

## Known gaps

- Town data has no driveways: dressgen derives them (houses only). Town should own driveways (and curb cuts)
  in `lots.json`; dressgen will read them when they exist.
- Z comes from the road shape and lot transform, not the landscape; on slopes snap to ground after spawning.
  Wire spans do not pitch with the slope.
- Chain-link mesh is modelled as wires (opaque Metal); a masked chain-link material would be cheaper.
- Slab and curb pieces may duplicate surfaces Slice built by hand on Wren Street: spawn with `skip=surface`.
