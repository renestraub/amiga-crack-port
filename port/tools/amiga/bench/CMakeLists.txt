# The frame-time bench of the Amiga version: vbench.cpp linked against the vAmiga core (port/scripts/vamiga.sh passes
# VAMIGA_SRC, the pinned vAmiga source in .buildtools/).
cmake_minimum_required(VERSION 3.16)
project(vbench CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)
if(NOT VAMIGA_SRC)
  message(FATAL_ERROR "VAMIGA_SRC not set (run port/scripts/vamiga.sh)")
endif()
add_subdirectory(${VAMIGA_SRC}/Core vacore)
add_executable(vbench vbench.cpp)
target_link_libraries(vbench PUBLIC VACore)
