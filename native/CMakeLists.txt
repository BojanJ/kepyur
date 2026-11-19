cmake_minimum_required(VERSION 3.22)
project(kepyur_hd CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(HDZ_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

# ---- DSP: no hardware, no file access ----
set(HDZ_DSP_SOURCES dsp/tables.cpp dsp/blocks.cpp dsp/resample.cpp)
add_library(hdz_dsp STATIC ${HDZ_DSP_SOURCES})
target_include_directories(hdz_dsp PUBLIC dsp)
target_compile_options(hdz_dsp PRIVATE -O3 -Wall -Wextra)

# ---- desktop tools ----
add_executable(hdz_replay tools/hdz_replay.cpp)
target_link_libraries(hdz_replay PRIVATE hdz_dsp)
target_compile_options(hdz_replay PRIVATE -O2 -Wall -Wextra)

# ---- tests ----
enable_testing()
option(HDZ_SANITIZE "Build hdz_unit (with its own copy of the dsp code) under AddressSanitizer + UBSan" ON)
add_executable(hdz_unit tests/unit.cpp ${HDZ_DSP_SOURCES})
target_include_directories(hdz_unit PRIVATE dsp)
target_compile_options(hdz_unit PRIVATE -O1 -g -Wall -Wextra -UNDEBUG)
if(HDZ_SANITIZE)
  target_compile_options(hdz_unit PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  target_link_options(hdz_unit PRIVATE -fsanitize=address,undefined)
endif()
add_test(NAME unit COMMAND hdz_unit)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME blocks_coef COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_blocks.py coef ${CMAKE_BINARY_DIR}/hdz_replay)
add_test(NAME blocks_rgb COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_blocks.py rgb ${CMAKE_BINARY_DIR}/hdz_replay)
