# How the studios work in this repo

*It's History* — a game by **Apoth/TP**. This page is the rulebook every studio
(human or agent) follows. Production (Ops) owns it. The roadmap and the live
board are linked from the [README](../README.md) once it lands; until then:

- Roadmap and quality gates: Claude Doc "It's History: roadmap and quality gates"
- Studio board: sheet "It's History: studio board"

## Studios and the folders they own

| Studio | Owns (may edit freely) | Reads (never edits) |
|---|---|---|
| **Sim** — simulation core | `Sim/`, `Runner/`, `Tests/`, `Config/`, `CMakeLists.txt`, `Docs/SIMULATION.md` | `Data/` |
| **Slice** — UE5 vertical slice and integration | `Game/` (the `.uproject`, `Game/Config/`, `Game/Source/ItsHistory/`, `Game/Content/ItsHistory/Core/`, maps), `Game/Source/ItsHistorySim/` (UE wrapper, shared with Sim) | everything |
| **World art** | `Game/Content/ItsHistory/World/`, `SourceArt/World/`, `Data/World/` | `Data/`, UI tokens |
| **Characters** | `Game/Content/ItsHistory/Characters/`, `SourceArt/Characters/`, `Libs/Characters/`, `Data/Characters/` | `Sim/Public/`, `Data/` |
| **UI** | `Game/Content/ItsHistory/UI/`, `Game/Source/ItsHistoryUI/`, `SourceArt/UI/`, `Libs/UI/` | `Sim/Public/`, `Data/` |
| **Narrative / content** | `Data/Narrative/` (JSON the sim and UE both read), `Game/Content/ItsHistory/Narrative/` | `Sim/Public/` |
| **Audio** | `Game/Content/ItsHistory/Audio/`, `Game/Source/ItsHistoryAudio/`, `SourceArt/Audio/`, `Libs/Audio/`, `Data/Audio/` | `Sim/Public/`, `Data/` |
| **NPC life** — townsfolk routines, navigation, crowds | `Game/Content/ItsHistory/NPC/`, `Game/Source/ItsHistoryNPC/`, `SourceArt/NPC/`, `Libs/NPC/`, `Data/NPC/` | `Sim/Public/`, `Data/` |
| **Town** — level design: Marrow Falls town plan, lots, PCG town generator, landmarks | `Game/Content/ItsHistory/Town/` (district Level Instances, PCG graphs), `Game/Source/ItsHistoryTown/` (thin lot reader, built with Slice), `SourceArt/Town/`, `Libs/Town/`, `Data/Town/` (town plan, `lots.json`) | `Data/World/`, World art's kit |
| **Animation** — shippable free animations, MetaHuman retargets incl. child bands, locomotion | `Game/Content/ItsHistory/Animation/`, `Game/Source/ItsHistoryAnimation/` (UIHAnimRouter, built with Slice), `SourceArt/Animation/`, `Libs/Animation/` (anim router), `Data/Animation/` (`anim_sets.json`), runner entries `Game/Scripts/ith_anim_*.py` | Characters' bodies and skeletons |
| **Gameplay** — controls, needs, school and jobs, life pacing, Signs gameplay | `Game/Content/ItsHistory/Gameplay/`, `Game/Source/ItsHistoryGameplay/`, `SourceArt/Gameplay/`, `Libs/Gameplay/`, `Data/Gameplay/` | `Sim/Public/`, `Data/` |
| **Build** — build and buy mode: expand homes, pools, modify buildings | `Libs/Build/` (lot edit model), `Data/Build/` (buy catalog, build rules), `SourceArt/Build/`, `Game/Content/ItsHistory/Build/`, `Game/Source/ItsHistoryBuild/` (built with Slice) | `Sim/Public/`, `Data/Town/`, `Data/World/`, World art's kit |
| **QA and playtest** | `Tools/QA/` (headless playtest harness: standalone CMake that compiles `Sim/` and `Runner/Policies.cpp` read-only, report script), `Game/Source/ItsHistoryQA/` (editor-only Unreal automation tests, built with Slice), runner entries `Game/Scripts/ith_qa_*.py`, `Game/Content/ItsHistory/QA/` | everything |
| **Lighting and Weather** — sky, sun, Lumen look, light by season, rain, snow, fog, the Falls water | `Game/Content/ItsHistory/Lighting/`, `Game/Source/ItsHistoryLighting/` (built with Slice), `SourceArt/Lighting/`, `Libs/Lighting/` (deterministic weather per played day), `Data/Lighting/` (`lighting.json`) | `Data/World/`, `Sim/Public/`, `Data/Gameplay/` |
| **Interiors and Set Dressing** — house interiors, dense lived-in props, clutter that tells each life's story and ages with Wear | `Game/Content/ItsHistory/Interiors/`, `Game/Source/ItsHistoryInteriors/` (built with Slice), `SourceArt/Interiors/`, `Libs/Interiors/` (dresser library, sim-core rules), `Data/Interiors/` (prop sets per room and per life), runner entries `Game/Scripts/ith_int_*.py` | World art's kit, `Data/Build/`, `Sim/Public/` |
| **Cinematics** — rebirth and time-skip sequence, birth, death and milestone scenes, Sequencer cameras | `Game/Content/ItsHistory/Cinematics/`, `Game/Source/ItsHistoryCinematics/` (built with Slice), `SourceArt/Cinematics/`, `Libs/Cinematics/` (time-skip planner, sim-core rules), `Data/Cinematics/` | `Sim/Public/` (event feed), `Data/Narrative/`, `Data/Lighting/` |
| **VFX** — Niagara: weather particles, leaves, dust, smoke, the Echo amber glow, the time-skip transition | `Game/Content/ItsHistory/VFX/`, `Game/Source/ItsHistoryVFX/` (built with Slice), `SourceArt/VFX/`, `Libs/VFX/`, `Data/VFX/`, runner entries `Game/Scripts/ith_vfx_*.py` | `Sim/Public/`, `Data/World/`, `Data/Lighting/` (weather state; VFX never decides weather), Cinematics' time-skip progress, UI's Echo colour |
| **Pipeline and Performance** — packaged builds, asset and licence validation, shot diffs, runner tooling | `Tools/Pipeline/` (asset and licence validator, packaging, shot diffs; its tests run in `local-ci.sh`), runner entries `Game/Scripts/ith_pipeline_*.py` (Slice OKs each), `Docs/Studios/pipeline.md`; shares QA-12 perf budgets with QA | everything |
| **Vehicles and Traffic** — cars, buses and bikes of a blended modern/80s-90s town, traffic on Town's roads, parked cars on lots | `Game/Content/ItsHistory/Vehicles/`, `Game/Source/ItsHistoryVehicles/` (built with Slice), `SourceArt/Vehicles/`, `Libs/Vehicles/` (traffic planner, sim-core rules), `Data/Vehicles/` (vehicle roster, traffic tuning), runner entries `Game/Scripts/ith_veh_*.py` | `Data/Town/` (roads, lots), `Data/NPC/`, `Sim/Public/`, `Data/Lighting/` |
| **Localization** — string tables and translations for every player-facing text, font coverage, text-length checks | `Data/Localization/` (string tables per language, glossary), `Libs/Localization/` (engine-free text formatter: plurals, gender, ordinals, pseudo-loc; sim-core rules), `Game/Content/ItsHistory/Localization/`, `Tools/Localization/` (extraction and length checks; tests run in `local-ci.sh`), `Docs/Studios/localization.md`, runner entries `Game/Scripts/ith_loc_*.py` and `Game/Config/Localization/` (the Unreal gather target; LOC writes, Slice reviews) | `Data/Narrative/`, `Libs/UI/`, `Game/Source/ItsHistoryUI/`, UI fonts |
| **Ops** — production | `.github/`, `.gitattributes`, `Docs/STUDIOS.md`, `Docs/ROADMAP.md` | everything |

