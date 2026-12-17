cmake_minimum_required(VERSION 3.20)
project(its_history_cinematics CXX)

# Cinematics studio: the time-skip, birth, death and milestone sequences as
# plain numbers (camera poses, grade weights, counters, cues) that Unreal
# samples every frame. Engine-independent and deterministic, under the sim
# core's rules (see the repo CLAUDE.md).

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_cinematics STATIC
  Private/TimeSkip.cpp
  Private/Death.cpp
  Private/Birth.cpp
  Private/Milestone.cpp)
target_include_directories(its_history_cinematics PUBLIC Public)

function(ihcine_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihcine_flags(its_history_cinematics)

enable_testing()
add_executable(its_history_cinematics_tests Tests/CinematicsTests.cpp)
target_link_libraries(its_history_cinematics_tests PRIVATE its_history_cinematics)
ihcine_flags(its_history_cinematics_tests)
target_compile_definitions(its_history_cinematics_tests PRIVATE
  IHCINE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Cinematics")
add_test(NAME cinematics_tests COMMAND its_history_cinematics_tests)

# Headless preview: prints a plan's beats, cues and a frame table for any gap;
# --dump-tuning regenerates Data/Cinematics/timeskip.json.
add_executable(its_history_cinematics_proto Tools/CinematicsProto.cpp)
target_link_libraries(its_history_cinematics_proto PRIVATE its_history_cinematics)
ihcine_flags(its_history_cinematics_proto)

# Death scene (CIN-02); --dump-tuning regenerates Data/Cinematics/death.json.
add_executable(its_history_cinematics_death_tests Tests/DeathTests.cpp)
target_link_libraries(its_history_cinematics_death_tests PRIVATE its_history_cinematics)
ihcine_flags(its_history_cinematics_death_tests)
target_compile_definitions(its_history_cinematics_death_tests PRIVATE
  IHCINE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Cinematics")
add_test(NAME cinematics_death_tests COMMAND its_history_cinematics_death_tests)
# Birth and first look (CIN-03); --dump-tuning regenerates Data/Cinematics/birth.json.
add_executable(its_history_cinematics_birth_tests Tests/BirthTests.cpp)
target_link_libraries(its_history_cinematics_birth_tests PRIVATE its_history_cinematics)
ihcine_flags(its_history_cinematics_birth_tests)
target_compile_definitions(its_history_cinematics_birth_tests PRIVATE
  IHCINE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Cinematics")
add_test(NAME cinematics_birth_tests COMMAND its_history_cinematics_birth_tests)
# Milestone scenes (CIN-04); --dump-tuning regenerates Data/Cinematics/milestones.json.
add_executable(its_history_cinematics_milestone_tests Tests/MilestoneTests.cpp)
target_link_libraries(its_history_cinematics_milestone_tests PRIVATE its_history_cinematics)
ihcine_flags(its_history_cinematics_milestone_tests)
target_compile_definitions(its_history_cinematics_milestone_tests PRIVATE
  IHCINE_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Cinematics"
  IHCINE_BEATS_JSON="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Narrative/beats.json")
add_test(NAME cinematics_milestone_tests COMMAND its_history_cinematics_milestone_tests)

# Sequencer bake (CIN-05): every canonical scene sampled at 30 fps into JSON for
# SourceArt/Cinematics/Editor/ith_cine_sequences.py (Level Sequences for look-dev).
#   its_history_cinematics_bake --out SourceArt/Cinematics/Baked
add_executable(its_history_cinematics_bake Tools/CinematicsBake.cpp)
target_link_libraries(its_history_cinematics_bake PRIVATE its_history_cinematics)
ihcine_flags(its_history_cinematics_bake)
