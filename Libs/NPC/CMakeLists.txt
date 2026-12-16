cmake_minimum_required(VERSION 3.16)
# Townsfolk life for It's History (a game by Apoth/TP): daily routines,
# gatherings, moods, idle and walk animations, reactions to the player.
# Engine-independent C++17, built the way Unreal builds modules (no exceptions,
# no RTTI). The UE5 integration wraps this library unchanged.
project(ItsHistoryNPC CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB IHNPC_SOURCES CONFIGURE_DEPENDS Private/*.cpp)
add_library(ItsHistoryNPC STATIC ${IHNPC_SOURCES})
target_include_directories(ItsHistoryNPC PUBLIC Public)

# Runtime data lives in Data/NPC; animation ids are checked against Data/Characters.
set(IHNPC_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Data")

add_executable(ihnpc_tests Tests/NpcTests.cpp)
target_link_libraries(ihnpc_tests PRIVATE ItsHistoryNPC)
target_include_directories(ihnpc_tests PRIVATE Tools)
target_compile_definitions(ihnpc_tests PRIVATE IHNPC_DATA_DIR="${IHNPC_DATA_DIR}")

add_executable(ihnpc_tool Tools/main.cpp)
target_link_libraries(ihnpc_tool PRIVATE ItsHistoryNPC)
target_compile_definitions(ihnpc_tool PRIVATE IHNPC_DATA_DIR="${IHNPC_DATA_DIR}")

set(IHNPC_TARGETS ItsHistoryNPC ihnpc_tests ihnpc_tool)

# Optional: plan days for a real simulated town (links the sim core from Sim/).
option(IHNPC_WITH_SIM "Build ihnpc_simday against the sim core" OFF)
if(IHNPC_WITH_SIM)
  set(IHNPC_SIM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Sim")
  file(GLOB IHNPC_SIM_SOURCES CONFIGURE_DEPENDS ${IHNPC_SIM_DIR}/Private/*.cpp)
  add_library(ihnpc_sim STATIC ${IHNPC_SIM_SOURCES})
  target_include_directories(ihnpc_sim PUBLIC ${IHNPC_SIM_DIR}/Public PRIVATE ${IHNPC_SIM_DIR}/Private)
  add_executable(ihnpc_simday Tools/simday.cpp)
  target_include_directories(ihnpc_simday PRIVATE Adapters)
  target_link_libraries(ihnpc_simday PRIVATE ItsHistoryNPC ihnpc_sim)
  target_compile_definitions(ihnpc_simday PRIVATE IHNPC_DATA_DIR="${IHNPC_DATA_DIR}")
  list(APPEND IHNPC_TARGETS ihnpc_sim ihnpc_simday)
endif()

foreach(t ${IHNPC_TARGETS})
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4 /GR- /EHs-c- /fp:precise)
    target_compile_definitions(${t} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endforeach()

enable_testing()
add_test(NAME npc_tests COMMAND ihnpc_tests)
