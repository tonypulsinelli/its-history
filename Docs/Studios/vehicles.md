# Vehicles and traffic studio (VEH)

*It's History* — a game by **Apoth/TP**.

Cars, pickups, vans, buses and bikes on Marrow Falls' roads: who owns which
vehicle, how old and worn it is, where it parks, and how traffic follows the
hour, the season and the weather. Generic vehicles only: no real makes, logos
or licence plates. Visual only: any crash with an outcome is rolled by the sim.

| What | Where |
|---|---|
| Library (sim-core rules, GCC = Clang) | `Libs/Vehicles/` (`ihveh`), tests via `ctest` |
| Roster and tuning (generated) | `Data/Vehicles/vehicles.json` — `ihv_tool --dump-config` |
| Sim adapter (header-only) | `Libs/Vehicles/Adapters/FromSim.h` (`-DIHV_WITH_SIM=ON` builds `ihv_simfleet`) |
| Unreal module (built with Slice) | `Game/Source/ItsHistoryVehicles/` (`UIHVehiclesSubsystem`) |
| Art sources, licences, sourcing plan | `SourceArt/Vehicles/LICENSES.md`, `SourceArt/Vehicles/Docs/Sourcing.md` |

## How it works

- **Fleet** (`buildFleet`, VEH-01/04): a pure function of the world seed, the sim
  year and the town's homes. Each household car slot runs on hashed ownership
  cycles (5–18 years, richer = shorter), so the same car is still in the
  driveway a few years later, older and rustier, and is replaced after a long
  gap. Old cars skew boxy 80s, newer ones rounded 90s or modern. Wear uses the
  buildings' 0–100 scale and the same seven looks (`wear_stages.json`): the
  car's age, its owner's care and wealth, the house's wear and the town's mean
  wear. A car left at an empty, run-down house stays there on blocks until the
  lot is rebuilt. Town fleet: bus (population ≥ 60), school bus, patrol car,
  delivery vans by open shops; a poorer town keeps them longer. An extinct town
  has no moving traffic.
- **Roads** (`loadRoads`): Town's `roads.json` as right-hand lanes, junction
  controls (signal, blinking yellow, all-way stop, minor stop, the one-lane Iron
  Bridge), kerb parking by road class, a driveway per lot from `lots.json`.
- **Trips** (`planTrips`, VEH-02): one played day (= one season) of commutes
  (work 9–17, school 8–15, matching NPC life), errands, leisure, deliveries, bus
  loop every hour 6–21, school bus runs, patrols and out-of-town visitors on the
  county road. Fewer trips in winter and snow; bikes mostly in summer, fair
  weather. NPC life decides who drives: `mergeNpcDrives` swaps a home's
  guessed trips for NPC life's journeys (`ihnpc::journeys`, Drive and Bike
  rows; UE `UIHVehiclesSubsystem::SetNpcDrives`). Each person takes one of
  their home's cars or bikes for the day.
- **Traffic** (`Traffic::step`): fixed 0.1 s steps, car-following (IDM), stop
  signs in arrival order, fixed-cycle signals, the bridge one way at a time,
  braking for the player and pedestrians (`setObstacles`), and a short honk
  when someone stands in the road (`VehicleState::horns`). Headlights at night,
  wipers in rain and snow. `digest()` is the determinism check.

## Unreal contract

Per-instance custom data on every vehicle mesh (one HISM per model):
`[0]` Wear 0..1 (World's slot rule), `[1..3]` paint linear, `[4]` dirt 0..1, `[5]` headlights,
`[6]` braking, `[7]` on blocks. Our master material `M_ITH_Vehicle` reads these
(VEH-04, built by `Game/Scripts/ith_veh_materials.py`). `BuildMeshes` overrides the
HISM slots with `MI_ITH_Vehicle_*` when they exist (else meshes keep theirs, logged once):
placeholder box slot 0 -> Body; World's kit cars Trim (the painted body) -> Body,
Metal -> Trim, Glass -> Glass, Ground -> Tyre, Sign (tail lamps) -> Lights, Wall (wood
panel) kept; meshes with a Body/Paint slot keep Trim -> Trim. Meshes: pivot on the ground, nose along +X. Until real meshes land
each model is a box of its real size. Console: `ih.veh.debug`, `ih.veh.stats`,
`ih.veh.freeze`, `ih.veh.reload`.

Audio pulls `GetAudibleVehicles(ListenerCm, RadiusCm)`: id (stable for the
played day), family (`engineSound`), location, speed, braking, mode, wear,
horn count.

## Meeting points

Town (roads, lots), NPC life (who drives when), Audio (engine sound ids per
model, `Model::engineSound`), World art (kit style, master material),
Lighting (rain/snow/fog/night into `Conditions`), Slice (module registration,
PC builds).
