cmake_minimum_required(VERSION 3.20)
project(its_history_world CXX)
# World art's runtime rules for It's History (a game by Apoth/TP). Owner: World art (WLD).
# Street dressing (WLD-10): which kit props stand at a town state.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_world STATIC Private/Dressing.cpp)
target_include_directories(its_history_world PUBLIC Public PRIVATE Private)

# The sim's flags, on the library and everything linked with it.
function(ihw_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihw_flags(its_history_world)

set(IHW_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Data/World")

enable_testing()
add_executable(its_history_world_tests Tests/WorldTests.cpp)
target_link_libraries(its_history_world_tests PRIVATE its_history_world)
ihw_flags(its_history_world_tests)
target_compile_definitions(its_history_world_tests PRIVATE "IHW_DATA_DIR=\"${IHW_DATA_DIR}\"")
add_test(NAME world_tests COMMAND its_history_world_tests)

# The shipped runtime file is what dressgen makes from today's town and rules.
find_package(Python3 COMPONENTS Interpreter QUIET)
if (Python3_Interpreter_FOUND)
  add_test(NAME world_dressing_current
           COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/../../SourceArt/World/Tools/dressgen.py" --check-runtime)
endif()
