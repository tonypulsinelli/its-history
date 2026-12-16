# Town studio (level design)

*It's History, a game by Apoth/TP.* Cards TWN-xx. Owns `Data/Town/`, `Libs/Town/`, `SourceArt/Town/`,
`Game/Content/ItsHistory/Town/` and `Game/Source/ItsHistoryTown/` (pending Ops' row in STUDIOS.md).

- Town plan (districts, streets, landmarks, lots, roads, camera): [SourceArt/Town/Docs/TownPlan.md](../../SourceArt/Town/Docs/TownPlan.md)
- Contract data: `Data/Town/lots.json` (address = sim `Building::name`), `roads.json`, `levels.json`
- Generator and tests: `python3 SourceArt/Town/Tools/towngen.py`, `python3 -m unittest discover SourceArt/Town/Tools/tests`

Contracts we read: sim building names (`Sim/Private/Life.cpp`, `Town.cpp`), `Data/World/kit.json`
`lot_footprints_cm`, `Data/Narrative/town.json` names and districts, Slice's Wren Street strip.
Contracts we own: lot transforms and addresses, the street graph, district level paths.
