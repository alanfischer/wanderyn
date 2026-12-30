# Wanderyn on the GBA: the game the fx-CG50 runs too (../native/wanderyn/game.cpp), on the GBA's side
# of lite-godot's platform.h (its gba/platform_gba.cpp).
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
# Needs what lite-godot's gba/gba.mk lists, ffmpeg, and the git submodules under ../extern (git submodule
# update --init --recursive).

SHELL    := /bin/bash
PYTHON   ?= python3
# The game, shared with the fx-CG50 port (../native, see its README.md): its maps and settings are
# maps.mk's, and the engine (../extern/lite-godot) with how it and the game make a ROM, gba.mk's.
NATIVE   := ../native
NW       := $(NATIVE)/wanderyn
include $(NW)/maps.mk
GAME     := $(NW)
MAPS     := build/island.bin build/cathedral.bin
# The creatures' code is full of 64-bit products.
GAME_ARCH := -marm
include $(LITE)/gba/gba.mk

all: $(B)/wanderyn.gba

# The maps and their hulls, little-endian. The island keeps its margin of sea:
# the ARM ground loop reads past the island's cells. Its sky is a picture (tools/sky.py), clouds drifting
# on the blue of the game's own day (scripts/sky.gd's day_top_color) overhead: ISLAND_SKY_ARGS= for one
# flat colour, which draws faster. The fx-CG50's add-in has no room for the picture.
ISLAND_SKY_ARGS ?= --panorama --sky-top 76 128 204 --sky-drift 30
$(B)/cathedral.bin: $(NT)/convert.py $(NT)/axes.py $(NT)/ground.py $(NT)/sky.py $(MAP_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) $(NT)/convert.py $(MAP_BSP) $(MAP_WAD) -o $@

$(B)/island.bin: $(NT)/convert.py $(NT)/axes.py $(NT)/ground.py $(NT)/sky.py $(B)/grow_ground $(ISLAND_BSP) $(ISLAND_GROUND) $(MAP_WAD) | $(B)
	$(PYTHON) $(NT)/convert.py $(ISLAND_BSP) $(MAP_WAD) $(ISLAND_ARGS) $(ISLAND_SKY_ARGS) -o $@

$(B)/cathedral_hulls.bin: $(NT)/convert_hulls.py $(NT)/axes.py $(MAP_BSP) | $(B)
	$(PYTHON) $< $(MAP_BSP) -o $@

$(B)/island_hulls.bin: $(NT)/convert_hulls.py $(NT)/axes.py $(ISLAND_BSP) | $(B)
	$(PYTHON) $< $(ISLAND_BSP) -o $@

# The sprites (lite-godot's gba/sprites_gba.h): native/wanderyn/maps.mk's SHEETS, little-endian, in a resource pack
# (extern/lite-godot/src/resources.h) read in place; and the credits (CREDITS there), to fit the screen.
$(B)/sheet_%.bin: %.png %.json $(NT)/sprites.py $(NW)/maps.mk | $(B)
	$(PYTHON) $(NT)/sprites.py $< --anims $(ANIMS) -o $@

define credit_rule
$(B)/credits$(1).bin: ../assets/textures/wanderynCredits$(word $(1),$(CREDITS)).bmp $(NT)/image.py | $(B)
	$(PYTHON) $(NT)/image.py $$< --size 240 160 -o $$@
endef
$(foreach n,$(CREDIT_N),$(eval $(call credit_rule,$(n))))

# The sound (lite-godot's gba/sound_gba.h): each map's music and the story's (story_manager.gd's MUSIC, named as
# game.cpp's music_of asks), and the soldiers' lines (named as the recordings), 8-bit, by ffmpeg.
MUSIC := music_island=MarkusSchneiderLordoftheRings music_cathedral=glynRBrownGordianTombAdventures \
         music_battle=taximCooperationDemo music_fallen=fallen
MUSIC_N := $(foreach m,$(MUSIC),$(word 1,$(subst =, ,$(m))))
VOICES := $(basename $(notdir $(wildcard ../assets/voices/*Line*.ogg)))
define music_rule
$(B)/snd_$(word 1,$(subst =, ,$(1))).bin: ../assets/music/$(word 2,$(subst =, ,$(1))).ogg $(NG)/sound.py | $(B)
	$(PYTHON) $(NG)/sound.py $$< -o $$@
endef
$(foreach m,$(MUSIC),$(eval $(call music_rule,$(m))))
$(B)/snd_%.bin: ../assets/voices/%.ogg $(NG)/sound.py | $(B)
	$(PYTHON) $(NG)/sound.py $< -o $@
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

$(eval $(call gba_rom,wanderyn,WANDERYN,,WNDR))

# The check: the same ROM with the simulator's scripts for the keys and a clock that moves 1/30 s
# a frame (GBA_CHECK in lite-godot's platform_gba.cpp, src/check_gba.h), run in mGBA by lite-godot's mgba_run.c,
# which saves the frames the scripts ask for: build/check.png (the walk), build/story.png and
# build/props.png. The walk's hash on each map comes from the ROM's log and from the PC
# (../extern/lite-godot/pc/walk_hash.cpp), and must agree; the story's steps must be the simulator's
# (tools/story_steps.txt: the lines `cg50_sim ... story` prints).
$(eval $(call gba_rom,check,WANDERYNCHK,-DGBA_CHECK))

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
# lite-godot's platform_gba.cpp, src/demo_gba.h), each frame it shows saved by lite-godot's mgba_run.c and made
# into a video by tools/demo.sh.
$(eval $(call gba_rom,demo,WANDERYNDEMO,-DGBA_DEMO))

demo: $(B)/demo.gba $(B)/mgba_run
	tools/demo.sh

# Each map's cameras on the PC, by the same renderer: what the GBA draws, pixel for pixel.
shots: $(B)/native $(B)/cathedral.bin $(B)/island.bin
	rm -rf $(B)/shots $(B)/island_shots && mkdir -p $(B)/shots $(B)/island_shots
	$(B)/native $(B)/cathedral.bin $(B)/shots > $(B)/shots/stats.txt
	$(B)/native $(B)/island.bin $(B)/island_shots > $(B)/island_shots/stats.txt
	$(PYTHON) $(NT)/contact_sheet.py $(B)/shots.png 8 $(B)/shots/cam*.ppm
	$(PYTHON) $(NT)/contact_sheet.py $(B)/island_shots.png 8 $(B)/island_shots/cam*.ppm

.PHONY: check demo shots
