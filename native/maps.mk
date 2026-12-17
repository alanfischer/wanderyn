# The maps the builds convert, and how the island is converted: one copy, included by
# gba/Makefile and cg50/Makefile (and through it cg50/CMakeLists.txt). Its paths are from gba/ or
# cg50/, which sit side by side. Each is ?=, so a make command line can point elsewhere.
MAP_BSP  ?= ../assets/maps/cathedral.bsp
MAP_WAD  ?= ../assets/maps/textures.wad
ISLAND_BSP ?= ../assets/maps/island.bsp
ISLAND_GROUND ?= ../assets/models/maps/terrain.glb
# ISLAND_FOG is "START END" in map units, the far plane at END; ISLAND_SKY the sky's RGB.
ISLAND_FOG ?= 1000 2000
ISLAND_SKY ?= 150 180 205
# convert.py's options for the island after its BSP and WAD. $(B)/grow_ground is the including
# Makefile's: it grows the floor each hull walks on (tools/grow_ground.cpp).
ISLAND_ARGS = --ground $(ISLAND_GROUND) --sky-rgb $(ISLAND_SKY) --fog $(ISLAND_FOG) --grow-ground $(B)/grow_ground
