cmake_minimum_required(VERSION 3.20)
project(its_history_audio CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(its_history_audio STATIC
  Private/Motif.cpp
  Private/AudioState.cpp
  Private/Director.cpp)
target_include_directories(its_history_audio PUBLIC Public)
if (MSVC)
  target_compile_options(its_history_audio PRIVATE /W4 /fp:precise /GR-)
else()
  target_compile_options(its_history_audio PRIVATE -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -ffp-contract=off)
endif()

enable_testing()
add_executable(its_history_audio_tests Tests/AudioTests.cpp)
target_link_libraries(its_history_audio_tests PRIVATE its_history_audio)
add_test(NAME audio_tests COMMAND its_history_audio_tests)
