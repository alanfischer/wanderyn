# Wanderyn on the GBA: the game the fx-CG50 runs too (../native/wanderyn/game.cpp), on the GBA's side
# of lite-godot's platform.h (src/platform_gba.cpp).
#
#   make           build/wanderyn.gba: the island and the cathedral and their hulls, in one ROM
#   make check     the ROM in mGBA, headless (build/check.gba, its scripted twin): the walk's hash
#                  on each map, which must be the PC's, and frames of a scripted run from the
#                  island into the cathedral, the story, the props and the fight, as
#                  build/check/*.ppm and build/check.png, story.png, props.png and fight.png
#   make demo      a video of the whole game played by the autopilot the PC simulator plays it by
#                  (../native/wanderyn/autopilot.h), on the GBA in mGBA: build/demo.mp4 (tools/demo.sh)
#   make shots     each map's cameras, rendered on the PC by the same renderer: build/shots.png
#                  (the cathedral) and build/island_shots.png
#
# Needs: arm-none-eabi-gcc with its libstdc++ headers (devkitARM's, or a distribution's:
# gcc-arm-none-eabi and libstdc++-arm-none-eabi-newlib on Debian and Ubuntu), python3 with numpy
# and Pillow, ffmpeg, a host C++ compiler, the git submodules under ../extern (git submodule update
# --init --recursive), and libmgba's headers and library for `make check` (libmgba-dev).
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

# What the GBA shares with the fx-CG50 port: the game (../native, see its README.md) and, through
# maps.mk, the engine and its tools (../extern/lite-godot: NE, NT, NP).
NATIVE   := ../native
NW       := $(NATIVE)/wanderyn
include $(NW)/maps.mk

# The walk's physics, header only: hop (hop::lite), hop-godot's BSP and heightfield traces, and
# pmove-godot's player move.
EXT       := ../extern
HOP_GODOT ?= $(EXT)/hop-godot
HOP       ?= $(HOP_GODOT)/extern/hop
PMOVE     ?= $(EXT)/pmove-godot
INC := $(AXES) -Isrc -I$(NE) -I$(NW) -Ibuild -I$(HOP)/include -I$(HOP_GODOT)/src -I$(PMOVE)/src

ARCH     := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork
# hop's fixed16 divide goes to the ARM routine in IWRAM (src/fixed16_gba.s), the same bits as
# hop's own: in every object, so that each sees hop the same way.
CXXFLAGS := $(ARCH) -O2 -g -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
            -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
            -include src/fixed16_gba.h -DHOP_FIXED16_DIV_RAW=gba_div16 $(INC)
LDFLAGS  := $(ARCH) -mthumb -nostartfiles -T src/gba.ld -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
            -Wl,--print-memory-usage -specs=nosys.specs

B := build
# walk.o before game.o: the templates both instantiate (pmove's tick, hop::lite's traces) are kept
# from the first object that has them, and walk.o's are its -O3 ARM ones.
OBJS := $(B)/crt0.o $(B)/hull_walk.o $(B)/walk.o $(B)/game.o $(B)/loop.o $(B)/render.o $(B)/ground.o $(B)/ground_arm.o \
        $(B)/span_arm.o $(B)/hud.o $(B)/sprites.o $(B)/sprites_gba.o $(B)/sound_gba.o $(B)/fixed16_gba.o $(B)/fixed16_gba_s.o $(B)/gamedata.o

all: $(B)/wanderyn.gba

$(B):
	mkdir -p $@

$(B)/tables.h: $(NT)/gen_tables.py | $(B)
	$(PYTHON) $< $@

# The maps and their hulls, little-endian. The island keeps its margin of sea:
# the ARM ground loop reads past the island's cells.
$(B)/grow_ground: $(NT)/grow_ground.cpp $(NE)/map.h | $(B)
	$(HOSTCXX) -O2 -std=c++17 -Wall -Wextra $(AXES) -I$(HOP)/include -I$(HOP_GODOT)/src -I$(NE) $< -o $@

