# QA and playtest tools

*It's History* — a game by **Apoth/TP**. Owner: QA studio. Reads `Sim/`,
`Runner/` and `Data/` and never edits them; findings go to the board as cards.

## What's here

| Path | What it is |
|---|---|
| `Source/QaPolicies.*` | Scripted players beyond the runner's five (family, saboteur, ownfather, heir, mixed): `idle` (AFK), `yes` (accepts everything), `risk` (takes every risk allowed from 16), `suicide` (ends each life at 18), `medic` (medicine every week), `completionist` (chases omens and echoes), `darer` (over the Falls on a friend's dare: Came Up Laughing), `striver` (lifestyle, study, work and build-mode spending at full tilt), achievement chasers `latedarer` (dares only from 61), `grandparent` (reckless dare on a grandchild's birth day), `bigfamily` (always wants children), `hermit` (no bonds, medicine, lives long), `omens` (completionist plus friends), `grudge` (makes enemies, picks the most hostile family), `looper` (every loop it can reach), `fuzz` (random verbs and arguments, NaN and huge numbers, bad will clauses, odd dares, building plans, out-of-range life-event choices, random deaths) |
| `Source/Invariants.*` | World invariants checked every 13 weeks (living list, partners, pregnancies, households, buildings, opinions, memories, records, culture, run state) and at run end (loops never reward suicide, loops are same-day, no gap under 2 years without a loop, achievements earned the way the rules say) |
| `Source/Playthrough.*` | One seeded playthrough with per-life metrics (beats, life events, quiet stretches, omens, gaps, echoes) and the **save check**: at each death that enters the time-skip it saves, loads into a fresh sim and plays both through the time-skip in lockstep, so any field `Save.cpp` drops shows up as a divergence. Shared with the Unreal tests so MSVC plays the identical game |
| `Source/Probes.*` | Targeted player-API probes: action budget, slip witnesses, Old Soul farming, risk once a day, dead-player verbs, knowledge gating, dead-letter year range, sabotage pairs, negative ids |
| `Source/main.cpp` | `qa_playtest`: sweeps policies x seeds, each run in its own process (a crash is a finding), reruns some for determinism, writes CSVs |
| `report.py` | CSVs to a markdown playtest report (health, probes, achievement reachability vs `Data/Narrative/achievements.json`, loops, pacing, sim cost) |
| `LibFuzz/` | Standalone edge-input harness for the engine-independent studio libs (Audio, Cinematics, Lighting, VFX, Interiors): compiles their `Private/*.cpp` read-only, one deterministic driver per lib checks what the headers promise. ctest `qa_libfuzz`; filed findings print `KNOWN`, probes that hang or are UB run with `--probe-known`; `-DQA_SANITIZE=ON` for ASan + UBSan. Run with `.github/local-ci.sh Tools/QA/LibFuzz` |
| `LibFuzz2/` | The same for Gameplay, NPC, Build, UI and Animation (one binary, `--lib all|gameplay|npc|build|ui|animation`; crashing/hanging probes run in forked children). Run: `.github/local-ci.sh Tools/QA/LibFuzz2`. Findings: `Reports/2026-12-16-libfuzz.md`. Build and Animation drivers also read repo data, so a data change that breaks those libs' own promises fails here too (intended). A fixed finding prints `NOTE ... no longer reproduces` and never turns ctest red |
| `Expected/runs-seed1.csv` | Hashes for seed 1, 3 lives, 300 years, every policy (GCC = Clang). The Unreal tests compare MSVC against it |
| `Unreal/` | Perf budgets (`budgets.json`), CSV-profile parser (`perf_report.py`) and the PC runbook (`Unreal/README.md`) |
| `../../Game/Source/ItsHistoryQA/` | Editor-only automation tests (`ItsHistory.QA.*`) built from the same sources |

## Run it

```sh
cmake -S Tools/QA -B build-qa -DCMAKE_BUILD_TYPE=Release && cmake --build build-qa -j
./build-qa/qa_playtest --seeds 1-24 --policies all --lives 10 --max-years 600 --jobs 8 --out qa-out
python3 Tools/QA/report.py qa-out > qa-out/report.md
ctest --test-dir build-qa          # smoke: probes + every policy on 2 seeds
```

By default runs load `Data/Narrative` (life events, achievement rules, town),
plug in the character library's likeness hook and do the save check, like the
game. `--no-narrative`, `--no-likeness` and `--no-save-check` turn them off.

Sanitizers (ASan + UBSan, Linux/macOS): add `-DQA_SANITIZE=ON` and run with
`ASAN_OPTIONS=detect_leaks=0`. Output lands in each run's stderr.

`qa_playtest` exits non-zero on a crash or a determinism mismatch. Probe
failures and invariant violations are reported, not fatal, so a sweep always
finishes; the report lists them.

## Regenerate the expected hashes

After any change to `Sim/` or `Runner/Policies.cpp`:

```sh
./build-qa/qa_playtest --no-probes --no-narrative --no-likeness --no-save-check --seeds 1 --policies all --lives 3 --max-years 300 --determinism 0 --out /tmp/exp
cut -d, -f1-9 /tmp/exp/runs.csv > Tools/QA/Expected/runs-seed1.csv
```

Build with GCC and Clang and check both produce the same file. (The Unreal
tests play without narrative data or likeness, so the expectations do too.)

File bugs with [`bug-template.md`](bug-template.md).

## Rules

The harness follows the sim core's rules where they matter for replays: all
randomness from `World::rng` (one draw per statement), no `<random>`, no
iteration of unordered containers. Policy hooks that only get a `const World&`
use a fixed integer mix of the day and ids instead of a random draw.
