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
set(EXTERN ${CMAKE_CURRENT_SOURCE_DIR}/../extern)
set(TABLES ${CMAKE_CURRENT_BINARY_DIR}/tables.h)

# The sine and reciprocal tables the renderer reads (tables.h).
add_custom_command(OUTPUT ${TABLES}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/gen_tables.py ${TABLES}
  DEPENDS ${GBA}/tools/gen_tables.py)

# The maps and their collision hulls, big-endian: the SH4 runs add-ins big-endian and the renderer
# reads a blob in place. cg50/Makefile converts them (`make maps-be`), with the settings the GBA
# build uses (gba/maps.mk), so they are written down once; make itself decides what is stale.
find_program(GNU_MAKE NAMES make gmake REQUIRED)
set(MAPS ${CMAKE_CURRENT_SOURCE_DIR}/build)
set(ISLAND_BLOB ${MAPS}/island_be.bin)
set(ISLAND_HULLS ${MAPS}/island_hulls_be.bin)
set(CATHEDRAL_BLOB ${MAPS}/cathedral_be.bin)
set(CATHEDRAL_HULLS ${MAPS}/cathedral_hulls_be.bin)
add_custom_target(maps ALL
  COMMAND ${GNU_MAKE} -C ${CMAKE_CURRENT_SOURCE_DIR} maps-be PYTHON=${Python3_EXECUTABLE}
  BYPRODUCTS ${ISLAND_BLOB} ${ISLAND_HULLS} ${CATHEDRAL_BLOB} ${CATHEDRAL_HULLS}
  COMMENT "Converting the maps (cg50/Makefile maps-be)")

configure_file(src/mapdata.S.in ${CMAKE_CURRENT_BINARY_DIR}/mapdata.S @ONLY)
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/mapdata.S PROPERTIES
  OBJECT_DEPENDS "${ISLAND_BLOB};${ISLAND_HULLS};${CATHEDRAL_BLOB};${CATHEDRAL_HULLS}")

set(SOURCES
  src/demo.cpp
  src/walk.cpp
  src/platform_gint.cpp
  ${GBA}/src/render.cpp
  ${GBA}/src/ground.cpp
  ${GBA}/src/hud.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/mapdata.S
  ${TABLES}
)

add_executable(wanderyn ${SOURCES})
add_dependencies(wanderyn maps)
# The walk's physics: hop (hop::lite), hop-godot's BSP and heightfield traces, and pmove-godot's
# player move, all header only (the git submodules under extern/).
target_include_directories(wanderyn PRIVATE src ${GBA}/src ${CMAKE_CURRENT_BINARY_DIR}
  ${EXTERN}/hop-godot/extern/hop/include ${EXTERN}/hop-godot/src ${EXTERN}/pmove-godot/src)
# -O2, not the template's -Os: the renderer is the hot path. No exceptions, RTTI or guarded
# statics, as on the GBA: hop and pmove need libstdc++'s headers (sh-elf-gcc builds them once fxlibc
# is in), but none of its code.
target_compile_options(wanderyn PRIVATE -Wall -Wextra -Wno-unused-parameter -O2 -g
  $<$<COMPILE_LANGUAGE:CXX>:-std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics>)
# Depth between the buildings and the ground (gba/src/render.h), and the ground smoothed
# (gba/src/ground.cpp): the calculator has the RAM and the time.
target_compile_definitions(wanderyn PRIVATE RENDER_DEPTH GROUND_SMOOTH)
target_link_libraries(wanderyn Gint::Gint)

if("${FXSDK_PLATFORM_LONG}" STREQUAL fxCG50)
  generate_g3a(TARGET wanderyn OUTPUT "Wanderyn.g3a"
    NAME "Wanderyn" ICONS assets-cg/icon-uns.png assets-cg/icon-sel.png)
else()
  message(FATAL_ERROR "This add-in is for the fx-CG50: build it with `fxsdk build-cg`")
endif()
