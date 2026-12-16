cmake_minimum_required(VERSION 3.16)
# Townsfolk life for It's History (a game by Apoth/TP): daily routines,
# gatherings, moods, idle and walk animations, reactions to the player.
# Engine-independent C++17, built the way Unreal builds modules (no exceptions,
# no RTTI). The UE5 integration wraps this library unchanged.
project(ItsHistoryTownsfolk CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB IHTF_SOURCES CONFIGURE_DEPENDS Private/*.cpp)
add_library(ItsHistoryTownsfolk STATIC ${IHTF_SOURCES})
target_include_directories(ItsHistoryTownsfolk PUBLIC Public)

# Runtime data lives in Data/Townsfolk; animation ids are checked against Data/Characters.
set(IHTF_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Data")

add_executable(ihtf_tests Tests/TownsfolkTests.cpp)
target_link_libraries(ihtf_tests PRIVATE ItsHistoryTownsfolk)
target_include_directories(ihtf_tests PRIVATE Tools)
target_compile_definitions(ihtf_tests PRIVATE IHTF_DATA_DIR="${IHTF_DATA_DIR}")

add_executable(ihtf_tool Tools/main.cpp)
target_link_libraries(ihtf_tool PRIVATE ItsHistoryTownsfolk)
target_compile_definitions(ihtf_tool PRIVATE IHTF_DATA_DIR="${IHTF_DATA_DIR}")

set(IHTF_TARGETS ItsHistoryTownsfolk ihtf_tests ihtf_tool)

# Optional: plan days for a real simulated town (links the sim core from Sim/).
option(IHTF_WITH_SIM "Build ihtf_simday against the sim core" OFF)
if(IHTF_WITH_SIM)
  set(IHTF_SIM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Sim")
  file(GLOB IHTF_SIM_SOURCES CONFIGURE_DEPENDS ${IHTF_SIM_DIR}/Private/*.cpp)
  add_library(ihtf_sim STATIC ${IHTF_SIM_SOURCES})
  target_include_directories(ihtf_sim PUBLIC ${IHTF_SIM_DIR}/Public PRIVATE ${IHTF_SIM_DIR}/Private)
  add_executable(ihtf_simday Tools/simday.cpp)
  target_include_directories(ihtf_simday PRIVATE Adapters)
  target_link_libraries(ihtf_simday PRIVATE ItsHistoryTownsfolk ihtf_sim)
  list(APPEND IHTF_TARGETS ihtf_sim ihtf_simday)
endif()

foreach(t ${IHTF_TARGETS})
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4 /GR- /EHs-c- /fp:precise)
    target_compile_definitions(${t} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endforeach()

enable_testing()
add_test(NAME townsfolk_tests COMMAND ihtf_tests)
