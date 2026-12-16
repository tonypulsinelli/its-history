cmake_minimum_required(VERSION 3.20)
project(its_history_vehicles CXX)

# Vehicles and traffic studio (VEH): the town's cars, buses and bikes, their
# owners, age and wear across lives, parking, and traffic on Town's roads by
# the hour and the season. Engine-independent and deterministic, under the
# sim core's rules (see the repo CLAUDE.md).

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_vehicles STATIC
  Private/Json.cpp
  Private/Config.cpp
  Private/ConfigIO.cpp
  Private/Fleet.cpp
  Private/Roads.cpp
  Private/Trips.cpp
  Private/Traffic.cpp)
target_include_directories(its_history_vehicles PUBLIC Public)

function(ihv_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihv_flags(its_history_vehicles)

set(IHV_DATA "${CMAKE_CURRENT_SOURCE_DIR}/../../Data")

enable_testing()
add_executable(its_history_vehicles_fleet_tests Tests/FleetTests.cpp)
target_link_libraries(its_history_vehicles_fleet_tests PRIVATE its_history_vehicles)
ihv_flags(its_history_vehicles_fleet_tests)
target_compile_definitions(its_history_vehicles_fleet_tests PRIVATE IHV_DATA_DIR="${IHV_DATA}")
add_test(NAME vehicles_fleet_tests COMMAND its_history_vehicles_fleet_tests)

add_executable(its_history_vehicles_traffic_tests Tests/TrafficTests.cpp)
target_link_libraries(its_history_vehicles_traffic_tests PRIVATE its_history_vehicles)
ihv_flags(its_history_vehicles_traffic_tests)
target_compile_definitions(its_history_vehicles_traffic_tests PRIVATE IHV_DATA_DIR="${IHV_DATA}")
add_test(NAME vehicles_traffic_tests COMMAND its_history_vehicles_traffic_tests)

# Headless tools:
#   ihv_tool --dump-config            regenerates Data/Vehicles/vehicles.json
#   ihv_tool --fleet [--year Y]       the town's fleet as JSON (from Town's lots)
#   ihv_traffic_day [--day D]         plans and drives one played day, prints a summary + digest
add_executable(ihv_tool Tools/VehiclesTool.cpp)
target_link_libraries(ihv_tool PRIVATE its_history_vehicles)
ihv_flags(ihv_tool)
target_compile_definitions(ihv_tool PRIVATE IHV_DATA_DIR="${IHV_DATA}")

add_executable(ihv_traffic_day Tools/TrafficDay.cpp)
target_link_libraries(ihv_traffic_day PRIVATE its_history_vehicles)
ihv_flags(ihv_traffic_day)
target_compile_definitions(ihv_traffic_day PRIVATE IHV_DATA_DIR="${IHV_DATA}")
add_test(NAME vehicles_traffic_day_smoke COMMAND ihv_traffic_day --day 0 --quiet)
