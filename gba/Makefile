# Wanderyn GBA renderer spike.
#
#   make            build/wanderyn.gba (the ROM) and build/native (the PC renderer)
#   make bench      run the ROM headless in mGBA, print per-camera timings and the summary
#   make buckets    the same, plus where each frame's cycles go (a slower build, with the bucket clock)
#   make shots      render every benchmark camera on the PC into build/shots.png
#   make physics-bench HOP=<hop checkout>
#                   spike 0c: hop's bounce scene on the GBA, timed in mGBA and checked bit for
#                   bit against the same code on the PC
#   make trace-bench HOP=<hop checkout> [HOP_GODOT=<hop-godot checkout>]
#                   spike 0b: hop-godot's BSP hull trace in fixed16, checked against the same
#                   trace in double on the PC, then timed in mGBA and checked bit for bit
#   make walk-bench HOP=<hop checkout> [WALK_MAP=ww_chasm WW=<wizardwars checkout>] [PMOVE=<pmove-godot>]
#                   the three together: a player walking a map, timed in mGBA and checked bit
#                   for bit against the PC (WALK.md)
#   make lite-bench HOP=<hop checkout with lite::traceable> [WALK_MAP=island]
#                   bodies in a hop::lite world against the level (../native/src/lite_world.h), timed in
#                   mGBA and checked bit for bit against the PC (PHYSICS.md)
#
# Needs: arm-none-eabi-gcc (devkitARM's or a distribution's), python3 with numpy and Pillow,
# a host C++ compiler, and libmgba (headers and library) for `make bench`.
# For a real cart, have devkitPro's gbafix on PATH: it writes the logo hardware checks.

SHELL    := /bin/bash
CROSS    ?= arm-none-eabi-
CC       := $(CROSS)gcc
CXX      := $(CROSS)g++
OBJCOPY  := $(CROSS)objcopy
HOSTCXX  ?= g++
HOSTCC   ?= gcc
PYTHON   ?= python3
GBAFIX   := $(shell command -v gbafix 2>/dev/null)

# The code and tools the GBA shares with the fx-CG50 port: ../native (see its README.md).
NATIVE   := ../native
NS       := $(NATIVE)/src
NT       := $(NATIVE)/tools
NP       := $(NATIVE)/pc
include $(NATIVE)/maps.mk

ARCH     := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork
# RENDER_EXTRA: more flags for the ROM's own code, e.g. -DPROFILE_VIEW=2 (see `make profile`).
RENDER_EXTRA ?=
CXXFLAGS := $(ARCH) -O2 -g $(RENDER_EXTRA) -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
            -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
            -Isrc -I$(NS) -Ibuild
LDFLAGS  := $(ARCH) -mthumb -nostartfiles -T src/gba.ld -Wl,--gc-sections \
            -Wl,-Map,build/wanderyn.map -Wl,--no-warn-rwx-segments

B := build
RENDER_OBJS := $(B)/render.o $(B)/ground.o $(B)/ground_arm.o $(B)/span_arm.o
OBJS := $(B)/crt0.o $(B)/main_gba.o $(RENDER_OBJS) $(B)/hud.o $(B)/mapdata.o

all: $(B)/wanderyn.gba $(B)/native

$(B):
	mkdir -p $@

$(B)/tables.h: $(NT)/gen_tables.py | $(B)
	$(PYTHON) $< $@