Each studio may also write its own page at `Docs/Studios/<studio>.md`.

### Where each kind of file goes

| Kind of file | Folder |
|---|---|
| Engine-independent C++ that ships in the game (genetics, audio state, any runtime logic) | `Libs/<Studio>/` — `Public/`, `Private/`, `Tests/`, own `CMakeLists.txt` |
| Data that code or Unreal reads at runtime (CSV, JSON) | `Data/<Studio>/` |
| Unreal assets | `Game/Content/ItsHistory/<Studio>/` |
| Unreal C++ wrapping a library | `Game/Source/ItsHistory<Studio>/` (built with Slice) |
| Art and audio source files, docs, prototypes, demos, offline art tools, `LICENSES.md` | `SourceArt/<Studio>/` |
| Headless tools that build against `Sim/` or `Libs/` (test harnesses, reports) | `Tools/<Studio>/` — own `CMakeLists.txt` with `add_test`, built and tested by `.github/local-ci.sh` like `Libs/` |

Rules for `Libs/<Studio>/` are the sim core's rules (see the repo `CLAUDE.md`):
plain C++17, no engine headers, no exceptions, no RTTI, no third-party deps,
no `<random>`, deterministic on every compiler. Its `CMakeLists.txt` must
build standalone (`cmake -S Libs/<Studio> -B build`) and register its tests
with `enable_testing()` + `add_test()`, because `.github/local-ci.sh` runs them with `ctest`.
Randomness that must match the sim (who a person is, who their parents are)
comes from the sim: take a seed or ids from `Sim/Public`, never invent your own.
`.github/CODEOWNERS` mirrors this table.

