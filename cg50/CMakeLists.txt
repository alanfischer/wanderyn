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
set(ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/../assets)
set(CATHEDRAL_BSP ${ASSETS}/maps/cathedral.bsp)
set(ISLAND_BSP ${ASSETS}/maps/island.bsp)
set(ISLAND_GROUND ${ASSETS}/models/maps/terrain.glb)
set(MAP_WAD ${ASSETS}/maps/textures.wad)
set(CATHEDRAL_BLOB ${CMAKE_CURRENT_BINARY_DIR}/cathedral_be.bin)
set(CATHEDRAL_HULLS ${CMAKE_CURRENT_BINARY_DIR}/cathedral_hulls_be.bin)
set(ISLAND_BLOB ${CMAKE_CURRENT_BINARY_DIR}/island_be.bin)
set(ISLAND_HULLS ${CMAKE_CURRENT_BINARY_DIR}/island_hulls_be.bin)
set(EXTERN ${CMAKE_CURRENT_SOURCE_DIR}/../extern)
set(TABLES ${CMAKE_CURRENT_BINARY_DIR}/tables.h)
# A host C++ compiler, for grow_ground (the island's walk grids); the fxSDK's is the calculator's.
set(HOST_CXX c++ CACHE STRING "A C++ compiler for the build machine")
set(GROW_GROUND ${CMAKE_CURRENT_BINARY_DIR}/grow_ground)

# The sine and reciprocal tables the renderer reads (tables.h).
add_custom_command(OUTPUT ${TABLES}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/gen_tables.py ${TABLES}
  DEPENDS ${GBA}/tools/gen_tables.py)

# The maps, big-endian: the SH4 runs add-ins big-endian and the renderer reads a blob in place.
# The cathedral as the GBA has it; the island as gba/Makefile builds it (its sky and fog), but with
# its ground trimmed to the island's own cells (--ground-trim): the GBA's margin of water would
# take the add-in past gint's 2 MB.
add_custom_command(OUTPUT ${CATHEDRAL_BLOB}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/convert.py ${CATHEDRAL_BSP} ${MAP_WAD} --big-endian -o ${CATHEDRAL_BLOB}
  DEPENDS ${GBA}/tools/convert.py ${CATHEDRAL_BSP} ${MAP_WAD})

add_custom_command(OUTPUT ${GROW_GROUND}
  COMMAND ${HOST_CXX} -O2 -std=c++17 -I${EXTERN}/hop-godot/extern/hop/include -I${EXTERN}/hop-godot/src
    -I${GBA}/src ${GBA}/tools/grow_ground.cpp -o ${GROW_GROUND}
  DEPENDS ${GBA}/tools/grow_ground.cpp ${GBA}/src/map.h)

add_custom_command(OUTPUT ${ISLAND_BLOB}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/convert.py ${ISLAND_BSP} ${MAP_WAD} --ground ${ISLAND_GROUND}
    --sky-rgb 150 180 205 --fog 1000 2000 --grow-ground ${GROW_GROUND} --ground-trim --big-endian -o ${ISLAND_BLOB}
  DEPENDS ${GBA}/tools/convert.py ${GBA}/tools/ground.py ${GROW_GROUND} ${ISLAND_BSP} ${ISLAND_GROUND} ${MAP_WAD})

# Their collision hulls (the BSPs' clipnode trees, hulls 0 to 3), big-endian too.
add_custom_command(OUTPUT ${CATHEDRAL_HULLS}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/convert_hulls.py ${CATHEDRAL_BSP} --big-endian -o ${CATHEDRAL_HULLS}
  DEPENDS ${GBA}/tools/convert_hulls.py ${CATHEDRAL_BSP})
add_custom_command(OUTPUT ${ISLAND_HULLS}
  COMMAND ${Python3_EXECUTABLE} ${GBA}/tools/convert_hulls.py ${ISLAND_BSP} --big-endian -o ${ISLAND_HULLS}
  DEPENDS ${GBA}/tools/convert_hulls.py ${ISLAND_BSP})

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
