# QA and playtest tools for It's History (a game by Apoth/TP).
# Standalone: cmake -S Tools/QA -B build-qa && cmake --build build-qa -j
# Builds the sim core from ../../Sim exactly as the root build does, plus the
# studio's runner policies, and links them into qa_playtest.
cmake_minimum_required(VERSION 3.16)
project(ItsHistoryQA CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
get_filename_component(IH_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

option(QA_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(MSVC)
  add_compile_options(/fp:precise)
else()
  add_compile_options(-ffp-contract=off)
  if(QA_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize=vptr -fno-omit-frame-pointer -g)
    # vptr checks misfire when RTTI and -fno-rtti code share objects (the sim is built without RTTI).
    add_link_options(-fsanitize=address,undefined)
    add_compile_definitions(QA_SANITIZED=1)
  endif()
endif()

file(GLOB QA_SIM_SOURCES CONFIGURE_DEPENDS ${IH_ROOT}/Sim/Private/*.cpp)
add_library(qa_sim STATIC ${QA_SIM_SOURCES})
target_include_directories(qa_sim PUBLIC ${IH_ROOT}/Sim/Public PRIVATE ${IH_ROOT}/Sim/Private)
if(MSVC)
  target_compile_options(qa_sim PRIVATE /GR- /EHs-c-)
  target_compile_definitions(qa_sim PRIVATE _HAS_EXCEPTIONS=0)
else()
  target_compile_options(qa_sim PRIVATE -fno-exceptions -fno-rtti)
endif()

# The character library, for the sim's likeness hook (Family Resemblance), as
# the runner uses it. Only qa_playtest links it.
# Libs/Characters (the likeness hook), compiled here rather than through
# add_subdirectory so its own ctest (character_tests) isn't registered in QA's
# build; local-ci runs that test in Libs/Characters' own build.
file(GLOB QA_CHARACTERS_SOURCES CONFIGURE_DEPENDS ${IH_ROOT}/Libs/Characters/Private/*.cpp)
add_library(ItsHistoryCharacters STATIC ${QA_CHARACTERS_SOURCES})
target_include_directories(ItsHistoryCharacters PUBLIC ${IH_ROOT}/Libs/Characters/Public)
if(MSVC)
  target_compile_options(ItsHistoryCharacters PRIVATE /GR- /EHs-c- /fp:precise)
  target_compile_definitions(ItsHistoryCharacters PRIVATE _HAS_EXCEPTIONS=0)
else()
  target_compile_options(ItsHistoryCharacters PRIVATE -fno-exceptions -fno-rtti -ffp-contract=off)
endif()

add_executable(qa_playtest
  Source/main.cpp Source/Playthrough.cpp Source/Invariants.cpp Source/Probes.cpp Source/QaPolicies.cpp
  ${IH_ROOT}/Runner/Policies.cpp)
target_include_directories(qa_playtest PRIVATE Source ${IH_ROOT}/Runner)
target_link_libraries(qa_playtest PRIVATE qa_sim ItsHistoryCharacters)
target_compile_definitions(qa_playtest PRIVATE QA_REPO_DIR="${IH_ROOT}")
if(NOT MSVC)
  target_compile_options(qa_playtest PRIVATE -Wall -Wextra)
endif()

enable_testing()
# Smoke: probes plus every policy on two seeds, short runs. Non-zero exit on a
# crash or a determinism mismatch.
add_test(NAME qa_smoke COMMAND qa_playtest --seeds 1-2 --policies all --lives 3 --max-years 300
         --determinism 1 --jobs 4 --out ${CMAKE_CURRENT_BINARY_DIR}/qa-smoke)
# The invariant checker itself must catch a deliberately broken world.
add_test(NAME qa_selftest COMMAND qa_playtest --selftest)
