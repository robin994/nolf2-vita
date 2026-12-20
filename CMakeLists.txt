# NOLF 2 for PS Vita: the nolf2src tree (src/, see src/UPSTREAM) built for
# arm-vita-eabi. Configure with the VitaSDK toolchain:
#
#   cmake -S . -B build/vita -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
#
# The platform layer, compatibility headers and build helpers live in vita/.
# Changes to src/ go inside #ifdef NOLF2SRC_VITA blocks, the retail/modern code
# kept in the #else, as upstream does for NOLF2SRC_MODERN (docs/PORT_PLAN.md).
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VITASDK})
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "")
endif()

project(nolf2vita C CXX)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(NOLF2_SRC ${CMAKE_SOURCE_DIR}/src)
set(NOLF2_VITA ${CMAKE_SOURCE_DIR}/vita)

add_subdirectory(vita)
