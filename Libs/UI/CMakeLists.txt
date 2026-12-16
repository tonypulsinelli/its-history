# It's History: UI presentation core (UI studio).
#
# Plain C++17 view models for the Unreal UI, under the sim core's rules: no
# engine headers, no exceptions, no RTTI, no third-party deps, deterministic.
# Builds standalone:
#   cmake -S Libs/UI -B build-ui && cmake --build build-ui -j && ctest --test-dir build-ui
#
# The view models read an ih::World, so this build compiles the simulation
# core from ../../Sim (never copied, never edited) into a private static
# library with the sim's own flags. Unreal compiles these same sources inside
# Game/Source/ItsHistoryUI (see Docs/Studios/UI.md).
cmake_minimum_required(VERSION 3.16)
project(ItsHistoryUILib CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(IH_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(IH_SIM_DIR "${IH_REPO_ROOT}/Sim")
if(NOT EXISTS "${IH_SIM_DIR}/Public/ItsHistory/Simulation.h")
  message(FATAL_ERROR "Libs/UI: simulation core not found at ${IH_SIM_DIR}")
endif()

# Same flags as the sim (root CMakeLists.txt): no exceptions, no RTTI, and no
# fused multiply-add so every compiler rounds the same way.
function(ih_ui_core_flags target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /GR- /EHs-c- /fp:precise)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()

# The simulation core, compiled here so this library builds on its own.
file(GLOB IH_UI_SIM_SOURCES CONFIGURE_DEPENDS "${IH_SIM_DIR}/Private/*.cpp")
add_library(ItsHistoryUISimCore STATIC ${IH_UI_SIM_SOURCES})
target_include_directories(ItsHistoryUISimCore PUBLIC "${IH_SIM_DIR}/Public" PRIVATE "${IH_SIM_DIR}/Private")
ih_ui_core_flags(ItsHistoryUISimCore)

# The UI view-model library.
file(GLOB IH_UI_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Private/*.cpp")
add_library(ItsHistoryUILib STATIC ${IH_UI_SOURCES})
target_include_directories(ItsHistoryUILib PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Public"
                                           PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Private")
target_link_libraries(ItsHistoryUILib PUBLIC ItsHistoryUISimCore)
ih_ui_core_flags(ItsHistoryUILib)

# Tests: the repo's dependency-free harness and the runner's scripted policies.
enable_testing()
add_executable(its_history_ui_tests
  "${IH_REPO_ROOT}/Tests/TestMain.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/Tests/UICoreTests.cpp"
  "${IH_REPO_ROOT}/Runner/Policies.cpp")
target_link_libraries(its_history_ui_tests PRIVATE ItsHistoryUILib)
target_include_directories(its_history_ui_tests PRIVATE "${IH_REPO_ROOT}/Tests" "${IH_REPO_ROOT}/Runner"
                                                        "${CMAKE_CURRENT_SOURCE_DIR}/Private"
                                                        "${IH_SIM_DIR}/Private")
# The achievement-catalog test reads the sim's sources to find every grant().
target_compile_definitions(its_history_ui_tests PRIVATE IH_REPO_DIR="${IH_REPO_ROOT}")
add_test(NAME ui_tests COMMAND its_history_ui_tests)
