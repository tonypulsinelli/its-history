cmake_minimum_required(VERSION 3.20)
project(its_history_gameplay CXX)

# Gameplay studio: the player's moment-to-moment rules (season-day clock,
# needs and mood, action queue and Autopilot, school and work, dares and
# habits, pacing director, Signs, causal-loop days). Engine-independent and
# deterministic, under the sim core's rules (see the repo CLAUDE.md).

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_gameplay STATIC
  Private/Config.cpp
  Private/Json.cpp
  Private/SeasonClock.cpp
  Private/Needs.cpp
  Private/Actions.cpp
  Private/Career.cpp
  Private/Health.cpp
  Private/Pacing.cpp
  Private/Omens.cpp
  Private/Beats.cpp)
target_include_directories(its_history_gameplay PUBLIC Public)

function(ihg_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihg_flags(its_history_gameplay)

enable_testing()
add_executable(its_history_gameplay_tests Tests/GameplayTests.cpp)
target_link_libraries(its_history_gameplay_tests PRIVATE its_history_gameplay)
ihg_flags(its_history_gameplay_tests)
target_compile_definitions(its_history_gameplay_tests PRIVATE
  IHG_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Gameplay")
add_test(NAME gameplay_tests COMMAND its_history_gameplay_tests)

# Headless prototype: plays out a life's pacing and prints real hours per
# preset; also --dump-config (regenerates Data/Gameplay/gameplay.json).
add_executable(its_history_gameplay_proto Tools/GameplayProto.cpp)
target_link_libraries(its_history_gameplay_proto PRIVATE its_history_gameplay)
ihg_flags(its_history_gameplay_proto)

# Seeded sim run (GPL-02/GPL-04): builds the sim core from ../../Sim the way
# Tools/QA does, plus the runner's policies, and plays whole lives with the
# gameplay levers wired into PlayerApi. Off when the sim isn't next door.
get_filename_component(IHG_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
option(IHG_SIM_RUN "Build its_history_gameplay_simrun against ../../Sim" ON)
if (IHG_SIM_RUN AND EXISTS "${IHG_ROOT}/Sim/Public/ItsHistory/Simulation.h")
  file(GLOB IHG_SIM_SOURCES CONFIGURE_DEPENDS ${IHG_ROOT}/Sim/Private/*.cpp)
  add_library(ihg_sim STATIC ${IHG_SIM_SOURCES})
  target_include_directories(ihg_sim PUBLIC ${IHG_ROOT}/Sim/Public PRIVATE ${IHG_ROOT}/Sim/Private)
  if (MSVC)
    target_compile_options(ihg_sim PRIVATE /fp:precise /GR- /EHs-c-)
    target_compile_definitions(ihg_sim PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(ihg_sim PRIVATE -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
  add_executable(its_history_gameplay_simrun Tools/GameplaySimRun.cpp ${IHG_ROOT}/Runner/Policies.cpp)
  target_include_directories(its_history_gameplay_simrun PRIVATE ${IHG_ROOT}/Runner)
  target_link_libraries(its_history_gameplay_simrun PRIVATE its_history_gameplay ihg_sim)
  ihg_flags(its_history_gameplay_simrun)
  # --pacing-report (QA-05) reads Narrative's data (life events, beats.json) as the game does.
  target_compile_definitions(its_history_gameplay_simrun PRIVATE "IHG_NARRATIVE_DIR=\"${IHG_ROOT}/Data/Narrative\"")
  # --economy (GPL-07) prices lots and kits with Build's own library and CSVs
  # (read-only: Libs/Build and Data/Build belong to Build).
  if (EXISTS "${IHG_ROOT}/Libs/Build/Public/ItsHistoryBuild/Edit.h")
    file(GLOB IHG_BUILD_SOURCES CONFIGURE_DEPENDS ${IHG_ROOT}/Libs/Build/Private/*.cpp)
    add_library(ihg_build STATIC ${IHG_BUILD_SOURCES})
    target_include_directories(ihg_build PUBLIC ${IHG_ROOT}/Libs/Build/Public PRIVATE ${IHG_ROOT}/Libs/Build/Private)
    ihg_flags(ihg_build)
    target_link_libraries(its_history_gameplay_simrun PRIVATE ihg_build)
    target_compile_definitions(its_history_gameplay_simrun PRIVATE IHG_WITH_BUILD=1
      "IHG_BUILD_DATA_DIR=\"${IHG_ROOT}/Data/Build\"")
  endif()
  # Determinism (each run played twice) and the wiring checks, one seed (~40 s).
  add_test(NAME gameplay_simrun COMMAND its_history_gameplay_simrun --seeds 1-1 --lives 2 --quiet --check)
  # QA-05 (GPL-13): every lean life's longest quiet stretch between player beats at
  # Standard stays within pacing.quiet.targetMinutes (Narrative's data loaded as in the game).
  add_test(NAME gameplay_simrun_pacing COMMAND its_history_gameplay_simrun --seeds 1-2 --lives 2 --style lean --pacing-report --quiet --check)
  # Bad numbers exit 2 before any life is played (QA-LF-GPL: "abc" was seed 0,
  # 99999999999 lives overflowed atoi).
  foreach(bad "--seeds;abc" "--seeds;1-x" "--seeds;5-2" "--seeds;-3" "--seeds;99999999999999999999"
              "--seeds;0-18446744073709551615" "--lives;99999999999" "--lives;0" "--lives;3x" "--lives;-1")
    string(REGEX REPLACE "^--" "" name "${bad}")
    string(REPLACE ";" "_" name "${name}")
    string(REPLACE "-" "_" name "${name}")
    list(GET bad 0 flag)
    add_test(NAME gameplay_simrun_rejects_${name}
             COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:its_history_gameplay_simrun> "-DARGS=${bad}"
                     "-DMATCH=bad ${flag}" -P ${CMAKE_CURRENT_SOURCE_DIR}/Tests/ExpectExit2.cmake)
  endforeach()
  # The economy read (GPL-07): prices from Data/Build, wealth and income by age.
  if (TARGET ihg_build)
    add_test(NAME gameplay_simrun_economy COMMAND its_history_gameplay_simrun --seeds 1-1 --lives 1 --style lean --economy --quiet)
  endif()
endif()
