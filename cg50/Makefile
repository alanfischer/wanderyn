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
#   make maps-be   the big-endian maps alone, as the add-in has them; CMakeLists.txt runs this
#
# Needs python3 with numpy and Pillow and a host C++ compiler; sim-be also needs
# powerpc-linux-gnu-g++ and qemu-ppc (Debian and Ubuntu: g++-powerpc-linux-gnu, qemu-user). The
# walk needs the git submodules under ../extern (git submodule update --init --recursive).

SHELL   := /bin/bash
NATIVE  := ../native
NS      := $(NATIVE)/src
NT      := $(NATIVE)/tools
PYTHON  ?= python3
HOSTCXX ?= g++
BECXX   ?= powerpc-linux-gnu-g++
QEMU    ?= qemu-ppc
# The maps and the island's settings, shared with the GBA build (../native/maps.mk). The add-in's
# island has its ground trimmed to the island's own cells (--ground-trim): the GBA's margin of water
# would take it past gint's 2 MB.
include $(NATIVE)/maps.mk

B := build
EXT  := ../extern
SRCS := src/demo.cpp src/walk.cpp $(NS)/render.cpp $(NS)/ground.cpp $(NS)/hud.cpp $(NS)/sprites.cpp sim/main.cpp
HDRS := src/*.h $(NS)/*.h $(B)/tables.h
# PHYSICS=hop walks with full hop in place of hop::lite (native/src/walk_player.h); the add-in takes
# it from CMake, `fxsdk build-cg -c -DPHYSICS=hop`. Rebuild from clean when switching.
PHYSICS ?= lite
WALK_PHYS := $(if $(filter hop,$(PHYSICS)),-DWALK_HOP)
FLAGS := $(WALK_PHYS) -DWALK_BODIES=24 -DRENDER_DEPTH -DRENDER_WIDE -DRENDER_LIGHT -DGROUND_SMOOTH -O2 -std=c++20 -Wall -Wextra -Wno-unused-parameter -Isrc -I$(NS) -I$(B) \
	-I$(EXT)/hop-godot/extern/hop/include -I$(EXT)/hop-godot/src -I$(EXT)/pmove-godot/src
# The maps, little-endian for the PC and big-endian (_be) as the calculator has them.
MAPS_LE := $(B)/island_le.bin $(B)/island_hulls_le.bin $(B)/cathedral_le.bin $(B)/cathedral_hulls_le.bin
MAPS_BE := $(B)/island_be.bin $(B)/island_hulls_be.bin $(B)/cathedral_be.bin $(B)/cathedral_hulls_be.bin
# The resource pack (native/src/resources.h): what goes beside the add-in, not in it. Wanderyn.res
# is the calculator's, to copy next to Wanderyn.g3a; $(B)/resources_le.res is the PC's. Now the
# soldiers', darklings', golem's, props' and fires' sprites, a sheet to an entry: every sheet native/tools/render_sprites.gd
# has rendered from the game's scenes into these folders.
SPRITE_DIRS := ../assets/sprites/Soldier ../assets/sprites/Props ../assets/sprites/Fire ../assets/sprites/Darkling ../assets/sprites/Golem
SHEETS := $(basename $(notdir $(foreach d,$(SPRITE_DIRS),$(wildcard $(d)/*.png))))
vpath %.png $(SPRITE_DIRS)
vpath %.json $(SPRITE_DIRS)
RES_LE := $(B)/resources_le.res
RES_BE := Wanderyn.res

all: sim

$(B):
	mkdir -p $@

$(B)/tables.h: $(NT)/gen_tables.py | $(B)
	$(PYTHON) $< $@

$(B)/grow_ground: $(NT)/grow_ground.cpp $(NS)/map.h | $(B)
	$(HOSTCXX) -O2 -std=c++17 -I$(EXT)/hop-godot/extern/hop/include -I$(EXT)/hop-godot/src -I$(NS) $< -o $@

# Each map little-endian (_le, for the PC) and big-endian (_be): $(BE_le) or $(BE_be).
BE_le :=
BE_be := --big-endian

$(B)/cathedral_le.bin $(B)/cathedral_be.bin: $(B)/cathedral_%.bin: $(NT)/convert.py $(MAP_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(NT)/convert.py $(MAP_BSP) $(MAP_WAD) --lightmaps $(BE_$*) -o $@

$(B)/island_le.bin $(B)/island_be.bin: $(B)/island_%.bin: $(NT)/convert.py $(NT)/ground.py $(B)/grow_ground $(ISLAND_BSP) $(ISLAND_GROUND) $(MAP_WAD)
	$(PYTHON) $(NT)/convert.py $(ISLAND_BSP) $(MAP_WAD) $(ISLAND_ARGS) --ground-trim --lightmaps 2 $(BE_$*) -o $@

$(B)/cathedral_hulls_le.bin $(B)/cathedral_hulls_be.bin: $(B)/cathedral_hulls_%.bin: $(NT)/convert_hulls.py $(MAP_BSP) | $(B)
	$(PYTHON) $< $(MAP_BSP) $(BE_$*) -o $@

$(B)/island_hulls_le.bin $(B)/island_hulls_be.bin: $(B)/island_hulls_%.bin: $(NT)/convert_hulls.py $(ISLAND_BSP) | $(B)
	$(PYTHON) $< $(ISLAND_BSP) $(BE_$*) -o $@

$(B)/sheet_%_le.bin: %.png %.json $(NT)/sprites.py | $(B)
	$(PYTHON) $(NT)/sprites.py $< -o $@

$(B)/sheet_%_be.bin: %.png %.json $(NT)/sprites.py | $(B)
	$(PYTHON) $(NT)/sprites.py $< --big-endian -o $@

# The credits' six screens, in the order the game shows them (story_manager.gd's: its fifth and
# sixth pictures the other way round), as credits1 to credits6.
CREDITS := 1 2 3 4 6 5
CREDIT_N := 1 2 3 4 5 6
define credit_rule
$(B)/credits$(1)_le.bin: ../assets/textures/wanderynCredits$(word $(1),$(CREDITS)).bmp $(NT)/image.py | $(B)
	$(PYTHON) $(NT)/image.py $$< -o $$@
$(B)/credits$(1)_be.bin: ../assets/textures/wanderynCredits$(word $(1),$(CREDITS)).bmp $(NT)/image.py | $(B)
	$(PYTHON) $(NT)/image.py $$< --big-endian -o $$@
endef
$(foreach n,$(CREDIT_N),$(eval $(call credit_rule,$(n))))

$(RES_LE): $(NT)/resources.py $(foreach s,$(SHEETS),$(B)/sheet_$(s)_le.bin) $(foreach n,$(CREDIT_N),$(B)/credits$(n)_le.bin)
	$(PYTHON) $(NT)/resources.py $(foreach s,$(SHEETS),$(s)=$(B)/sheet_$(s)_le.bin) \
	    $(foreach n,$(CREDIT_N),credits$(n)=$(B)/credits$(n)_le.bin) -o $@

$(RES_BE): $(NT)/resources.py $(foreach s,$(SHEETS),$(B)/sheet_$(s)_be.bin) $(foreach n,$(CREDIT_N),$(B)/credits$(n)_be.bin)
	$(PYTHON) $(NT)/resources.py $(foreach s,$(SHEETS),$(s)=$(B)/sheet_$(s)_be.bin) \
	    $(foreach n,$(CREDIT_N),credits$(n)=$(B)/credits$(n)_be.bin) --big-endian -o $@

$(B)/cg50_sim: $(SRCS) $(HDRS)
	$(HOSTCXX) $(FLAGS) $(SRCS) -o $@

$(B)/cg50_sim_be: $(SRCS) $(HDRS)
	$(BECXX) $(FLAGS) -static $(SRCS) -o $@

sim: $(B)/cg50_sim $(MAPS_LE) $(RES_LE)
	rm -rf $(B)/sim && mkdir -p $(B)/sim
	$(B)/cg50_sim $(MAPS_LE) $(RES_LE) $(B)/sim | tee $(B)/sim.txt
	$(PYTHON) $(NT)/contact_sheet.py $(B)/sim.png 2 $(B)/sim/frame*.ppm

maps-be: $(MAPS_BE) $(RES_BE)

sim-be: sim $(B)/cg50_sim_be $(MAPS_BE) $(RES_BE)
	rm -rf $(B)/sim_be && mkdir -p $(B)/sim_be
	$(QEMU) $(B)/cg50_sim_be $(MAPS_BE) $(RES_BE) $(B)/sim_be | tee $(B)/sim_be.txt
	@for f in $(B)/sim/frame*.ppm; do cmp -s $$f $(B)/sim_be/$$(basename $$f) || { echo "DIFFER: $$f"; exit 1; }; done
	@echo "big-endian frames match the PC's pixel for pixel"
	@diff <(grep WALK_HASH $(B)/sim.txt) <(grep WALK_HASH $(B)/sim_be.txt) > /dev/null || { echo "WALK_HASH DIFFERS"; exit 1; }
	@diff <(grep 'frames, the cathedral' $(B)/sim.txt) <(grep 'frames, the cathedral' $(B)/sim_be.txt) > /dev/null || { echo "THE RUN DIFFERS"; exit 1; }
	@echo "big-endian walk matches the PC's tick for tick"

g3a:
	fxsdk build-cg

clean:
	rm -rf $(B) build-cg $(RES_BE)

.PHONY: all sim sim-be maps-be g3a clean
