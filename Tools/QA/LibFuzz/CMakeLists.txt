# QA edge-input harness for the engine-independent studio libraries
# (It's History, a game by Apoth/TP). Owner: QA.
#
#   cmake -S Tools/QA/LibFuzz -B build-libfuzz -DCMAKE_BUILD_TYPE=Release && cmake --build build-libfuzz -j
#   ctest --test-dir build-libfuzz            # qa_libfuzz: every driver, known findings print KNOWN
#   ./build-libfuzz/qa_libfuzz_lighting --probe-known   # also run the probes that hang, crash or are UB
#
# Compiles each lib's Private/*.cpp straight from Libs/ (read-only) with the
# lib's own flags; never add_subdirectory, so the libs' own ctests are not
# registered here. QA_SANITIZE=ON adds ASan + UBSan (run with
# ASAN_OPTIONS=detect_leaks=0).
cmake_minimum_required(VERSION 3.16)
project(ItsHistoryQALibFuzz CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
get_filename_component(IH_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

option(QA_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

if(MSVC)
  add_compile_options(/W4 /fp:precise /GR- /EHs-c-)
  add_compile_definitions(_HAS_EXCEPTIONS=0)
else()
  # The libs' flags (Libs/*/CMakeLists.txt): no exceptions, no RTTI, no FMA contraction.
  add_compile_options(-Wall -Wextra -fno-exceptions -fno-rtti -ffp-contract=off)
  if(QA_SANITIZE)
    # float-cast-overflow is not in GCC's -fsanitize=undefined group; ask for it by name.
    add_compile_options(-fsanitize=address,undefined,float-cast-overflow -fno-sanitize=vptr -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined,float-cast-overflow)
    add_compile_definitions(QA_SANITIZED=1)
  endif()
endif()

# One static lib per studio lib, from its sources, with its Public (and Private) include dirs.
function(qa_lib name dir)
  file(GLOB srcs CONFIGURE_DEPENDS ${IH_ROOT}/Libs/${dir}/Private/*.cpp)
  add_library(${name} STATIC ${srcs})
  target_include_directories(${name} PUBLIC ${IH_ROOT}/Libs/${dir}/Public PRIVATE ${IH_ROOT}/Libs/${dir}/Private)
endfunction()
qa_lib(qa_audio Audio)
qa_lib(qa_cinematics Cinematics)
qa_lib(qa_lighting Lighting)
qa_lib(qa_vfx VFX)
qa_lib(qa_interiors Interiors)

function(qa_driver name src lib)
  add_executable(${name} ${src})
  target_link_libraries(${name} PRIVATE ${lib})
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(${name} PRIVATE "IH_ROOT=\"${IH_ROOT}\"")
endfunction()
qa_driver(qa_libfuzz_audio AudioFuzz.cpp qa_audio)
qa_driver(qa_libfuzz_cinematics CinematicsFuzz.cpp qa_cinematics)
qa_driver(qa_libfuzz_lighting LightingFuzz.cpp qa_lighting)
qa_driver(qa_libfuzz_vfx VfxFuzz.cpp qa_vfx)
qa_driver(qa_libfuzz_interiors InteriorsFuzz.cpp qa_interiors)

enable_testing()
add_test(NAME qa_libfuzz
         COMMAND ${CMAKE_COMMAND}
                 -DDRIVERS=$<TARGET_FILE:qa_libfuzz_audio>|$<TARGET_FILE:qa_libfuzz_cinematics>|$<TARGET_FILE:qa_libfuzz_lighting>|$<TARGET_FILE:qa_libfuzz_vfx>|$<TARGET_FILE:qa_libfuzz_interiors>
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/RunAll.cmake)
set_tests_properties(qa_libfuzz PROPERTIES TIMEOUT 60)
