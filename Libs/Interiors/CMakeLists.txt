cmake_minimum_required(VERSION 3.20)
project(its_history_interiors CXX)
# House interiors and set dressing for It's History (a game by Apoth/TP). Owner: Interiors (INT).

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_interiors STATIC
  Private/Data.cpp
  Private/Dress.cpp
  Private/Exterior.cpp
  Private/RoomLight.cpp
  Private/Runtime.cpp
  Private/Workplaces.cpp)
target_include_directories(its_history_interiors PUBLIC Public PRIVATE Private)

# The sim's flags, on the library and everything linked with it.
function(ihi_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihi_flags(its_history_interiors)

set(IHI_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Interiors")

enable_testing()
add_executable(its_history_interiors_tests Tests/InteriorsTests.cpp)
target_link_libraries(its_history_interiors_tests PRIVATE its_history_interiors)
target_include_directories(its_history_interiors_tests PRIVATE Tools)
ihi_flags(its_history_interiors_tests)
target_compile_definitions(its_history_interiors_tests PRIVATE "IHI_DATA_DIR=\"${IHI_DATA_DIR}\"")
add_test(NAME interiors_tests COMMAND its_history_interiors_tests)

# Runtime.h and Workplaces.h: what the Unreal module (INT-03, INT-06) needs to show a dressed
# building (lamps, mesh poses, which recipe, a workplace's tags and opening hours).
add_executable(its_history_interiors_runtime_tests Tests/RuntimeTests.cpp)
target_link_libraries(its_history_interiors_runtime_tests PRIVATE its_history_interiors)
target_include_directories(its_history_interiors_runtime_tests PRIVATE Tools)
ihi_flags(its_history_interiors_runtime_tests)
target_compile_definitions(its_history_interiors_runtime_tests PRIVATE "IHI_DATA_DIR=\"${IHI_DATA_DIR}\"")
add_test(NAME interiors_runtime_tests COMMAND its_history_interiors_runtime_tests)

# RoomLight.h (INT-07): what the Unreal module asks Lighting's room model (rooms and windows,
# room kinds, who is in and asleep, upkeep). Cross-checks Data/NPC bedtimes and Lighting's room kinds.
add_executable(its_history_interiors_roomlight_tests Tests/RoomLightTests.cpp)
target_link_libraries(its_history_interiors_roomlight_tests PRIVATE its_history_interiors)
ihi_flags(its_history_interiors_roomlight_tests)
target_compile_definitions(its_history_interiors_roomlight_tests PRIVATE "IHI_DATA_DIR=\"${IHI_DATA_DIR}\"")
add_test(NAME interiors_roomlight_tests COMMAND its_history_interiors_roomlight_tests)

# Exterior.h (INT-08): doors.csv, porch light spots, the front's facing and window glow writes.
add_executable(its_history_interiors_exterior_tests Tests/ExteriorTests.cpp)
target_link_libraries(its_history_interiors_exterior_tests PRIVATE its_history_interiors)
ihi_flags(its_history_interiors_exterior_tests)
target_compile_definitions(its_history_interiors_exterior_tests PRIVATE "IHI_DATA_DIR=\"${IHI_DATA_DIR}\"")
add_test(NAME interiors_exterior_tests COMMAND its_history_interiors_exterior_tests)

# Reads a run: the three INT-01 looks, and checks the JSON Unreal reads is current.
add_executable(its_history_interiors_dress Tools/DressHouse.cpp)
target_link_libraries(its_history_interiors_dress PRIVATE its_history_interiors)
ihi_flags(its_history_interiors_dress)
target_compile_definitions(its_history_interiors_dress PRIVATE "IHI_DATA_DIR=\"${IHI_DATA_DIR}\"")
add_test(NAME interiors_proof_current COMMAND its_history_interiors_dress --check "${IHI_DATA_DIR}/proof")

# The Unreal blockout script's pure helpers (SourceArt/Interiors/Editor), when Python is here.
find_package(Python3 COMPONENTS Interpreter QUIET)
if (Python3_Interpreter_FOUND)
  add_test(NAME interiors_blockout_py
           COMMAND ${Python3_EXECUTABLE} -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/../../SourceArt/Interiors/Tools/tests")
endif()