$(B)/cathedral.bin: $(NT)/convert.py $(THINGS) $(NT)/axes.py $(MAP_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(NT)/convert.py --things $(THINGS) $(MAP_BSP) $(MAP_WAD) -o $@

$(B)/island.bin: $(NT)/convert.py $(THINGS) $(NT)/axes.py $(NT)/ground.py $(B)/grow_ground $(ISLAND_BSP) $(ISLAND_GROUND) $(MAP_WAD) | $(B)
	$(PYTHON) $(NT)/convert.py --things $(THINGS) $(ISLAND_BSP) $(MAP_WAD) $(ISLAND_ARGS) -o $@

$(B)/cathedral_hulls.bin: $(NT)/convert_hulls.py $(NT)/axes.py $(MAP_BSP) | $(B)
	$(PYTHON) $< $(MAP_BSP) -o $@

$(B)/island_hulls.bin: $(NT)/convert_hulls.py $(NT)/axes.py $(ISLAND_BSP) | $(B)
	$(PYTHON) $< $(ISLAND_BSP) -o $@

# The sprites (src/sprites_gba.h): native/wanderyn/maps.mk's SHEETS, little-endian, in a resource pack
# (extern/lite-godot/src/resources.h) read in place; and the credits (CREDITS there), to fit the screen.
$(B)/sheet_%.bin: %.png %.json $(NT)/sprites.py $(NW)/maps.mk | $(B)
	$(PYTHON) $(NT)/sprites.py $< --anims $(ANIMS) -o $@

define credit_rule
$(B)/credits$(1).bin: ../assets/textures/wanderynCredits$(word $(1),$(CREDITS)).bmp $(NT)/image.py | $(B)
	$(PYTHON) $(NT)/image.py $$< --size 240 160 -o $$@
endef
$(foreach n,$(CREDIT_N),$(eval $(call credit_rule,$(n))))

# The sound (src/sound_gba.h): each map's music and the story's (story_manager.gd's MUSIC, named as
# game.cpp's music_of asks), and the soldiers' lines (named as the recordings), 8-bit, by ffmpeg.
MUSIC := music_island=MarkusSchneiderLordoftheRings music_cathedral=glynRBrownGordianTombAdventures \
         music_battle=taximCooperationDemo music_fallen=fallen
MUSIC_N := $(foreach m,$(MUSIC),$(word 1,$(subst =, ,$(m))))
VOICES := $(basename $(notdir $(wildcard ../assets/voices/*Line*.ogg)))
define music_rule
$(B)/snd_$(word 1,$(subst =, ,$(1))).bin: ../assets/music/$(word 2,$(subst =, ,$(1))).ogg tools/sound.py | $(B)
	$(PYTHON) tools/sound.py $$< -o $$@
endef
$(foreach m,$(MUSIC),$(eval $(call music_rule,$(m))))
$(B)/snd_%.bin: ../assets/voices/%.ogg tools/sound.py | $(B)
	$(PYTHON) tools/sound.py $< -o $@
SOUNDS := $(MUSIC_N) $(VOICES)

$(B)/resources.res: $(NT)/resources.py $(foreach s,$(SHEETS),$(B)/sheet_$(s).bin) $(foreach n,$(CREDIT_N),$(B)/credits$(n).bin) \
                    $(foreach s,$(SOUNDS),$(B)/snd_$(s).bin)
	$(PYTHON) $(NT)/resources.py $(foreach s,$(SHEETS),$(s)=$(B)/sheet_$(s).bin) \
	    $(foreach n,$(CREDIT_N),credits$(n)=$(B)/credits$(n).bin) $(foreach s,$(SOUNDS),$(s)=$(B)/snd_$(s).bin) -o $@

DATA := $(B)/island.bin $(B)/island_hulls.bin $(B)/cathedral.bin $(B)/cathedral_hulls.bin $(B)/resources.res
$(B)/gamedata.o: src/gamedata.S $(DATA)
	$(CC) $(ARCH) -DISLAND_BLOB='"$(B)/island.bin"' -DISLAND_HULLS='"$(B)/island_hulls.bin"' \
		-DCATHEDRAL_BLOB='"$(B)/cathedral.bin"' -DCATHEDRAL_HULLS='"$(B)/cathedral_hulls.bin"' \
		-DRESOURCE_PACK='"$(B)/resources.res"' -c $< -o $@

HDRS := src/*.h $(NE)/*.h $(NW)/*.h $(B)/tables.h

# The renderer's arrays with an entry for each face, node and leaf: as big as the ROM's maps need.
$(B)/map_limits.h: $(NT)/map_limits.py $(B)/island.bin $(B)/cathedral.bin
	$(PYTHON) $< $(B)/island.bin $(B)/cathedral.bin -o $@
$(B)/render.o: $(B)/map_limits.h
$(B)/render.o: CXXFLAGS += -DMAP_LIMITS='"map_limits.h"'

# The renderer and the ground are ARM code: the renderer runs from IWRAM's 32-bit bus, and the
# ground's hot loops are in IWRAM (.iwram), the rest in the cartridge.
$(B)/render.o $(B)/ground.o: $(B)/%.o: $(NE)/%.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -marm -fno-tree-loop-distribute-patterns -c $< -o $@

# The walk (pmove and hop::lite) is ARM code too, at -O3, run from the cartridge: faster there than
# Thumb, for all the 32-bit bus it lacks.
$(B)/walk.o: $(NE)/walk.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -marm -O3 -c $< -o $@

# The hull walk the traces share, in IWRAM (src/hull_walk.cpp, src/gba.ld).
$(B)/hull_walk.o: src/hull_walk.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -marm -Os -c $< -o $@

# The game, with the creatures' walks and their line of sight, is ARM too: Thumb has no 32 x 32 -> 64
# multiply, so each fixed16 product, and each divide by a constant, would be a library call.
$(B)/game.o: $(NW)/game.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -marm -c $< -o $@
$(B)/loop.o: $(NE)/loop.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -marm -c $< -o $@

# Everything else is Thumb, in the cartridge.
$(B)/%.o: $(NE)/%.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -mthumb -c $< -o $@

$(B)/%.o: src/%.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -mthumb -c $< -o $@

$(B)/%.o: src/%.s | $(B)
	$(CC) $(ARCH) -c $< -o $@

$(B)/fixed16_gba_s.o: src/fixed16_gba.s | $(B)
	$(CC) $(ARCH) -c $< -o $@

$(B)/wanderyn.elf: $(OBJS) $(B)/platform_gba.o src/gba.ld
	$(CXX) $(LDFLAGS) $(OBJS) $(B)/platform_gba.o -lstdc++ -lc -lgcc -o $@ -Wl,-Map,$(B)/wanderyn.map

$(B)/wanderyn.gba: $(B)/wanderyn.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYN
ifneq ($(GBAFIX),)
	$(GBAFIX) -tWANDERYN -cWNDR $@
endif
	@$(CROSS)size $<

# The check: the same ROM with the simulator's scripts for the keys and a clock that moves 1/30 s
# a frame (GBA_CHECK in src/platform_gba.cpp, src/check_gba.h), run in mGBA by tools/mgba_run.c,
# which saves the frames the scripts ask for: build/check.png (the walk), build/story.png and
# build/props.png. The walk's hash on each map comes from the ROM's log and from the PC
# (../extern/lite-godot/pc/walk_hash.cpp), and must agree; the story's steps must be the simulator's
# (tools/story_steps.txt: the lines `cg50_sim ... story` prints).
$(B)/platform_gba_check.o: src/platform_gba.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -mthumb -DGBA_CHECK -c $< -o $@

$(B)/check.elf: $(OBJS) $(B)/platform_gba_check.o src/gba.ld
	$(CXX) $(LDFLAGS) $(OBJS) $(B)/platform_gba_check.o -lstdc++ -lc -lgcc -o $@

$(B)/check.gba: $(B)/check.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNCHK

# libmgba: where the system has it, or Homebrew's (on a Mac).
BREW     := $(shell brew --prefix 2>/dev/null)
MGBA_FLAGS ?= $(if $(wildcard $(BREW)/include/mgba),-I$(BREW)/include -L$(BREW)/lib)
$(B)/mgba_run: tools/mgba_run.c | $(B)
	$(HOSTCC) -O2 -Wall $(MGBA_FLAGS) $< -o $@ -lmgba

$(B)/walk_hash: $(NP)/walk_hash.cpp $(NE)/walk.cpp $(NE)/*.h $(NW)/player_config.h $(B)/tables.h
	$(HOSTCXX) -O2 -std=c++20 -Wall -Wextra -Wno-unused-parameter $(AXES) -I$(NE) -I$(NW) -Ibuild -I$(HOP)/include -I$(HOP_GODOT)/src \
		-I$(PMOVE)/src $(NP)/walk_hash.cpp $(NE)/walk.cpp -o $@

check: $(B)/check.gba $(B)/mgba_run $(B)/walk_hash
	rm -rf $(B)/check && mkdir -p $(B)/check
	$(B)/mgba_run $(B)/check.gba $(B)/check | tee $(B)/check.txt
	@{ $(B)/walk_hash island $(B)/island.bin $(B)/island_hulls.bin; \
	   $(B)/walk_hash cathedral $(B)/cathedral.bin $(B)/cathedral_hulls.bin; } > $(B)/walk_hash.txt
	@diff <(grep '^WALK_HASH' $(B)/check.txt) $(B)/walk_hash.txt > /dev/null && \
		echo "the walk's hashes: the GBA and the PC agree" || { echo "WALK_HASH DIFFERS"; exit 1; }
	@grep -q '^CATHEDRAL' $(B)/check.txt && echo "the story took the player into the cathedral" || \
		{ echo "THE CATHEDRAL WAS NOT ENTERED"; exit 1; }
	@diff <(grep '^frame [0-9]*: story step' $(B)/check.txt) tools/story_steps.txt > /dev/null && \
		echo "the story took the same steps as the simulator's" || { echo "THE STORY DIFFERS"; exit 1; }
	@grep -q '^ENDED' $(B)/check.txt && grep -q '^RESTARTED' $(B)/check.txt && \
		echo "after the credits, a button starts the game again" || { echo "THE GAME DID NOT START AGAIN"; exit 1; }
	$(PYTHON) $(NT)/contact_sheet.py $(B)/check.png 3 $(B)/check/frame*.ppm
	$(PYTHON) $(NT)/contact_sheet.py $(B)/story.png 4 $(B)/check/story*.ppm
	$(PYTHON) $(NT)/contact_sheet.py $(B)/props.png 4 $(B)/check/prop*.ppm
	$(PYTHON) $(NT)/contact_sheet.py $(B)/fight.png 6 $(B)/check/fight*.ppm
	$(PYTHON) $(NT)/contact_sheet.py $(B)/end.png 3 $(B)/check/end*.ppm

# The demo: the same ROM with the autopilot for the keys and the check's clock (GBA_DEMO in
# src/platform_gba.cpp, src/demo_gba.h), each frame it shows saved by tools/mgba_run.c and made
# into a video by tools/demo.sh.
$(B)/platform_gba_demo.o: src/platform_gba.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) -mthumb -DGBA_DEMO -c $< -o $@

$(B)/demo.elf: $(OBJS) $(B)/platform_gba_demo.o src/gba.ld
	$(CXX) $(LDFLAGS) $(OBJS) $(B)/platform_gba_demo.o -lstdc++ -lc -lgcc -o $@

$(B)/demo.gba: $(B)/demo.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYNDEMO

demo: $(B)/demo.gba $(B)/mgba_run
	tools/demo.sh

# Each map's cameras on the PC, by the same renderer: what the GBA draws, pixel for pixel.
$(B)/native: $(NE)/render.cpp $(NE)/ground.cpp $(NE)/hud.cpp $(NP)/main.cpp $(NE)/*.h $(B)/tables.h
	$(HOSTCXX) -O2 -g -std=c++20 -Wall -I$(NE) -Ibuild \
		$(NE)/render.cpp $(NE)/ground.cpp $(NE)/hud.cpp $(NP)/main.cpp -o $@

shots: $(B)/native $(B)/cathedral.bin $(B)/island.bin
	rm -rf $(B)/shots $(B)/island_shots && mkdir -p $(B)/shots $(B)/island_shots
	$(B)/native $(B)/cathedral.bin $(B)/shots > $(B)/shots/stats.txt
	$(B)/native $(B)/island.bin $(B)/island_shots > $(B)/island_shots/stats.txt
	$(PYTHON) $(NT)/contact_sheet.py $(B)/shots.png 8 $(B)/shots/cam*.ppm
	$(PYTHON) $(NT)/contact_sheet.py $(B)/island_shots.png 8 $(B)/island_shots/cam*.ppm

clean:
	rm -rf $(B)

.PHONY: all check demo shots clean
