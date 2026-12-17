# Wanderyn on the fx-CG50: the PC side. The add-in itself is built by CMakeLists.txt with the
# fxSDK (`fxsdk build-cg`, or `make g3a` here).
#
#   make sim       the demo on the PC: a scripted walk and flight on the island and into the
#                  cathedral, its frames as build/sim/*.ppm and build/sim.png, and the walk's hash on
#                  each map (WALK_HASH, as the GBA walk prints it)
#   make sim-be    the same on a big-endian CPU (PowerPC, under qemu-ppc) with the --big-endian
#                  blobs the calculator gets, checked pixel for pixel and hash for hash against
#                  `make sim`
#   make g3a       fxsdk build-cg: cg50/Wanderyn.g3a (needs the fxSDK, gint and sh-elf-gcc)
#
# Needs python3 with numpy and Pillow and a host C++ compiler; sim-be also needs
# powerpc-linux-gnu-g++ and qemu-ppc (Debian and Ubuntu: g++-powerpc-linux-gnu, qemu-user). The
# walk needs the git submodules under ../extern (git submodule update --init --recursive).

SHELL   := /bin/bash
GBA     := ../gba
PYTHON  ?= python3
HOSTCXX ?= g++
BECXX   ?= powerpc-linux-gnu-g++
QEMU    ?= qemu-ppc
CATHEDRAL_BSP ?= ../assets/maps/cathedral.bsp
ISLAND_BSP ?= ../assets/maps/island.bsp
ISLAND_GROUND ?= ../assets/models/maps/terrain.glb
MAP_WAD ?= ../assets/maps/textures.wad
# The island as CMakeLists.txt converts it for the add-in: the GBA's sky and fog, the ground
# trimmed to the island's own cells.
ISLAND_ARGS = --ground $(ISLAND_GROUND) --sky-rgb 150 180 205 --fog 1000 2000 --grow-ground $(B)/grow_ground --ground-trim

B := build
EXT  := ../extern
SRCS := src/demo.cpp src/walk.cpp $(GBA)/src/render.cpp $(GBA)/src/ground.cpp $(GBA)/src/hud.cpp sim/main.cpp
HDRS := src/*.h $(GBA)/src/*.h $(B)/tables.h
FLAGS := -DRENDER_DEPTH -DGROUND_SMOOTH -O2 -std=c++20 -Wall -Wextra -Wno-unused-parameter -Isrc -I$(GBA)/src -I$(B) \
	-I$(EXT)/hop-godot/extern/hop/include -I$(EXT)/hop-godot/src -I$(EXT)/pmove-godot/src
# The maps, little-endian for the PC and big-endian (_be) as the calculator has them.
MAPS_LE := $(B)/island_le.bin $(B)/island_hulls_le.bin $(B)/cathedral_le.bin $(B)/cathedral_hulls_le.bin
MAPS_BE := $(B)/island_be.bin $(B)/island_hulls_be.bin $(B)/cathedral_be.bin $(B)/cathedral_hulls_be.bin

all: sim

$(B):
	mkdir -p $@

$(B)/tables.h: $(GBA)/tools/gen_tables.py | $(B)
	$(PYTHON) $< $@

$(B)/grow_ground: $(GBA)/tools/grow_ground.cpp $(GBA)/src/map.h | $(B)
	$(HOSTCXX) -O2 -std=c++17 -I$(EXT)/hop-godot/extern/hop/include -I$(EXT)/hop-godot/src -I$(GBA)/src $< -o $@

$(B)/cathedral_le.bin: $(GBA)/tools/convert.py $(CATHEDRAL_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(GBA)/tools/convert.py $(CATHEDRAL_BSP) $(MAP_WAD) -o $@

$(B)/cathedral_be.bin: $(GBA)/tools/convert.py $(CATHEDRAL_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(GBA)/tools/convert.py $(CATHEDRAL_BSP) $(MAP_WAD) --big-endian -o $@

$(B)/island_le.bin: $(GBA)/tools/convert.py $(GBA)/tools/ground.py $(B)/grow_ground $(ISLAND_BSP) $(ISLAND_GROUND) $(MAP_WAD)
	$(PYTHON) $(GBA)/tools/convert.py $(ISLAND_BSP) $(MAP_WAD) $(ISLAND_ARGS) -o $@

$(B)/island_be.bin: $(GBA)/tools/convert.py $(GBA)/tools/ground.py $(B)/grow_ground $(ISLAND_BSP) $(ISLAND_GROUND) $(MAP_WAD)
	$(PYTHON) $(GBA)/tools/convert.py $(ISLAND_BSP) $(MAP_WAD) $(ISLAND_ARGS) --big-endian -o $@

$(B)/%_hulls_le.bin: $(GBA)/tools/convert_hulls.py ../assets/maps/%.bsp | $(B)
	$(PYTHON) $< ../assets/maps/$*.bsp -o $@

$(B)/%_hulls_be.bin: $(GBA)/tools/convert_hulls.py ../assets/maps/%.bsp | $(B)
	$(PYTHON) $< ../assets/maps/$*.bsp --big-endian -o $@

$(B)/cg50_sim: $(SRCS) $(HDRS)
	$(HOSTCXX) $(FLAGS) $(SRCS) -o $@

$(B)/cg50_sim_be: $(SRCS) $(HDRS)
	$(BECXX) $(FLAGS) -static $(SRCS) -o $@

sim: $(B)/cg50_sim $(MAPS_LE)
	rm -rf $(B)/sim && mkdir -p $(B)/sim
	$(B)/cg50_sim $(MAPS_LE) $(B)/sim | tee $(B)/sim.txt
	$(PYTHON) $(GBA)/tools/contact_sheet.py $(B)/sim.png 2 $(B)/sim/frame*.ppm

sim-be: sim $(B)/cg50_sim_be $(MAPS_BE)
	rm -rf $(B)/sim_be && mkdir -p $(B)/sim_be
	$(QEMU) $(B)/cg50_sim_be $(MAPS_BE) $(B)/sim_be | tee $(B)/sim_be.txt
	@for f in $(B)/sim/frame*.ppm; do cmp -s $$f $(B)/sim_be/$$(basename $$f) || { echo "DIFFER: $$f"; exit 1; }; done
	@echo "big-endian frames match the PC's pixel for pixel"
	@diff <(grep WALK_HASH $(B)/sim.txt) <(grep WALK_HASH $(B)/sim_be.txt) > /dev/null || { echo "WALK_HASH DIFFERS"; exit 1; }
	@diff <(grep 'frames, the cathedral' $(B)/sim.txt) <(grep 'frames, the cathedral' $(B)/sim_be.txt) > /dev/null || { echo "THE RUN DIFFERS"; exit 1; }
	@echo "big-endian walk matches the PC's tick for tick"

g3a:
	fxsdk build-cg

clean:
	rm -rf $(B) build-cg

.PHONY: all sim sim-be g3a clean
