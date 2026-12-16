# Pipeline tools for It's History (a game by Apoth/TP). Owner: Pipeline (PIP).
# Python only (standard library); this CMake file exists so .github/local-ci.sh
# runs the tests with ctest like every other Tools/<Studio>/.
cmake_minimum_required(VERSION 3.16)
project(ItsHistoryPipeline NONE)
find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
enable_testing()
# The validator's own rules, on throwaway git repos.
add_test(NAME pipeline_unit
         COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_CURRENT_SOURCE_DIR}/tests)
# The real repo: licences, LFS, junk, Unreal paths, data files, credit.
add_test(NAME pipeline_assets
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/validate_assets.py
                 --json ${CMAKE_CURRENT_BINARY_DIR}/assets.json)
# The packaged-build summariser on a recorded UAT log.
add_test(NAME pipeline_package_summary
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Runner/package_report.py
                 --selftest)
# Shot diff: PNG decode (all filter types), SAME/CHANGED/MISSING/NEW/SIZE, heat maps.
add_test(NAME pipeline_shotdiff
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/shotdiff.py --selftest)
