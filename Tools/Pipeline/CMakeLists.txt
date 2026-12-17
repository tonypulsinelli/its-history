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
# Nightly package status section for STATUS.md (PIP-12).
add_test(NAME pipeline_nightly_status
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Runner/nightly_status.py --selftest)
# Monolithic link check (PIP-11): symbol clashes between libs, on tiny g++ objects.
add_test(NAME pipeline_symclash
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/symclash.py --selftest)
# Shot diff: PNG decode (all filter types), SAME/CHANGED/MISSING/NEW/SIZE, heat maps.
add_test(NAME pipeline_shotdiff
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/shotdiff.py --selftest)
# Runner loop v2 (PIP-03) under PowerShell 7, with sh scripts standing in for .bat steps.
# Skipped (with a note) where pwsh isn't installed; Slice's dry run on the PC is the Windows proof.
find_program(PWSH_EXE pwsh PATHS /opt/pwsh /opt/microsoft/powershell/7)
if(PWSH_EXE)
  add_test(NAME pipeline_ih_loop
           COMMAND ${PWSH_EXE} -NoProfile -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ih_loop.ps1)
  set_tests_properties(pipeline_ih_loop PROPERTIES ENVIRONMENT "POWERSHELL_TELEMETRY_OPTOUT=1" TIMEOUT 180)
else()
  message(STATUS "pwsh not found: skipping pipeline_ih_loop (see Tools/Pipeline/README.md)")
endif()
