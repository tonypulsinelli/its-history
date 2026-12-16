# Localization tools for It's History (a game by Apoth/TP). Owner: Localization (LOC).
# Python only (standard library); this CMake file exists so .github/local-ci.sh
# runs the tests with ctest like every other Tools/<Studio>/.
cmake_minimum_required(VERSION 3.16)
project(ItsHistoryLocalization NONE)
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
enable_testing()
# The tools' own rules: text format, pseudo vectors, CSV, extraction, budgets, C++ lint (temp repos).
add_test(NAME loc_unit
         COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
# The real repo: string tables fresh vs Data/Narrative, valid, pseudo fresh,
# overflow ratchet and hard-coded string ratchet.
add_test(NAME loc_check
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/loc.py check)
