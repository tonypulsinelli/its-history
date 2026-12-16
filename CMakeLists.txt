cmake_minimum_required(VERSION 3.16)
project(ItsHistory CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Same floating-point rounding everywhere, for every target (the runner's
# scripted policies feed decisions back into the sim too).
if(MSVC)
  add_compile_options(/fp:precise)
else()
  add_compile_options(-ffp-contract=off)
endif()

# The core is built the way Unreal builds modules: no exceptions, no RTTI.
file(GLOB SIM_SOURCES CONFIGURE_DEPENDS Sim/Private/*.cpp)
add_library(ItsHistorySim STATIC ${SIM_SOURCES})
target_include_directories(ItsHistorySim PUBLIC Sim/Public PRIVATE Sim/Private)
if(MSVC)
  target_compile_options(ItsHistorySim PRIVATE /W4 /GR- /EHs-c- /fp:precise)
  target_compile_definitions(ItsHistorySim PRIVATE _HAS_EXCEPTIONS=0)
else()
  # -ffp-contract=off: no fused multiply-add, so every compiler rounds the same way.
  target_compile_options(ItsHistorySim PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
endif()

# The runner can plug the character library into the sim's likeness hook
# (--likeness). Only the runner links it: Sim/ never depends on Libs/.
add_subdirectory(Libs/Characters EXCLUDE_FROM_ALL)

add_executable(its_history_runner Runner/main.cpp Runner/Policies.cpp)
target_link_libraries(its_history_runner PRIVATE ItsHistorySim ItsHistoryCharacters)

enable_testing()
add_executable(its_history_tests Tests/TestMain.cpp Tests/SimTests.cpp Runner/Policies.cpp)
target_link_libraries(its_history_tests PRIVATE ItsHistorySim)
target_include_directories(its_history_tests PRIVATE Sim/Private Runner)
target_compile_definitions(its_history_tests PRIVATE IH_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME sim_tests COMMAND its_history_tests)
# Libs/Characters registers character_tests (ihc_tests) but is EXCLUDE_FROM_ALL:
# build it with the sim tests so a root ctest runs it instead of "Not Run".
if(TARGET ihc_tests)
  add_dependencies(its_history_tests ihc_tests)
endif()

# MSVC only: compile the public headers as an importing DLL module would, so
# inconsistent IH_API linkage (C4273) breaks CI rather than the Unreal build.
if(MSVC)
  add_library(ih_api_linkage_check OBJECT Tests/ApiCheck/ApiLinkage.cpp)
  target_include_directories(ih_api_linkage_check PRIVATE Sim/Public)
  target_compile_definitions(ih_api_linkage_check PRIVATE "IH_API=__declspec(dllimport)")
  target_compile_options(ih_api_linkage_check PRIVATE /W4 /we4273 /GR- /EHs-c-)
  add_dependencies(its_history_tests ih_api_linkage_check)
endif()
