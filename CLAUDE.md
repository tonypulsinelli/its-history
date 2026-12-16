# Working in this repo

- Build: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j`
- Test: `./build/its_history_tests [name-filter]`
- Judge the sim by reading a run: `./build/its_history_runner --seed 1 --lives 4`

Rules for the simulation core (`Sim/`):

- Plain C++17. No engine headers, no exceptions, no RTTI, no third-party deps.
- Determinism is a feature (replays, guaranteed causal loops):
  - All randomness goes through `World::rng` (`ih::Rng`). Never `<random>` or `rand()`.
  - Never draw two random numbers inside one expression or one call's argument
    list: C++ leaves their order unspecified, and compilers disagree.
  - Never iterate an `unordered_map`/`unordered_set`; iterate vectors or `std::map`.
  - Builds must use `-ffp-contract=off` (GCC/Clang) or `/fp:precise` (MSVC).
  - Never call `std::exp`, `std::pow`, `std::log` or trig in `Sim/`: C runtimes round
    them differently. Use `det::exp`, `det::pow`, `det::powi`, `det::log` (`Sim/Private/DetMath.h`).
  - GCC and Clang must print the same `State hash` for the same seed.
- Every tunable number lives in `Config.h` and is listed once in `visitConfig()`
  in `ConfigIO.cpp`; regenerate `Config/defaults.json` with `--dump-config`.
- A new field in `World` or the model (`Model.h`) must go into `Sim/Private/Save.cpp`
  (its type's `io()`), with `save::kVersion` bumped, or saves will silently drop it.
- Entity ids are vector indices. `World::addPerson` can reallocate `people`, so
  don't hold a `Person&` across anything that may create a person (births, immigration).