**Runner entry scripts.** The PC runner only runs `Game/Scripts/<name>.py`.
A studio may add a thin entry there named `ith_<studio>_<job>.py` that only
calls its own editor scripts in `SourceArt/<Studio>/Editor/`. Slice reviews
each new entry in the PR; everything else in `Game/` stays Slice's.

**Maps (`.umap`) belong to Slice.** Content studios place their work in a map
through a sub-level they own (`Game/Content/ItsHistory/<Studio>/Levels/`) or
by asking Slice on the board. Two studios never edit the same `.umap`.

**Where the new studios meet the old ones.**
- *Town and Slice:* Wren Street (SLC-04) stays Slice's. Town only reserves
  its lots in the town plan. Every other district is a Town-owned Level
  Instance, so no `.umap` is ever shared. Slice keeps the persistent map,
  game mode and streaming setup.
- *Town and Sim:* addresses come from `Data/Town/lots.json`; a SIM card will
  move the sim off the hard-coded addresses in `Life.cpp`.
- *Town and World art:* World art makes the kit (meshes, materials, wear);
  Town places it. Town never edits kit assets.
- *Animation and Characters:* Characters owns bodies, skeletons and the five
  body bands; Animation owns retargets, animation blueprints and clips.
- *Gameplay, Sim, UI and Slice:* anything that changes a life's outcome
  (needs that kill, school and job results, Signs) is decided by the sim or
  goes through `PlayerApi`, so replays stay deterministic. Gameplay owns input,
  the player's moment-to-moment loop and pacing; UI owns every widget, Gameplay
  only publishes the values; Slice keeps the game mode and player controller,
  and Gameplay plugs in through components in its own module.
- *NPC life and Sim:* the sim decides who lives, works, marries and dies;
  NPC life decides where people walk and what they do in the moment.
- *Build and Sim:* a player's edits are part of the town's history: they
  outlive the life that made them, take wear, and later residents see them.
  So the sim owns the saved record of every edit (with save/load, SIM-03),
  and `Libs/Build` is the deterministic edit model the sim stores.
- *Build and World art:* the buy catalog and build pieces come from World
  art's kit, and player-built parts take the same Wear looks. Build never
  edits kit assets; it asks World art for new pieces on the board.
- *Build and Town:* edits stay inside the lot bounds in `Data/Town/lots.json`.
  Town owns the bounds; Build owns what is on a lot after the player changes it.
- *Build and UI:* UI owns the build and buy tool widgets; Build publishes
  view models in `Libs/Build`, as `Libs/UI` does for the HUD.
- *Build and Gameplay:* money lives in the sim. Spending, and entering and
  leaving build mode, go through `PlayerApi`; Gameplay owns when the player
  may build (time of day, ownership, actions).
- *Lighting and Slice:* Lighting owns the light, sky and weather; Slice keeps
  the camera and the maps (SLC-03 split). Lighting's actors go in its own
  sub-level of each map.
- *Lighting and World art:* World art keeps `grades.json` and the material
  parameter collection `MPC_ITH_World`; Lighting writes its weather values
  (Snow, Wet, Night). `Data/World/lighting_presets.json` moves to
  `Data/Lighting/` once World art agrees.
- *Lighting and VFX:* Lighting decides the weather (`Libs/Lighting`,
  deterministic per played day); VFX owns every Niagara system and reads
  that weather state. Lighting never ships particle systems.
- *Interiors, World art and Build:* Interiors places props; World art owns the
  kit meshes and materials, and Build owns the buy catalog. A prop the player
  can buy is a Build catalog entry that points at the same asset. Interiors
  never edits kit assets or the catalog.
- *Cinematics, Slice and UI:* Cinematics owns the time-skip and rebirth
  sequences (takes SLC-05) and plays them from the sim's event feed (SIM-04);
  UI owns the screens shown over them.
- *Pipeline:* owns tools, never another studio's content. Long PC jobs
  (packaged builds, audits) run in the nightly slot with QA's batch. Changes to
  `.github/local-ci.sh` go through Ops; runner steps go through Slice.
- *Vehicles, Town, NPC life and Sim:* Town owns the roads and lots; NPC life
  decides who drives where; Vehicles draws and moves the cars along Town's
  roads. Any crash or death with an outcome is rolled by the sim, never by
  traffic. No real makes, logos or licence plates: every vehicle is generic.
