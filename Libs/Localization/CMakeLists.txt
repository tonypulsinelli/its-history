cmake_minimum_required(VERSION 3.20)
project(its_history_localization CXX)

# Localization studio (LOC): CLDR plural rules, the UE FText::Format subset our
# string tables use, pseudo-localization, length checks and the string-table
# CSV. Engine-independent and deterministic, under the sim core's rules (see
# the repo CLAUDE.md). It's History, a game by Apoth/TP.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_localization STATIC
  Private/Plural.cpp
  Private/Parse.cpp
  Private/Format.cpp
  Private/Measure.cpp
  Private/Pseudo.cpp
  Private/StringTable.cpp
  Private/Translation.cpp
  Private/Glossary.cpp)
target_include_directories(its_history_localization PUBLIC Public)

function(ihloc_flags target)
  if (MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8 /fp:precise /GR- /EHs-c-)
    target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -ffp-contract=off)
  endif()
endfunction()
ihloc_flags(its_history_localization)

enable_testing()
add_executable(its_history_localization_tests Tests/LocalizationTests.cpp)
target_link_libraries(its_history_localization_tests PRIVATE its_history_localization)
target_include_directories(its_history_localization_tests PRIVATE Private)  # MiniJson.h
ihloc_flags(its_history_localization_tests)
target_compile_definitions(its_history_localization_tests PRIVATE
  IHLOC_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Localization")
add_test(NAME localization_tests COMMAND its_history_localization_tests)

# Small CLI: format <pattern> name=value... [--culture xx] | pseudo <pattern> |
# validate <csv>... | check-translations <StringTablesDir> <TranslationsDir> [--glossary <file>]
add_executable(its_history_loc_cli Tools/LocCli.cpp)
target_link_libraries(its_history_loc_cli PRIVATE its_history_localization)
ihloc_flags(its_history_loc_cli)
# LOC-05a: every committed translation must pass (passes with no culture folders),
# including the glossary (doNotTranslate terms verbatim) and MaxChars.
add_test(NAME check_translations
  COMMAND its_history_loc_cli check-translations
          ${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Localization/StringTables
          ${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Localization/Translations
          --glossary ${CMAKE_CURRENT_SOURCE_DIR}/../../Data/Localization/glossary.json)
