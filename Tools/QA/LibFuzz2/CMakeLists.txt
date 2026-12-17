# QA LibFuzz2 for It's History (a game by Apoth/TP). Owner: QA studio.
# Standalone: cmake -S Tools/QA/LibFuzz2 -B build-qa-lf2 -DCMAKE_BUILD_TYPE=Release && cmake --build build-qa-lf2 -j
#
# Deterministic edge-input drivers for Libs/Gameplay, Libs/NPC, Libs/Build,
# Libs/UI and Libs/Animation. Each library's Private/*.cpp is compiled here
# with its Public include dir (read-only, never add_subdirectory, so the
# libraries' own ctests are not registered twice). Libs/UI and the NPC
# adapter need the sim core, which is compiled from ../../../Sim the way
# Tools/QA does. Flags mirror the libraries': no exceptions, no RTTI,
# -ffp-contract=off. -DQA_SANITIZE=ON adds ASan+UBSan (run with
# ASAN_OPTIONS=detect_leaks=0).
cmake_minimum_required(VERSION 3.16)
project(ItsHistoryQALibFuzz2 CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
get_filename_component(IH_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

option(QA_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(MSVC)
  add_compile_options(/fp:precise /GR- /EHs-c-)
  add_compile_definitions(_HAS_EXCEPTIONS=0 _CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-ffp-contract=off -fno-exceptions -fno-rtti)
  if(QA_SANITIZE)
    # float-cast-overflow: int(NaN) and int(1e300) are UB the default UBSan set misses.
    add_compile_options(-fsanitize=address,undefined,float-cast-overflow -fno-sanitize=vptr -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined,float-cast-overflow)
    add_compile_definitions(QA_SANITIZED=1)
  endif()
endif()

function(qa_lf2_lib name dir)
  file(GLOB srcs CONFIGURE_DEPENDS ${IH_ROOT}/${dir}/Private/*.cpp)
  add_library(${name} STATIC ${srcs})
  target_include_directories(${name} PUBLIC ${IH_ROOT}/${dir}/Public PRIVATE ${IH_ROOT}/${dir}/Private)
endfunction()

qa_lf2_lib(qa_lf2_sim Sim)
qa_lf2_lib(qa_lf2_gameplay Libs/Gameplay)
qa_lf2_lib(qa_lf2_npc Libs/NPC)
qa_lf2_lib(qa_lf2_build Libs/Build)
qa_lf2_lib(qa_lf2_animation Libs/Animation)
qa_lf2_lib(qa_lf2_loc Libs/Localization)
qa_lf2_lib(qa_lf2_ui Libs/UI)
# UI-28: Libs/UI formats through Libs/Localization and loads its English from Libs/UI/Strings.
target_link_libraries(qa_lf2_ui PUBLIC qa_lf2_sim qa_lf2_build qa_lf2_loc)
target_compile_definitions(qa_lf2_ui PRIVATE IH_UI_STRINGS_DIR="${IH_ROOT}/Libs/UI/Strings")

add_executable(qa_libfuzz2
  Source/main.cpp Source/Common.cpp
  Source/GameplayFuzz.cpp Source/NpcFuzz.cpp Source/BuildFuzz.cpp Source/UiFuzz.cpp Source/AnimationFuzz.cpp
  ${IH_ROOT}/Runner/Policies.cpp)
target_include_directories(qa_libfuzz2 PRIVATE Source ${IH_ROOT}/Runner
                           ${IH_ROOT}/Libs/NPC/Adapters ${IH_ROOT}/Libs/NPC/Tools)
target_link_libraries(qa_libfuzz2 PRIVATE qa_lf2_gameplay qa_lf2_npc qa_lf2_animation qa_lf2_ui)
target_compile_definitions(qa_libfuzz2 PRIVATE QA_REPO_DIR="${IH_ROOT}")
if(NOT MSVC)
  target_compile_options(qa_libfuzz2 PRIVATE -Wall -Wextra)
endif()

enable_testing()
# Every driver at scale 1. FAIL (new problem) fails the test; KNOWN lines are
# filed findings and keep it green.
add_test(NAME qa_libfuzz2 COMMAND qa_libfuzz2 --lib all --seed 1 --scale 1)
set_tests_properties(qa_libfuzz2 PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0" TIMEOUT 600)