- *Localization, Narrative and UI:* Narrative and UI own the English source
  text; Localization owns the string ids and the translations, and never
  edits source text (it files a card instead). The credit "Apoth/TP" is never
  translated. Public-text rules (R-07) apply to every language. Libs/UI may
  link Libs/Localization; Sim/ never does (Sim depends on no Libs).
- *QA:* reads everything, files bug cards for the owning studio, and never
  fixes another studio's code. Its PC jobs are batched (see "PC jobs" below).

## Contracts (where studios meet)

A *contract* is anything one studio builds and another reads. Changing one
needs a board card that names every reader, and the PR's "Contract changes"
section filled in.

| Contract | Owner | Readers |
|---|---|---|
| `Sim/Public/ItsHistory/*.h` (sim API) | Sim | Slice, UI |
| `Game/Source/ItsHistorySim/` (UE wrapper: sim state as UObjects/events) | Slice + Sim | UI, World, Characters, Audio |
| `Data/Narrative/*.json` schemas | Narrative | Sim, Slice, UI |
| Building `Wear` 0–100 and the sim's 6 condition stages (art shows 7 looks: Pristine splits into new and kept) | Sim (number) / World (look) | World, Slice |
| UI colour tokens: Echo amber `#E8A33D`, Ink blue `#2F7FD1`, pencil grey `#8B867C`; fonts Big Shoulders Display / Inter / IBM Plex Mono | UI | everyone |
| Life colour grades, set per life by the years since the last life (one blended era, no calendar: the game counts "Year N") | World | Slice, UI |
| `Libs/Characters/Public/ItsHistoryCharacters/MetaHuman.h`, `Lineage.h` | Characters | Slice |
| Person seed (`Person::seed`) for genetics | Sim | Characters |
| Town plan and lots `Data/Town/` (lots, streets, addresses, landmark ids) | Town | Sim, NPC life, World, Slice |
| Daily routine / schedule data `Data/NPC/` | NPC life | Gameplay, Audio |
| Needs and pacing values `Data/Gameplay/` | Gameplay | Sim, UI |
| Lot edit record and buy catalog `Libs/Build/Public/`, `Data/Build/` | Build | Sim, Slice, UI, World, Town |
| Animation set per body band (clip names and tags) `Data/Animation/anim_sets.json` | Animation | Characters, NPC life, Gameplay |
| Weather and light state `Data/Lighting/lighting.json` (season x hour keyframes, weather per played day) | Lighting | Slice, World, VFX, Audio, NPC life, Cinematics |
| Interior prop sets `Data/Interiors/` | Interiors | Build, Slice |
| Vehicle roster and traffic tuning `Data/Vehicles/` | Vehicles | Slice, NPC life, Audio, Town |
| String ids and translations `Data/Localization/` | Localization | UI, Narrative, Slice |
| Creator credit, exactly "Apoth/TP" | Ops | everyone (title screen, credits, README, store text) |

## Branches and pull requests

- `main` is always green and always builds. Nobody pushes to it directly.
- One card, one branch, one PR. Name branches `<studio>/<card-id>-<slug>`,
  e.g. `sim/SIM-04-save-load`, `world/WLD-02-wren-street-kit`.
  (Agent sessions that are assigned a branch name use that name and put the
  card id in the PR title.)
- PR titles start with the card id: `SIM-04: Save and load a town`.
- A PR touches only its studio's folders. Crossing into another studio's
  folder needs that studio's OK linked in the PR, or a card for them instead.
- Small and often: aim for PRs a reviewer reads in 15 minutes.
  Rebase or merge `main` before asking for review.
- "Done" needs proof attached (`LOCAL CI PASSED` line, seed + State hash, screenshots,
  PC build log) and a **Checker** — a fresh reviewer who is not the builder.
- Squash-merge. Tony is the reviewer of record (CODEOWNERS).
- **Only Ops merges into `main`** (Tony, 16 Dec). Authors never merge their own
  PRs, even when they have the rights: send Ops the final head instead.

## Binary assets

- `.uasset`, `.umap` and source art go through **Git LFS** (`.gitattributes`).
  Run `git lfs install` once per machine.
- Binary files can't be merged. Lock before editing:
  `git lfs lock <path>`, unlock when your PR merges.
- Only licences we may ship commercially: no GPL, no NC (non-commercial),
  no SA (share-alike). Record the source and licence of every bought or
  downloaded asset in `SourceArt/<Studio>/LICENSES.md`.

