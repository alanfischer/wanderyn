# Wanderyn GBA renderer spike.
#
#   make            build/wanderyn.gba (the ROM) and build/native (the PC renderer)
#   make bench      run the ROM headless in mGBA, print per-camera timings and the summary
#   make shots      render every benchmark camera on the PC into build/shots.png
#
# Needs: arm-none-eabi-gcc (devkitARM's or a distribution's), python3 with numpy and Pillow,
# a host C++ compiler, and libmgba (headers and library) for `make bench`.
# For a real cart, have devkitPro's gbafix on PATH: it writes the logo hardware checks.

CROSS    ?= arm-none-eabi-
CC       := $(CROSS)gcc
CXX      := $(CROSS)g++
OBJCOPY  := $(CROSS)objcopy
HOSTCXX  ?= g++
HOSTCC   ?= gcc
PYTHON   ?= python3
GBAFIX   := $(shell command -v gbafix 2>/dev/null)

MAP_BSP  ?= ../assets/maps/cathedral.bsp
MAP_WAD  ?= ../assets/maps/textures.wad

ARCH     := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork
CXXFLAGS := $(ARCH) -O2 -std=c++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
            -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
            -Isrc -Ibuild
LDFLAGS  := $(ARCH) -mthumb -nostartfiles -T src/gba.ld -Wl,--gc-sections \
            -Wl,-Map,build/wanderyn.map -Wl,--no-warn-rwx-segments

B := build
OBJS := $(B)/crt0.o $(B)/main_gba.o $(B)/render.o $(B)/hud.o $(B)/mapdata.o

all: $(B)/wanderyn.gba $(B)/native

$(B):
	mkdir -p $@

$(B)/tables.h: tools/gen_tables.py | $(B)
	$(PYTHON) $< $@

$(B)/cathedral.bin: tools/convert.py $(MAP_BSP) $(MAP_WAD) | $(B)
	$(PYTHON) tools/convert.py $(MAP_BSP) $(MAP_WAD) -o $@

# The renderer is ARM code (it runs from IWRAM's 32-bit bus); everything else is Thumb in ROM.
$(B)/render.o: src/render.cpp src/render.h src/map.h $(B)/tables.h
	$(CXX) $(CXXFLAGS) -marm -c $< -o $@

$(B)/%.o: src/%.cpp src/*.h $(B)/tables.h
	$(CXX) $(CXXFLAGS) -mthumb -c $< -o $@

$(B)/crt0.o: src/crt0.s | $(B)
	$(CC) $(ARCH) -c $< -o $@

$(B)/mapdata.o: src/mapdata.s $(B)/cathedral.bin
	$(CC) $(ARCH) -c $< -o $@

$(B)/wanderyn.elf: $(OBJS) src/gba.ld
	$(CXX) $(LDFLAGS) $(OBJS) -lgcc -lc -lgcc -o $@

$(B)/wanderyn.gba: $(B)/wanderyn.elf tools/gbaheader.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/gbaheader.py $@ WANDERYN
ifneq ($(GBAFIX),)
	$(GBAFIX) -tWANDERYN -cWCAT $@
endif
	@$(CROSS)size $<

$(B)/native: src/render.cpp src/hud.cpp native/main.cpp src/*.h $(B)/tables.h
	$(HOSTCXX) -O2 -g -std=c++20 -Wall -Isrc -Ibuild src/render.cpp src/hud.cpp native/main.cpp -o $@

$(B)/mgba_bench: harness/mgba_bench.c
	$(HOSTCC) -O2 -Wall $< -o $@ -lmgba

bench: $(B)/wanderyn.gba $(B)/mgba_bench
	$(B)/mgba_bench $(B)/wanderyn.gba $(B)/mgba_shots

shots: $(B)/native $(B)/cathedral.bin
	mkdir -p $(B)/shots
	$(B)/native $(B)/cathedral.bin $(B)/shots > $(B)/shots/stats.txt
	$(PYTHON) tools/contact_sheet.py $(B)/shots.png 8 $(B)/shots/cam*.ppm

clean:
	rm -rf $(B)

.PHONY: all bench shots clean
