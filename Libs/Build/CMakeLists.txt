cmake_minimum_required(VERSION 3.20)
project(its_history_build CXX)
# Build and buy mode rules for It's History (a game by Apoth/TP). Owner: Build (BLD).

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_build STATIC
  Private/Catalog.cpp
  Private/Edit.cpp
  Private/Geometry.cpp
  Private/History.cpp
  Private/Plan.cpp
  Private/Text.cpp)
target_include_directories(its_history_build PUBLIC Public PRIVATE Private)
if (MSVC)
  target_compile_options(its_history_build PRIVATE /W4 /fp:precise /GR- /EHs-c-)
  target_compile_definitions(its_history_build PRIVATE _HAS_EXCEPTIONS=0)
else()
  target_compile_options(its_history_build PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
endif()

set(IHB_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Build")

enable_testing()
add_executable(its_history_build_tests Tests/BuildTests.cpp)
target_link_libraries(its_history_build_tests PRIVATE its_history_build)
target_compile_definitions(its_history_build_tests PRIVATE "IHB_DATA_DIR=\"${IHB_DATA_DIR}\"")
add_test(NAME build_tests COMMAND its_history_build_tests)

# Reads a run: builds onto a house over three lives and prints what survives.
add_executable(its_history_build_story Tools/BuildStory.cpp)
target_link_libraries(its_history_build_story PRIVATE its_history_build)
target_compile_definitions(its_history_build_story PRIVATE "IHB_DATA_DIR=\"${IHB_DATA_DIR}\"")
add_test(NAME build_story COMMAND its_history_build_story)