$(B)/cathedral.bin: $(NT)/convert.py $(MAP_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(NT)/convert.py $(MAP_BSP) $(MAP_WAD) -o $@

# The renderer is ARM code (it runs from IWRAM's 32-bit bus); everything else is Thumb in ROM.
$(B)/render.o: $(NS)/render.cpp $(NS)/render.h $(NS)/ground.h $(NS)/map.h $(B)/tables.h
	$(CXX) $(CXXFLAGS) -marm -fno-tree-loop-distribute-patterns -c $< -o $@

# The ground: ARM too, its hot loops in IWRAM (.iwram), the rest in ROM.
$(B)/ground.o: $(NS)/ground.cpp $(NS)/ground.h $(NS)/render.h $(NS)/map.h $(B)/tables.h
	$(CXX) $(CXXFLAGS) -marm -fno-tree-loop-distribute-patterns -c $< -o $@

$(B)/%.o: src/%.cpp src/*.h $(NS)/*.h $(B)/tables.h
	$(CXX) $(CXXFLAGS) -mthumb -c $< -o $@

$(B)/%.o: $(NS)/%.cpp src/*.h $(NS)/*.h $(B)/tables.h
	$(CXX) $(CXXFLAGS) -mthumb -c $< -o $@

$(B)/crt0.o: src/crt0.s | $(B)
	$(CC) $(ARCH) -c $< -o $@

$(B)/ground_arm.o: src/ground_arm.s | $(B)
	$(CC) $(ARCH) -c $< -o $@

$(B)/span_arm.o: src/span_arm.s | $(B)
	$(CC) $(ARCH) -c $< -o $@

$(B)/mapdata.o: src/mapdata.S $(B)/cathedral.bin
	$(CC) $(ARCH) -DMAP_BLOB='"$(B)/cathedral.bin"' -c $< -o $@

$(B)/wanderyn.elf: $(OBJS) src/gba.ld
	$(CXX) $(LDFLAGS) $(OBJS) -lgcc -lc -lgcc -o $@

$(B)/wanderyn.gba: $(B)/wanderyn.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYN
ifneq ($(GBAFIX),)
	$(GBAFIX) -tWANDERYN -cWCAT $@
endif
	@$(CROSS)size $<

$(B)/native: $(NS)/render.cpp $(NS)/ground.cpp $(NS)/hud.cpp $(NP)/main.cpp src/*.h $(NS)/*.h $(B)/tables.h
	$(HOSTCXX) -O2 -g -std=c++20 -Wall -Isrc -I$(NS) -Ibuild \
		$(NS)/render.cpp $(NS)/ground.cpp $(NS)/hud.cpp $(NP)/main.cpp -o $@

# Frames along a path of cameras, for tools/path_gif.py.
$(B)/path_render: $(NP)/path_render.cpp $(NS)/render.cpp $(NS)/ground.cpp src/*.h $(NS)/*.h $(B)/tables.h
	$(HOSTCXX) -O2 -std=c++20 -Wall -Isrc -I$(NS) -Ibuild \
		$(NP)/path_render.cpp $(NS)/render.cpp $(NS)/ground.cpp -o $@

$(B)/mgba_bench: harness/mgba_bench.c
	$(HOSTCC) -O2 -Wall $< -o $@ -lmgba

bench: $(B)/wanderyn.gba $(B)/mgba_bench
	$(B)/mgba_bench $(B)/wanderyn.gba $(B)/mgba_shots

# The benchmark with the renderer's cycle buckets (mark walk face edge cover setup span fill,
# and span_cycles): each camera rendered again with the bucket clock on. The checks cost the
# hot paths about 5%, so other builds leave them out. Drops its objects after, as profile does.
buckets:
	rm -f $(B)/*.o
	$(MAKE) $(B)/mgba_bench $(B)/wanderyn.gba RENDER_EXTRA=-DRENDER_PROFILE
	$(B)/mgba_bench $(B)/wanderyn.gba $(B)/mgba_shots
	rm -f $(B)/*.o

# A PC-sample profile of one view's renders that miss 15 fps (PROFILE_VIEW: 0 full, 1 bar,
# 2 half), by function and source line. Builds the ROM with the profile hook, and drops its
# objects after, so the next `make` builds the ROM without it.
PROFILE_VIEW ?= 2
profile:
	rm -f $(B)/*.o
	$(MAKE) $(B)/mgba_bench $(B)/wanderyn.gba RENDER_EXTRA=-DPROFILE_VIEW=$(PROFILE_VIEW)
	mkdir -p $(B)/profile
	$(B)/mgba_bench --profile $(B)/wanderyn.gba $(B)/profile
	$(PYTHON) tools/profile_lines.py $(B)/wanderyn.elf $(B)/profile/profile_render.txt 60
	rm -f $(B)/*.o

# The island: its BSP (the buildings) and its ground (../native/tools/ground.py, ../native/src/ground.cpp), in the
# renderer ROM's benchmark. Its sources and settings are in maps.mk.
HOP_GODOT ?= ../extern/hop-godot
# The player move in fixed16 (src/pmove.h) and its hop::lite world (src/pmove_lite.h).
PMOVE ?= ../extern/pmove-godot
PMOVE_HDRS = $(PMOVE)/src/pmove.h $(PMOVE)/src/pmove_lite.h

# The floor each hull walks on (map::ground_hull), grown by hop-godot's heightfield hull: the
# code ../native/src/ground_trace.h traces it with.
GROW_HOP = $(HOP)
$(B)/grow_ground: $(NT)/grow_ground.cpp $(NS)/map.h $(HOP_GODOT)/src/hop_heightfield_hull.h \
		$(HOP_GODOT)/src/hop_bsp_hull.h | $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall -Wextra -I$(GROW_HOP)/include -I$(HOP_GODOT)/src -Isrc -I$(NS) $< -o $@

$(B)/island.bin: $(NT)/convert.py $(NT)/ground.py $(B)/grow_ground $(ISLAND_BSP) $(ISLAND_GROUND) $(MAP_WAD) | $(B)
	$(PYTHON) $(NT)/convert.py $(ISLAND_BSP) $(MAP_WAD) $(ISLAND_ARGS) -o $@

$(B)/islanddata.o: src/mapdata.S $(B)/island.bin
	$(CC) $(ARCH) -DMAP_BLOB='"$(B)/island.bin"' -c $< -o $@

ISLAND_OBJS := $(B)/crt0.o $(B)/main_gba.o $(RENDER_OBJS) $(B)/hud.o $(B)/islanddata.o

$(B)/island.elf: $(ISLAND_OBJS) src/gba.ld
	$(CXX) $(LDFLAGS:wanderyn.map=island.map) $(ISLAND_OBJS) -lgcc -lc -lgcc -o $@

$(B)/island.gba: $(B)/island.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNISLE
ifneq ($(GBAFIX),)
	$(GBAFIX) -tWANDERYNISLE -cWISL $@
endif
	@$(CROSS)size $<

island: $(B)/island.gba

island-bench: $(B)/island.gba $(B)/mgba_bench
	$(B)/mgba_bench $(B)/island.gba $(B)/island_shots

island-shots: $(B)/native $(B)/island.bin
	mkdir -p $(B)/island_native
	$(B)/native $(B)/island.bin $(B)/island_native > $(B)/island_native/stats.txt

shots: $(B)/native $(B)/cathedral.bin
	mkdir -p $(B)/shots
	$(B)/native $(B)/cathedral.bin $(B)/shots > $(B)/shots/stats.txt
	$(PYTHON) $(NT)/contact_sheet.py $(B)/shots.png 8 $(B)/shots/cam*.ppm

clean:
	rm -rf $(B)

# Spike 0c: hop on the ARM7. HOP is a checkout of github.com/alanfischer/hop with lite::traceable
# and examples/scenes.h: hop-godot's own (extern/hop-godot/extern/hop) by default. PHYS_ISA picks
# Thumb or ARM code for hop, run from ROM; PHYS_FAST_DIV=1 gives fixed16's divide to the ARM
# routine in IWRAM.
HOP      ?= $(HOP_GODOT)/extern/hop
PHYS_ISA ?= arm
PHYS_OPT ?= -O3
PHYS_FAST_DIV ?= 1
PHYS_FAST_SQRT ?= 1
PHYS_DEFS := -DHOP_THREAD_LOCAL=static
PHYS_EXTRA ?=
PHYS_OBJS := $(B)/crt0.o $(B)/physics_bench.o
ifeq ($(PHYS_FAST_DIV),1)
PHYS_GBA_DEFS := -include src/fixed16_gba.h -DHOP_FIXED16_DIV_RAW=gba_div16
PHYS_OBJS += $(B)/fixed16_gba.o $(B)/fixed16_gba_s.o
ifeq ($(PHYS_ISA),thumb)
PHYS_GBA_DEFS += -DHOP_FIXED16_MUL_RAW=gba_mul16 -DHOP_FIXED16_FUSED=gba_fused16
endif
endif
# PHYS_FAST_SQRT=1 gives fixed16's sqrt to the ARM root (gba_sqrt16), which is hop's exact
# root bit for bit. It needs PHYS_FAST_DIV=1, for the objects.
ifeq ($(PHYS_FAST_DIV)$(PHYS_FAST_SQRT),11)
PHYS_GBA_DEFS += -DHOP_FIXED16_SQRT_RAW=gba_sqrt16
endif
PHYS_INC = -I$(HOP)/include -I$(HOP)/examples

hop-check:
	@test -n "$(HOP)" -a -f "$(HOP)/examples/scenes.h" || \
		{ echo "set HOP to a checkout of github.com/alanfischer/hop (with examples/scenes.h), or run"; \
		  echo "git submodule update --init --recursive extern/hop-godot for hop-godot's"; exit 1; }

$(B)/physics_bench.o: src/physics_bench.cpp src/gba.h src/fixed16_gba.h | hop-check $(B)
	$(CXX) $(ARCH) -m$(PHYS_ISA) $(PHYS_OPT) -g $(PHYS_EXTRA) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
		-ffunction-sections -fdata-sections -Wall -Wno-unused-local-typedefs $(PHYS_DEFS) $(PHYS_GBA_DEFS) \
		$(PHYS_INC) -Isrc -I$(NS) -c $< -o $@

$(B)/fixed16_gba.o: src/fixed16_gba.cpp src/fixed16_gba.h src/fixed16_sqrt.h | $(B)
	$(CXX) $(CXXFLAGS) -mthumb -c $< -o $@

$(B)/fixed16_gba_s.o: src/fixed16_gba.s | $(B)
	$(CC) $(ARCH) -c $< -o $@

$(B)/physics.elf: $(PHYS_OBJS) src/gba.ld
	$(CXX) $(LDFLAGS) -specs=nosys.specs $(PHYS_OBJS) -lstdc++ -lc -lgcc -o $@ -Wl,-Map,$(B)/physics.map

# The settings are baked into the objects: rebuild them whenever the bench is built.
.PHONY: $(B)/physics_bench.o

$(B)/physics.gba: $(B)/physics.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNPHYS
	@$(CROSS)size $<

$(B)/physics_host: src/physics_bench.cpp | hop-check $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall -Wno-unused-local-typedefs $(PHYS_DEFS) $(PHYS_EXTRA) $(PHYS_INC) $< -o $@

physics-bench: $(B)/physics.gba $(B)/physics_host $(B)/mgba_bench
	$(B)/mgba_bench $(B)/physics.gba $(B)/physics_shots 60000 | tee $(B)/physics_gba.txt
	$(B)/physics_host > $(B)/physics_host.txt
	@if diff <(grep '^HOP ' $(B)/physics_gba.txt) $(B)/physics_host.txt > /dev/null; \
		then echo "GBA and PC agree bit for bit"; else echo "GBA and PC DIFFER"; exit 1; fi

# Spike 0b: hop-godot's BSP hull trace (src/hop_bsp_hull.h there, templated on the scalar) in
# fixed16 on the GBA. HOP_GODOT is a hop-godot checkout with that header; trace_check writes
# the trace set and measures the fixed16 trace against the double one. TRACE_ISA and TRACE_OPT
# as for hop.
TRACE_ISA ?= arm
TRACE_OPT ?= -O3
TRACE_EXTRA ?=
TRACE_INC = -I$(HOP)/include -I$(HOP_GODOT)/src -I$(PMOVE)/src -Isrc -I$(NS)
TRACE_HDRS = $(NS)/hull_blob.h $(HOP_GODOT)/src/hop_bsp_hull.h
# The level hop::lite traces against: hop-godot's lite traceables, which ../native/src/lite_world.h wires up.
LEVEL_HDRS = $(HOP_GODOT)/src/hop_lite_level.h $(HOP_GODOT)/src/hop_bsp_lite_traceable.h \
	$(HOP_GODOT)/src/hop_heightfield_lite_traceable.h $(HOP_GODOT)/src/hop_heightfield_hull.h

$(HOP_GODOT)/src/hop_bsp_hull.h:
	@echo "set HOP_GODOT to a hop-godot checkout with src/hop_bsp_hull.h (the hull trace templated on the scalar)"; exit 1

$(B)/cathedral_hulls.bin: $(NT)/convert_hulls.py $(MAP_BSP) | $(B)
	$(PYTHON) $(NT)/convert_hulls.py $(MAP_BSP) -o $@

$(B)/trace_check: tools/trace_check.cpp $(TRACE_HDRS) | hop-check $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall -Wno-unused-local-typedefs $(TRACE_INC) $< -o $@

$(B)/cathedral_traces.bin $(B)/trace_check.txt &: $(B)/trace_check $(B)/cathedral_hulls.bin $(MAP_BSP)
	$(B)/trace_check $(MAP_BSP) $(B)/cathedral_hulls.bin $(B)/cathedral_traces.bin | tee $(B)/trace_check.txt

$(B)/trace_bench.o: src/trace_bench.cpp $(TRACE_HDRS) src/gba.h src/fixed16_gba.h | hop-check $(B)
	$(CXX) $(ARCH) -m$(TRACE_ISA) $(TRACE_OPT) -g $(TRACE_EXTRA) -std=c++17 -fno-exceptions -fno-rtti \
		-fno-threadsafe-statics -ffunction-sections -fdata-sections -Wall \
		-include src/fixed16_gba.h -DHOP_FIXED16_DIV_RAW=gba_div16 $(TRACE_INC) -c $< -o $@
.PHONY: $(B)/trace_bench.o

$(B)/tracedata.o: src/tracedata.s $(B)/cathedral_hulls.bin $(B)/cathedral_traces.bin
	$(CC) $(ARCH) -c $< -o $@

TRACE_OBJS := $(B)/crt0.o $(B)/trace_bench.o $(B)/tracedata.o $(B)/fixed16_gba.o $(B)/fixed16_gba_s.o

$(B)/trace.elf: $(TRACE_OBJS) src/gba.ld
	$(CXX) $(LDFLAGS) -specs=nosys.specs $(TRACE_OBJS) -lstdc++ -lc -lgcc -o $@ -Wl,-Map,$(B)/trace.map

$(B)/trace.gba: $(B)/trace.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNTRACE
	@$(CROSS)size $<

$(B)/trace_host: src/trace_bench.cpp $(TRACE_HDRS) | hop-check $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall $(TRACE_EXTRA) $(TRACE_INC) $< -o $@

trace-bench: $(B)/trace.gba $(B)/trace_host $(B)/mgba_bench $(B)/trace_check.txt
	$(B)/mgba_bench $(B)/trace.gba $(B)/trace_shots 60000 | tee $(B)/trace_gba.txt
	$(B)/trace_host $(B)/cathedral_hulls.bin $(B)/cathedral_traces.bin > $(B)/trace_host.txt
	@if diff <(grep '^TRACE_HASH' $(B)/trace_gba.txt) <(grep '^TRACE_HASH' $(B)/trace_host.txt) > /dev/null; \
		then echo "GBA and PC agree bit for bit"; else echo "GBA and PC DIFFER"; exit 1; fi

.PHONY: all bench buckets profile shots island island-bench island-shots clean hop-check physics-bench trace-bench walk walk-bench

# Walking a map: the renderer, the hull trace and a player moving through it (pmove-godot's
# src/pmove.h, its traces through a hop::lite world: src/pmove_lite.h), timed together. Needs
# HOP and HOP_GODOT as for the trace bench, and PMOVE (extern/pmove-godot by default). walk_host
# runs the same ticks on the PC; walk-bench checks the two agree bit for bit.
#
# WALK_MAP picks the map: the cathedral by default, the island (its ground too: ../native/src/ground_trace.h),
# or a Wizard Wars map by name (ww_chasm),
# read from the checkout WW names. Its textures come from WW's two WADs, its sky colour from WW's
# skybox, and its benchmark cameras from its baked bot waypoints if it has them.
# WALK_FOG is "START END" in map units: fog from START to all fog at END, the far plane. ww_2fort
# has it by default (its bridge sees most of the map); empty for none.
# PHYSICS=hop walks with full hop in place of hop::lite (native/src/walk_player.h), in walk_host, the
# PC check: the cart has no IWRAM left for hop's scratch, and the calculator is where it runs.
# Delete walk_host when switching: make doesn't see the flag change.
PHYSICS ?= lite
WALK_PHYS := $(if $(filter hop,$(PHYSICS)),-DWALK_HOP)
WALK_ISA ?= arm
WALK_OPT ?= -O3
WALK_HDRS = $(PMOVE_HDRS) $(NS)/walk_player.h $(NS)/flight.h $(NS)/lite_world.h $(LEVEL_HDRS) \
	$(NS)/walk_script.h $(NS)/ground_trace.h $(NS)/map.h src/screen.h \
	$(TRACE_HDRS) $(HOP)/include/hop/lite.h $(B)/tables.h
WALK_MAP ?= cathedral
WW ?= ../../wizardwars

ifeq ($(WALK_MAP),cathedral)
WALK := walk
WALK_BLOB := $(B)/cathedral.bin
WALK_HULLS := $(B)/cathedral_hulls.bin
else ifeq ($(WALK_MAP),island)
WALK := walk_island
WALK_BLOB := $(B)/island.bin
WALK_HULLS := $(B)/island_hulls.bin

$(WALK_HULLS): $(NT)/convert_hulls.py $(ISLAND_BSP) | $(B)
	$(PYTHON) $(NT)/convert_hulls.py $(ISLAND_BSP) -o $@
else
WALK := walk_$(WALK_MAP)
WALK_BLOB := $(B)/$(WALK_MAP).bin
WALK_HULLS := $(B)/$(WALK_MAP)_hulls.bin
WW_WPT := $(wildcard $(WW)/maps/waypoints/$(WALK_MAP).gen_wpt)
ifeq ($(WALK_MAP),ww_2fort)
WALK_FOG ?= 400 800
endif

$(WALK_BLOB): $(NT)/convert.py $(WW)/maps/$(WALK_MAP).bsp | $(B)
	$(PYTHON) $(NT)/convert.py $(WW)/maps/$(WALK_MAP).bsp $(WW)/ww_wad.wad $(WW)/ww_base.wad \
		--sky $(WW)/sky $(if $(WW_WPT),--waypoints $(WW_WPT)) $(if $(WALK_FOG),--fog $(WALK_FOG)) -o $@

$(WALK_HULLS): $(NT)/convert_hulls.py $(WW)/maps/$(WALK_MAP).bsp | $(B)
	$(PYTHON) $(NT)/convert_hulls.py $(WW)/maps/$(WALK_MAP).bsp -o $@
endif

$(B)/walk_main.o: src/walk_main.cpp $(WALK_HDRS) src/gba.h $(NS)/render.h src/fixed16_gba.h | hop-check $(B)
	@test -z "$(WALK_PHYS)" || { echo "PHYSICS=hop builds walk_host only: the cart has no IWRAM for it"; exit 1; }
	$(CXX) $(ARCH) -m$(WALK_ISA) $(WALK_OPT) -g -std=c++17 -fno-exceptions -fno-rtti \
		-fno-threadsafe-statics -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
		-include src/fixed16_gba.h -DHOP_FIXED16_DIV_RAW=gba_div16 $(TRACE_INC) -Ibuild -c $< -o $@

$(B)/$(WALK)data.o: src/walkdata.S $(WALK_BLOB) $(WALK_HULLS)
	$(CC) $(ARCH) -DMAP_BLOB='"$(WALK_BLOB)"' -DHULL_BLOB='"$(WALK_HULLS)"' -c $< -o $@

WALK_OBJS := $(B)/crt0.o $(B)/walk_main.o $(RENDER_OBJS) $(B)/hud.o $(B)/$(WALK)data.o $(B)/fixed16_gba.o \
             $(B)/fixed16_gba_s.o

$(B)/$(WALK).elf: $(WALK_OBJS) src/gba.ld
	$(CXX) $(LDFLAGS) -specs=nosys.specs $(WALK_OBJS) -lstdc++ -lc -lgcc -o $@ -Wl,-Map,$(B)/$(WALK).map

$(B)/$(WALK).gba: $(B)/$(WALK).elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNWALK
ifneq ($(GBAFIX),)
	$(GBAFIX) -tWANDERYNWALK -cWWLK $@
endif
	@$(CROSS)size $<

$(B)/walk_host: src/walk_main.cpp $(NS)/hud.cpp $(WALK_HDRS) $(NS)/map.h | hop-check $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall -Wextra $(WALK_PHYS) $(TRACE_INC) -Ibuild $< $(NS)/hud.cpp -o $@

walk: $(B)/$(WALK).gba

walk-bench: $(B)/$(WALK).gba $(B)/walk_host $(B)/mgba_bench
	$(B)/mgba_bench $(B)/$(WALK).gba $(B)/$(WALK)_shots 60000 | tee $(B)/$(WALK)_gba.txt
	$(B)/walk_host $(WALK_BLOB) $(WALK_HULLS) > $(B)/$(WALK)_host.txt
	@if diff <(grep '^WALK_HASH' $(B)/$(WALK)_gba.txt) <(grep '^WALK_HASH' $(B)/$(WALK)_host.txt) > /dev/null; \
		then echo "GBA and PC agree bit for bit"; else echo "GBA and PC DIFFER"; exit 1; fi

# Spike: hop's heightfield_traceable on the ARM7, against ../native/src/ground_trace.h (src/hf_bench.cpp).
# A player's box swept over a crop of the island's ground by hop's simulator, and the same moves
# through ground_trace's point sweep; cycles, heap, and how often the two agree.
HF_DEFS := -DHOP_THREAD_LOCAL=static -include src/fixed16_gba.h -DHOP_FIXED16_DIV_RAW=gba_div16 \
	-DHOP_FIXED16_SQRT_RAW=gba_sqrt16
HF_EXTRA ?=
$(B)/hf_bench.o: src/hf_bench.cpp $(NS)/ground_trace.h $(NS)/map.h src/gba.h | hop-check $(B)
	$(CXX) $(ARCH) -marm -O3 -g $(HF_EXTRA) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
		-ffunction-sections -fdata-sections -Wall -Wno-unused-local-typedefs $(HF_DEFS) $(TRACE_INC) -c $< -o $@
.PHONY: $(B)/hf_bench.o

HF_OBJS := $(B)/crt0.o $(B)/hf_bench.o $(B)/islanddata.o $(B)/fixed16_gba.o $(B)/fixed16_gba_s.o

$(B)/hf.elf: $(HF_OBJS) src/gba.ld
	$(CXX) $(LDFLAGS:wanderyn.map=hf.map) -specs=nosys.specs $(HF_OBJS) -lstdc++ -lc -lgcc -o $@

$(B)/hf.gba: $(B)/hf.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNHF
	@$(CROSS)size $<

$(B)/hf_host: src/hf_bench.cpp $(NS)/ground_trace.h $(NS)/map.h | hop-check $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall -Wno-unused-local-typedefs -DHOP_THREAD_LOCAL=static $(HF_EXTRA) $(TRACE_INC) $< -o $@

hf-bench: $(B)/hf.gba $(B)/hf_host $(B)/mgba_bench $(B)/island.bin
	$(B)/mgba_bench $(B)/hf.gba $(B)/hf_shots 60000 | tee $(B)/hf_gba.txt
	$(B)/hf_host $(B)/island.bin > $(B)/hf_host.txt
	@if diff <(grep '^HF_HASH\|^HF_AGREE' $(B)/hf_gba.txt) <(grep '^HF_HASH\|^HF_AGREE' $(B)/hf_host.txt) > /dev/null; \
		then echo "GBA and PC agree bit for bit"; else echo "GBA and PC DIFFER"; exit 1; fi
.PHONY: hf-bench $(B)/hf_host

# hop::lite in the level (src/lite_bench.cpp): bodies thrown about each camera of WALK_MAP, swept
# by hop::lite against the level (../native/src/lite_world.h: the hulls and, on the island, the ground),
# timed in mGBA and checked bit for bit against the PC. Needs HOP (with lite::traceable) and
# HOP_GODOT as for the walk.
LITE_HDRS = $(NS)/lite_world.h $(LEVEL_HDRS) $(PMOVE_HDRS) $(NS)/walk_script.h $(NS)/ground_trace.h $(NS)/map.h \
	$(TRACE_HDRS) $(HOP)/include/hop/lite.h $(B)/tables.h
LITE_DEFS := -include src/fixed16_gba.h -DHOP_FIXED16_DIV_RAW=gba_div16 -DHOP_FIXED16_SQRT_RAW=gba_sqrt16
LITE_EXTRA ?=
$(B)/lite_bench.o: src/lite_bench.cpp $(LITE_HDRS) src/gba.h src/fixed16_gba.h | hop-check $(B)
	$(CXX) $(ARCH) -marm -O3 -g $(LITE_EXTRA) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
		-ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter $(LITE_DEFS) $(TRACE_INC) -Ibuild -c $< -o $@
.PHONY: $(B)/lite_bench.o

LITE_OBJS := $(B)/crt0.o $(B)/lite_bench.o $(B)/$(WALK)data.o $(B)/fixed16_gba.o $(B)/fixed16_gba_s.o

$(B)/lite_$(WALK_MAP).elf: $(LITE_OBJS) src/gba.ld
	$(CXX) $(LDFLAGS:wanderyn.map=lite_$(WALK_MAP).map) -specs=nosys.specs $(LITE_OBJS) -lstdc++ -lc -lgcc -o $@

$(B)/lite_$(WALK_MAP).gba: $(B)/lite_$(WALK_MAP).elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNLITE
	@$(CROSS)size $<

$(B)/lite_host: src/lite_bench.cpp $(LITE_HDRS) | hop-check $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall -Wextra -Wno-unused-parameter $(LITE_EXTRA) $(TRACE_INC) -Ibuild $< -o $@

lite-bench: $(B)/lite_$(WALK_MAP).gba $(B)/lite_host $(B)/mgba_bench
	$(B)/mgba_bench $(B)/lite_$(WALK_MAP).gba $(B)/lite_shots 60000 | tee $(B)/lite_$(WALK_MAP)_gba.txt
	$(B)/lite_host $(WALK_BLOB) $(WALK_HULLS) > $(B)/lite_$(WALK_MAP)_host.txt
	@if diff <(grep '^LITE_RUN\|^LITE_HASH' $(B)/lite_$(WALK_MAP)_gba.txt) \
		<(grep '^LITE_RUN\|^LITE_HASH' $(B)/lite_$(WALK_MAP)_host.txt) > /dev/null; \
		then echo "GBA and PC agree bit for bit"; else echo "GBA and PC DIFFER"; exit 1; fi
.PHONY: lite-bench $(B)/lite_host
