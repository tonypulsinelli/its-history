cmake_minimum_required(VERSION 3.16)
# Animation routing for It's History (a game by Apoth/TP): turns sim intents
# into animation rows, gaits, height bands, crowd tiers and tasteful death
# plans. Engine-independent C++17 built the way Unreal builds modules (no
# exceptions, no RTTI). The UE5 integration wraps this library unchanged.
project(ItsHistoryAnimation CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB IHA_SOURCES CONFIGURE_DEPENDS Private/*.cpp)
add_library(ItsHistoryAnimation STATIC ${IHA_SOURCES})
target_include_directories(ItsHistoryAnimation PUBLIC Public)

# Reads Data/Characters/animations.csv and Data/Animation/*.csv from the repo root.
set(IHA_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_executable(iha_anim_tests Tests/AnimationTests.cpp)
target_link_libraries(iha_anim_tests PRIVATE ItsHistoryAnimation)
target_compile_definitions(iha_anim_tests PRIVATE IHA_REPO_ROOT="${IHA_REPO_ROOT}")

add_executable(iha_anim_tool Tools/main.cpp)
target_link_libraries(iha_anim_tool PRIVATE ItsHistoryAnimation)
target_compile_definitions(iha_anim_tool PRIVATE IHA_REPO_ROOT="${IHA_REPO_ROOT}")

foreach(t ItsHistoryAnimation iha_anim_tests iha_anim_tool)
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4 /GR- /EHs-c- /fp:precise)
    target_compile_definitions(${t} PRIVATE _HAS_EXCEPTIONS=0 _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endforeach()

enable_testing()
add_test(NAME animation_tests COMMAND iha_anim_tests)
