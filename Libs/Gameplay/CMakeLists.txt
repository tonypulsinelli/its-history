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
