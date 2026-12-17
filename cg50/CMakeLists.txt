# Wanderyn on the fx-CG50: the demo add-in. Configure and build with the fxSDK:
#
#   fxsdk build-cg        -> build-cg/Wanderyn.g3a
#
# It needs the fxSDK, sh-elf-gcc (with C++) and gint, all from GiteaPC (see README.md), and
# python3 with numpy and Pillow for the map converter. The renderer is the GBA spike's
# (../gba/src), unchanged: integer only, so the calculator draws the GBA's pixels.

cmake_minimum_required(VERSION 3.15)
project(WanderynCG LANGUAGES C CXX ASM)

include(GenerateG3A)
find_package(Gint 2.9 REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(GBA ${CMAKE_CURRENT_SOURCE_DIR}/../gba)
set(MAP_BSP ${CMAKE_CURRENT_SOURCE_DIR}/../assets/maps/cathedral.bsp CACHE FILEPATH "The map")
set(MAP_WAD ${CMAKE_CURRENT_SOURCE_DIR}/../assets/maps/textures.wad CACHE FILEPATH "Its textures")
set(MAP_BLOB ${CMAKE_CURRENT_BINARY_DIR}/map_be.bin)
set(TABLES ${CMAKE_CURRENT_BINARY_DIR}/tables.h)

# The sine and reciprocal tables the renderer reads (tables.h).
add_custom_command(OUTPUT ${TABLES}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/gen_tables.py ${TABLES}
  DEPENDS ${GBA}/tools/gen_tables.py)

# The map, big-endian: the SH4 runs add-ins big-endian and the renderer reads the blob in place.
add_custom_command(OUTPUT ${MAP_BLOB}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/convert.py ${MAP_BSP} ${MAP_WAD} --big-endian -o ${MAP_BLOB}
  DEPENDS ${GBA}/tools/convert.py ${GBA}/tools/ground.py ${MAP_BSP} ${MAP_WAD})

configure_file(src/mapdata.S.in ${CMAKE_CURRENT_BINARY_DIR}/mapdata.S @ONLY)
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/mapdata.S PROPERTIES OBJECT_DEPENDS ${MAP_BLOB})

set(SOURCES
  src/demo.cpp
  src/platform_gint.cpp
  ${GBA}/src/render.cpp
  ${GBA}/src/ground.cpp
  ${GBA}/src/hud.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/mapdata.S
  ${TABLES}
)

add_executable(wanderyn ${SOURCES})
target_include_directories(wanderyn PRIVATE src ${GBA}/src ${CMAKE_CURRENT_BINARY_DIR})
# -O2, not the template's -Os: the renderer is the hot path. No exceptions, RTTI or guarded
# statics, as on the GBA: nothing here needs libstdc++.
target_compile_options(wanderyn PRIVATE -Wall -Wextra -Wno-unused-parameter -O2 -g
  $<$<COMPILE_LANGUAGE:CXX>:-std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics>)
target_link_libraries(wanderyn Gint::Gint)

if("${FXSDK_PLATFORM_LONG}" STREQUAL fxCG50)
  generate_g3a(TARGET wanderyn OUTPUT "Wanderyn.g3a"
    NAME "Wanderyn" ICONS assets-cg/icon-uns.png assets-cg/icon-sel.png)
else()
  message(FATAL_ERROR "This add-in is for the fx-CG50: build it with `fxsdk build-cg`")
endif()
