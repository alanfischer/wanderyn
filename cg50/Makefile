# Wanderyn on the fx-CG50: the PC side. The add-in itself is built by CMakeLists.txt with the
# fxSDK (`fxsdk build-cg`, or `make g3a` here).
#
#   make sim       the demo on the PC: a scripted flight, its frames as build/sim/*.ppm and
#                  build/sim.png
#   make sim-be    the same on a big-endian CPU (PowerPC, under qemu-ppc) with the --big-endian
#                  blob the calculator gets, checked pixel for pixel against `make sim`
#   make g3a       fxsdk build-cg: build-cg/Wanderyn.g3a (needs the fxSDK, gint and sh-elf-gcc)
#
# Needs python3 with numpy and Pillow and a host C++ compiler; sim-be also needs
# powerpc-linux-gnu-g++ and qemu-ppc (Debian and Ubuntu: g++-powerpc-linux-gnu, qemu-user).

SHELL   := /bin/bash
GBA     := ../gba
PYTHON  ?= python3
HOSTCXX ?= g++
BECXX   ?= powerpc-linux-gnu-g++
QEMU    ?= qemu-ppc
MAP_BSP ?= ../assets/maps/cathedral.bsp
MAP_WAD ?= ../assets/maps/textures.wad

B := build
SRCS := src/demo.cpp $(GBA)/src/render.cpp $(GBA)/src/ground.cpp $(GBA)/src/hud.cpp sim/main.cpp
HDRS := src/*.h $(GBA)/src/*.h $(B)/tables.h
FLAGS := -O2 -std=c++20 -Wall -Wextra -Wno-unused-parameter -Isrc -I$(GBA)/src -I$(B)

all: sim

$(B):
	mkdir -p $@

$(B)/tables.h: $(GBA)/tools/gen_tables.py | $(B)
	$(PYTHON) $< $@

$(B)/cathedral_le.bin: $(GBA)/tools/convert.py $(MAP_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(GBA)/tools/convert.py $(MAP_BSP) $(MAP_WAD) -o $@

$(B)/cathedral_be.bin: $(GBA)/tools/convert.py $(MAP_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(GBA)/tools/convert.py $(MAP_BSP) $(MAP_WAD) --big-endian -o $@

$(B)/cg50_sim: $(SRCS) $(HDRS)
	$(HOSTCXX) $(FLAGS) $(SRCS) -o $@

$(B)/cg50_sim_be: $(SRCS) $(HDRS)
	$(BECXX) $(FLAGS) -static $(SRCS) -o $@

sim: $(B)/cg50_sim $(B)/cathedral_le.bin
	rm -rf $(B)/sim && mkdir -p $(B)/sim
	$(B)/cg50_sim $(B)/cathedral_le.bin $(B)/sim
	$(PYTHON) $(GBA)/tools/contact_sheet.py $(B)/sim.png 2 $(B)/sim/frame*.ppm

sim-be: sim $(B)/cg50_sim_be $(B)/cathedral_be.bin
	rm -rf $(B)/sim_be && mkdir -p $(B)/sim_be
	$(QEMU) $(B)/cg50_sim_be $(B)/cathedral_be.bin $(B)/sim_be
	@for f in $(B)/sim/frame*.ppm; do cmp -s $$f $(B)/sim_be/$$(basename $$f) || { echo "DIFFER: $$f"; exit 1; }; done
	@echo "big-endian frames match the PC's pixel for pixel"

g3a:
	fxsdk build-cg

clean:
	rm -rf $(B) build-cg

.PHONY: all sim sim-be g3a clean
