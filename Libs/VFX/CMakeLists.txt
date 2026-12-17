cmake_minimum_required(VERSION 3.20)
project(its_history_vfx CXX)

# VFX studio: weather and season particles, Echo glow, chimney smoke and the
# time-skip particle layer, as pure deterministic functions of the moment.
# Engine-independent, under the sim core's rules (see the repo CLAUDE.md).
# Unreal wraps it in Game/Source/ItsHistoryVFX.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_vfx STATIC
  Private/Math.cpp
  Private/Config.cpp
  Private/Effects.cpp)
target_include_directories(its_history_vfx PUBLIC Public)

function(ihv_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihv_flags(its_history_vfx)

enable_testing()
add_executable(its_history_vfx_tests Tests/VfxTests.cpp)
target_link_libraries(its_history_vfx_tests PRIVATE its_history_vfx)
ihv_flags(its_history_vfx_tests)
target_compile_definitions(its_history_vfx_tests PRIVATE
  IHV_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data")
add_test(NAME vfx_tests COMMAND its_history_vfx_tests)

# Tool: --dump-config (regenerates Data/VFX/vfx.json), --year (prints a year of
# particle levels for a quick read), --golden (checksum of fixed frames).
add_executable(its_history_vfx_tool Tools/VfxTool.cpp)
target_link_libraries(its_history_vfx_tool PRIVATE its_history_vfx)
ihv_flags(its_history_vfx_tool)
add_test(NAME vfx_tool_year COMMAND its_history_vfx_tool --year)
# Cross-compiler determinism: GCC, Clang and MSVC must print this exact value.
# If a deliberate change moves it, update it here and say so in the PR.
add_test(NAME vfx_golden COMMAND its_history_vfx_tool --golden)
set_tests_properties(vfx_golden PROPERTIES PASS_REGULAR_EXPRESSION "VFX golden 0e15c1303d97857c")
