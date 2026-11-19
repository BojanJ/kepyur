cmake_minimum_required(VERSION 3.22)
project(kepyur_hd CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(HDZ_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

# ---- DSP: no hardware, no file access ----
add_library(hdz_dsp INTERFACE)
target_include_directories(hdz_dsp INTERFACE dsp)

# ---- tests ----
enable_testing()
add_executable(hdz_unit tests/unit.cpp)
target_link_libraries(hdz_unit PRIVATE hdz_dsp)
target_compile_options(hdz_unit PRIVATE -O2 -Wall -Wextra -UNDEBUG)
add_test(NAME unit COMMAND hdz_unit)
