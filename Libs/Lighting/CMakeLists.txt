cmake_minimum_required(VERSION 3.20)
project(its_history_lighting CXX)

# Lighting and weather studio (LGT): sun path per season, the light script,
# each played day's weather, wet and snowy ground. Engine-independent and
# deterministic, under the sim core's rules (see the repo CLAUDE.md).

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_lighting STATIC
  Private/Json.cpp
  Private/Config.cpp
  Private/Lighting.cpp
  Private/Interior.cpp
  Private/NightLights.cpp
  Private/LifeGrades.cpp
  Private/Water.cpp)
target_include_directories(its_history_lighting PUBLIC Public)

function(ihl_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihl_flags(its_history_lighting)

enable_testing()
add_executable(its_history_lighting_tests Tests/LightingTests.cpp)
target_link_libraries(its_history_lighting_tests PRIVATE its_history_lighting)
ihl_flags(its_history_lighting_tests)
target_compile_definitions(its_history_lighting_tests PRIVATE
  IHL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Lighting")
add_test(NAME lighting_tests COMMAND its_history_lighting_tests)
add_executable(its_history_water_tests Tests/WaterTests.cpp)
target_link_libraries(its_history_water_tests PRIVATE its_history_lighting)
ihl_flags(its_history_water_tests)
target_compile_definitions(its_history_water_tests PRIVATE
  IHL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Lighting")
add_test(NAME water_tests COMMAND its_history_water_tests)

# LGT-08 indoor light.
add_executable(its_history_lighting_interior_tests Tests/InteriorTests.cpp)
target_link_libraries(its_history_lighting_interior_tests PRIVATE its_history_lighting)
ihl_flags(its_history_lighting_interior_tests)
target_compile_definitions(its_history_lighting_interior_tests PRIVATE
  IHL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Lighting")
add_test(NAME lighting_interior_tests COMMAND its_history_lighting_interior_tests)

# LGT-16 per-life grades (reads World art's Data/World/grades.json).
add_executable(its_history_life_grade_tests Tests/LifeGradeTests.cpp)
target_link_libraries(its_history_life_grade_tests PRIVATE its_history_lighting)
ihl_flags(its_history_life_grade_tests)
target_compile_definitions(its_history_life_grade_tests PRIVATE
  IHL_WORLD_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/World")
add_test(NAME life_grade_tests COMMAND its_history_life_grade_tests)

# Headless tool: --dump-config (regenerates Data/Lighting/lighting.json),
# --script (the light script table as JSON, for the look-dev page),
# --calendar N (a run of played days' weather), --shots (LGT-01 shot hours).
add_executable(its_history_lighting_proto Tools/LightingProto.cpp)
target_link_libraries(its_history_lighting_proto PRIVATE its_history_lighting)
ihl_flags(its_history_lighting_proto)

# LGT-08: --dump-interior (regenerates Data/Lighting/interior.json), --interior (one room, hour by hour).
add_executable(its_history_lighting_interior_proto Tools/InteriorProto.cpp)
target_link_libraries(its_history_lighting_interior_proto PRIVATE its_history_lighting)
ihl_flags(its_history_lighting_interior_proto)

# LGT-05 water: --dump-config (regenerates Data/Lighting/water.json), --day D (the Falls hour by hour).
add_executable(its_history_water_proto Tools/WaterProto.cpp)
target_link_libraries(its_history_water_proto PRIVATE its_history_lighting)
ihl_flags(its_history_water_proto)

# LGT-06 night lights: street lamps and houses from the street.
add_executable(its_history_nightlights_tests Tests/NightLightsTests.cpp)
target_link_libraries(its_history_nightlights_tests PRIVATE its_history_lighting)
ihl_flags(its_history_nightlights_tests)
target_compile_definitions(its_history_nightlights_tests PRIVATE
  IHL_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Lighting")
add_test(NAME nightlights_tests COMMAND its_history_nightlights_tests)
# --dump-config (regenerates Data/Lighting/nightlights.json), --evening (lamps and houses hour by hour).
add_executable(its_history_nightlights_proto Tools/NightLightsProto.cpp)
target_link_libraries(its_history_nightlights_proto PRIVATE its_history_lighting)
ihl_flags(its_history_nightlights_proto)
