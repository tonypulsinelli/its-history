cmake_minimum_required(VERSION 3.16)
# Character appearance and genetics for It's History (a game by Apoth/TP).
# Engine-independent C++17, built the way Unreal builds modules (no exceptions,
# no RTTI). The UE5 integration wraps this library unchanged.
project(ItsHistoryCharacters CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB IHC_SOURCES CONFIGURE_DEPENDS Private/*.cpp)
add_library(ItsHistoryCharacters STATIC ${IHC_SOURCES})
target_include_directories(ItsHistoryCharacters PUBLIC Public)

# Runtime data lives in Data/Characters (repo rule: data the game reads goes in Data/<Studio>/).
set(IHC_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Characters")



add_executable(ihc_tests Tests/CharacterTests.cpp)
target_link_libraries(ihc_tests PRIVATE ItsHistoryCharacters)
target_compile_definitions(ihc_tests PRIVATE IHC_DATA_DIR="${IHC_DATA_DIR}")

add_executable(ihc_tool Tools/main.cpp)
target_link_libraries(ihc_tool PRIVATE ItsHistoryCharacters)
target_compile_definitions(ihc_tool PRIVATE IHC_DATA_DIR="${IHC_DATA_DIR}")

foreach(t ItsHistoryCharacters ihc_tests ihc_tool)
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4 /GR- /EHs-c- /fp:precise)
    target_compile_definitions(${t} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endforeach()

enable_testing()
add_test(NAME character_tests COMMAND ihc_tests)
