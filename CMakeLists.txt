# FxSound Linux build (work in progress: see PORT_LINUX_TASKS.txt).
# The Windows build uses the Visual Studio solution in fxsound/Project and ignores this file.
#
#   cmake -S . -B build && cmake --build build -j
#
# Builds the DSP engine (dsp/), the PipeWire audio backend (audiopassthru/) and their test tools.
cmake_minimum_required(VERSION 3.16)
project(fxsound_linux LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_subdirectory(dsp)
add_subdirectory(audiopassthru)
