# Wanderyn on the fx-CG50: the demo add-in. Configure and build with the fxSDK:
#
#   fxsdk build-cg        -> build-cg/Wanderyn.g3a
#
# It needs the fxSDK, sh-elf-gcc (with C++) and gint, all from GiteaPC (see README.md), and
# python3 with numpy and Pillow for the map converter. The engine is the one the GBA build uses
# (../extern/lite-godot): integer only, so the calculator draws the GBA's pixels.

cmake_minimum_required(VERSION 3.15)
project(WanderynCG LANGUAGES C CXX ASM)

include(GenerateG3A)
find_package(Gint 2.9 REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

# The fxSDK's stable release compiles with -ffreestanding, under which GCC 14's libstdc++ refuses
# <cmath> and <vector>. Its dev branch has dropped it for -fno-builtin; do the same here, so the
# add-in builds with either.
get_directory_property(FXSDK_OPTIONS COMPILE_OPTIONS)
list(TRANSFORM FXSDK_OPTIONS REPLACE "^-ffreestanding$" "-fno-builtin")
list(REMOVE_DUPLICATES FXSDK_OPTIONS)
set_directory_properties(PROPERTIES COMPILE_OPTIONS "${FXSDK_OPTIONS}")

set(NATIVE ${CMAKE_CURRENT_SOURCE_DIR}/../native)
set(EXTERN ${CMAKE_CURRENT_SOURCE_DIR}/../extern)
set(LITE ${EXTERN}/lite-godot) # the engine
set(TABLES ${CMAKE_CURRENT_BINARY_DIR}/tables.h)

# The sine and reciprocal tables the renderer reads (tables.h).
add_custom_command(OUTPUT ${TABLES}
  COMMAND ${Python3_EXECUTABLE} ${LITE}/tools/gen_tables.py ${TABLES}
  DEPENDS ${LITE}/tools/gen_tables.py)

# The maps and their collision hulls, big-endian: the SH4 runs add-ins big-endian and the renderer
# reads a blob in place. The same step writes the resource pack, Wanderyn.res, to copy beside the
# add-in. cg50/Makefile converts them (`make maps-be`), with the settings the GBA
# build uses (native/wanderyn/maps.mk), so they are written down once; make itself decides what is stale.
find_program(GNU_MAKE NAMES make gmake REQUIRED)
set(MAPS ${CMAKE_CURRENT_SOURCE_DIR}/build)
set(ISLAND_BLOB ${MAPS}/island_be.bin)
set(ISLAND_HULLS ${MAPS}/island_hulls_be.bin)
set(CATHEDRAL_BLOB ${MAPS}/cathedral_be.bin)
set(CATHEDRAL_HULLS ${MAPS}/cathedral_hulls_be.bin)
add_custom_target(maps ALL
  COMMAND ${GNU_MAKE} -C ${CMAKE_CURRENT_SOURCE_DIR} maps-be PYTHON=${Python3_EXECUTABLE}
  BYPRODUCTS ${ISLAND_BLOB} ${ISLAND_HULLS} ${CATHEDRAL_BLOB} ${CATHEDRAL_HULLS} ${CMAKE_CURRENT_SOURCE_DIR}/Wanderyn.res
  COMMENT "Converting the maps (cg50/Makefile maps-be)")

configure_file(src/mapdata.S.in ${CMAKE_CURRENT_BINARY_DIR}/mapdata.S @ONLY)
set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/mapdata.S PROPERTIES
  OBJECT_DEPENDS "${ISLAND_BLOB};${ISLAND_HULLS};${CATHEDRAL_BLOB};${CATHEDRAL_HULLS}")

set(SOURCES
  src/cg50.cpp
  src/platform_gint.cpp
  ${NATIVE}/wanderyn/game.cpp
  ${LITE}/src/loop.cpp
  ${LITE}/src/walk.cpp
  ${LITE}/src/render.cpp
  ${LITE}/src/ground.cpp
  ${LITE}/src/hud.cpp
  ${LITE}/src/sprites.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/mapdata.S
  ${TABLES}
)

add_executable(wanderyn ${SOURCES})
add_dependencies(wanderyn maps)
# The walk's physics: hop (hop::lite), hop-godot's BSP and heightfield traces, and pmove-godot's
# player move, all header only (the git submodules under extern/).
target_include_directories(wanderyn PRIVATE src ${LITE}/src ${NATIVE}/wanderyn ${CMAKE_CURRENT_BINARY_DIR}
  ${EXTERN}/hop-godot/extern/hop/include ${EXTERN}/hop-godot/src ${EXTERN}/pmove-godot/src)
# -O2, not the template's -Os: the renderer is the hot path. No exceptions, RTTI or guarded
# statics, as on the GBA: hop and pmove need libstdc++'s headers (sh-elf-gcc builds them once fxlibc
# is in), but none of its code.
target_compile_options(wanderyn PRIVATE -Wall -Wextra -Wno-unused-parameter -O2 -g
  $<$<COMPILE_LANGUAGE:CXX>:-std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics>)
# Depth between the buildings and the ground (extern/lite-godot/src/render.h), 240-column views and the maps'
# lightmaps, and the ground smoothed (extern/lite-godot/src/ground.cpp): the calculator has the RAM and the time.
target_compile_definitions(wanderyn PRIVATE RENDER_DEPTH RENDER_WIDE RENDER_LIGHT GROUND_SMOOTH
  HOPBSP_UP=1 PMOVE_UP=1) # Godot's axes, y up, in hop's and pmove's headers too
# PHYSICS=hop walks with full hop in place of hop::lite (extern/lite-godot/src/walk_player.h). Configure
# with `fxsdk build-cg -c -DPHYSICS=hop`, then `fxsdk build-cg`. Full hop needs the heap, so
# src/hop_runtime.cpp gives it new/delete and the few libstdc++ pieces gint lacks.
# It is its own add-in, beside the lite one: WandHop.g3a, "Wanderyn hop".
set(PHYSICS lite CACHE STRING "The walk's simulator: lite or hop")
set(G3A_FILE "Wanderyn.g3a")
set(G3A_NAME "Wanderyn")
if(PHYSICS STREQUAL hop)
  target_compile_definitions(wanderyn PRIVATE WALK_HOP HOP_THREAD_LOCAL=static)
  target_sources(wanderyn PRIVATE src/hop_runtime.cpp)
  set(G3A_FILE "WandHop.g3a")
  set(G3A_NAME "Wanderyn hop")
endif()
target_link_libraries(wanderyn Gint::Gint)

if("${FXSDK_PLATFORM_LONG}" STREQUAL fxCG50)
  generate_g3a(TARGET wanderyn OUTPUT "${G3A_FILE}"
    NAME "${G3A_NAME}" ICONS assets-cg/icon-uns.png assets-cg/icon-sel.png)
else()
  message(FATAL_ERROR "This add-in is for the fx-CG50: build it with `fxsdk build-cg`")
endif()