## Checks (no paid CI)

GitHub Actions is **switched off** (16 Dec 2026): Tony won't pay for CI
minutes. The workflows in `.github/workflows/` stay in the repo but are
disabled. Nobody re-enables them without Tony's own OK.

Checks still run, for free:

- **Linux, in your own container, before every PR push:** run
  `.github/local-ci.sh`. With no arguments it builds the sim with GCC and
  Clang, runs its tests, runs 15 seeded histories on each and fails if the
  two print a different `State hash`. It then builds and `ctest`s every
  `Libs/<Studio>/` and `Tools/<Studio>/`, and runs Town's Python tool tests
  and `towngen.py --check`. To check just your own libs, use
  `.github/local-ci.sh Libs/UI`, but a change to `Sim/`, `Config/`, `Data/`
  or `CMakeLists.txt` needs the full run, because every lib compiles the sim.
  Paste its last lines (`LOCAL CI PASSED at <sha>`) into the PR's Proof.
  The full run also builds nested standalone projects (such as
  `Tools/QA/LibFuzz`) and a one-exe link check that fails on symbol clashes
  between libs. `--changed` picks what your branch touched; a run that stays
  partial prints `LOCAL CI (changed only) PASSED`, which is a pre-push check,
  not merge proof.
- **Localization never fails other studios.** `local-ci.sh` runs
  `loc.py check`: broken CSVs and pseudo-loc disagreement fail, but text
  drift, new overflows and new hard-coded strings from other studios only
  print `loc check WARNING`. Localization runs `--strict` on its own PRs and
  picks the warnings up.
- **MSVC, on Tony's PC:** Slice's runner builds the Unreal project, which
  compiles the sim and every wrapped lib with MSVC and prints the hashcheck.
  Any PR that touches `Sim/`, `Libs/` or `Game/` needs a PC build before it
  merges. Slice batches PRs into one combined build where it can.
- **The Checker** reviews that evidence at the PR's current head, in place
  of CI. A Checker re-runs `local-ci.sh` itself; it does not take the
  builder's word for it.
- Libraries and tools must still register their tests with `add_test()`
  (a lib with none fails `local-ci.sh`). Keep a tool's ctest a smoke test.

**Merge rule (Ops):** a PR merges when it is rebased on or merged with
current `main`, its author says the head is final, a Checker passed that
exact head with a `LOCAL CI PASSED` line, and it has a PC build log if it
touches `Sim/`, `Libs/` or `Game/`. Ops pins the merge to that head.

- Unreal builds can't run on GitHub's free runners (no engine). They run on
  Tony's PC through the It's History runner; the build log is the proof.
- **PC jobs queue through the Slice thread.** Studios never start a build,
  shot or script run on the PC themselves; they ask Slice, which runs one
  job at a time so builds don't collide.
- **PC queue order** (Slice runs the highest first):
  1. A broken `main` build on the PC.
  2. Proof for a PR that is otherwise ready to merge (local CI passed,
     Checker passed), smallest first. Batch several into one build.
  3. The current milestone's critical path (M0, then M1 slice cards).
  4. Everything else: look-dev shots, experiments.
  5. QA's nightly batch (automation tests, perf run, playtest capture),
     run once a day while Tony is away from the PC.
- **Before asking for a PC job:** `local-ci.sh` passed and everything that can run
  in the cloud (sim, `Libs/`, headless playtests) already passed. Batch
  shots into one views file rather than several jobs. One queued job per
  studio at a time.

## Gates (priced by how hard they are to undo)

- **Free:** branches, sandbox work, tests, reviews, PRs.
- **Gate 1 — on Tony's PC:** builds, shots, perf runs. One at a time, only
  after the last built clean.
- **Gate 1 also covers engine `.ini` changes** (Slice owns `Game/Config/`):
  Tony gave standing permission on 16 Dec 2026, so they need a Checker and a
  clean PC build, not his OK.
- **Gate 2 — ask Tony first:** anything paid
  (assets, LFS data packs, tools), accounts and keys, anything public.
- **Never:** secrets in the repo; intimate content anywhere public-facing.

## Check-ins

- **Daily, 9 AM ET** — Ops sweeps the board: stale cards, stuck builders,
  failed local checks, PRs that collide, results waiting for a Checker. Posts only
  what changed.
- **On every PR** — Ops checks the folders it touches against this map and
  raises a card for any collision.
- **Friday, 4 PM ET** — weekly receipt: what each studio finished, what
  needed Tony, repeated failures, rough cost per finished card.
- **Each milestone** — gate review against the roadmap's quality bar,
  with a playable build and screenshots.
