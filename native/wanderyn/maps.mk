# What the builds share: the maps they convert, how the island is converted, the sprite sheets, and
# which way is up: one copy, included by gba/Makefile and cg50/Makefile (and through it
# cg50/CMakeLists.txt). Its paths are from gba/ or cg50/, which sit side by side. The maps'
# paths and settings are ?=, so a make command line can point elsewhere.

# The engine (../extern/lite-godot): its code and its tools; AXES, for every compile, is lite.mk's.
LITE     := ../extern/lite-godot
NE       := $(LITE)/src
NT       := $(LITE)/tools
NP       := $(LITE)/pc
include $(LITE)/lite.mk

# Which of a map's entities are the game's things (convert.py --things), and the animations its sheets
# can have (sprites.py --anims), in anims.h's order.
THINGS   := $(NW)/things.json
ANIMS    := idle,run,talk,roll,stand,attack,leap,die,roar

MAP_BSP  ?= ../assets/maps/cathedral.bsp
MAP_WAD  ?= ../assets/maps/textures.wad
ISLAND_BSP ?= ../assets/maps/island.bsp
ISLAND_GROUND ?= ../assets/models/maps/terrain.glb
# ISLAND_FOG is "START END" in map units, the far plane at END; ISLAND_SKY the sky's RGB.
ISLAND_FOG ?= 1000 2000
ISLAND_SKY ?= 150 180 205
# convert.py's options for the island after its BSP and WAD. $(B)/grow_ground is the including
# Makefile's: it grows the floor each hull walks on (lite-godot's tools/grow_ground.cpp).
ISLAND_ARGS = --ground $(ISLAND_GROUND) --sky-rgb $(ISLAND_SKY) --fog $(ISLAND_FOG) --grow-ground $(B)/grow_ground

# The resource pack's sprites (lite-godot's src/resources.h): the soldiers', darklings', golem's, props'
# and fires', a sheet to an entry, every sheet native/tools/render_sprites.gd has rendered from the
# game's scenes into these folders. Each build packs them in its own byte order.
SPRITE_DIRS := ../assets/sprites/Soldier ../assets/sprites/Props ../assets/sprites/Fire ../assets/sprites/Darkling \
	../assets/sprites/Golem
SHEETS := $(basename $(notdir $(foreach d,$(SPRITE_DIRS),$(wildcard $(d)/*.png))))
vpath %.png $(SPRITE_DIRS)
vpath %.json $(SPRITE_DIRS)

# The credits' six screens (lite-godot's tools/image.py's pictures, each build at its screen's size), in
# the order the game shows them (story_manager.gd's: its fifth and sixth pictures the other way
# round), as credits1 to credits6: credits n is ../assets/textures/wanderynCredits$(word n,$(CREDITS)).bmp.
CREDITS := 1 2 3 4 6 5
CREDIT_N := 1 2 3 4 5 6
