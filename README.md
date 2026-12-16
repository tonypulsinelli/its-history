# IT'S HISTORY — simulation core

**Game created by Apoth/TP.**

The engine-independent heart of *It's History* (working title): a town that lives
on for centuries, a player who lives one life at a time in it, and a soul that
comes back 2 to 80 years later to find what the last life left behind.

This repository currently holds the **simulation core** only. It is plain C++17
with no engine dependencies, no exceptions and no RTTI, so it builds and tests
headlessly and drops into an Unreal Engine 5 module unchanged (see
[Docs/SIMULATION.md](Docs/SIMULATION.md#unreal-engine-5-integration)).

## Build and run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/its_history_tests                      # 31 test cases
./build/its_history_runner --seed 1 --lives 4  # play four lives, print the history
```

Windows (Visual Studio 2022): `cmake -S . -B build` then build the generated
solution, or open the folder in Visual Studio.

Runner options:

| Flag | Meaning |
|---|---|
| `--seed N` | World seed. The same seed always gives the same history. |
| `--lives N` | How many lives to play (default 4). |
| `--policy P` | Scripted player: `family`, `saboteur` (Tony's "Extinction" run), `ownfather` (tries the causal loop), `heir` (writes a will for Your Own Heir), `mixed` (rotates). |
| `--config file.json` | Override any tuning value (see `Config/example-tuning.json`). |
| `--dump-config` | Print every tunable with its default (`Config/defaults.json`). |
| `--verbose` | List every event of each life. |

Sample output without building: [Docs/sample-run-mixed.txt](Docs/sample-run-mixed.txt)
(a family life whose omens all came true; the birth chosen with them, a woman who dies in childbirth and is reborn as her own daughter, "Your Own Mother"; that daughter living as a saboteur; another family life) and
[Docs/sample-run-saboteur.txt](Docs/sample-run-saboteur.txt) (lives of
sabotage that end in Extinction).

What the core covers: a seeded town (people, traits, households, jobs, school,
buildings that wear down), daily births, illness, medicine, accidents and
killings, the 2 to 80 year time-skip, reincarnation, knowledge gating, legacy
(memories, stories, records, headstones), long-term town culture, causal loops
(Your Own Father: die on your child's birth day), omens published in the
Almanac that unlock choosing your next birth, and life-length presets for
12 to 24 real hours per life. Details: [Docs/SIMULATION.md](Docs/SIMULATION.md).

## Layout

```
Sim/Public/ItsHistory/   public headers (Simulation.h is the entry point)
Sim/Private/             systems: Life, Social, Town, Legacy, Afterlife, Fate, ConfigIO
Runner/                  headless runner and scripted player policies
Tests/                   dependency-free unit tests
Config/                  defaults.json (every tunable) and an example override
Docs/SIMULATION.md       how the simulation works and how to extend it
```

## Credits

Game creator: **Apoth/TP**.
