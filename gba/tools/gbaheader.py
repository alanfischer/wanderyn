#!/usr/bin/env python3
"""Fill in a GBA ROM header's title, fixed byte and complement checksum, and pad the ROM.

    gbaheader.py ROM.gba TITLE

This is enough for emulators. Real hardware also checks the Nintendo logo at 0x04, which this
does not write: for a cart, run devkitPro's `gbafix` instead (the Makefile does when it can).
"""
import sys

path, title = sys.argv[1], sys.argv[2]
rom = bytearray(open(path, "rb").read())
rom[0xA0:0xAC] = title.upper().encode()[:12].ljust(12, b"\0")
rom[0xAC:0xB0] = b"WCAT"
rom[0xB0:0xB2] = b"00"
rom[0xB2] = 0x96
rom[0xB3:0xBD] = bytes(10)
rom[0xBD] = (-(sum(rom[0xA0:0xBD]) + 0x19)) & 0xFF
rom += bytes(-len(rom) % 256)
# mGBA takes a ROM of 256 KB or less for a multiboot image and runs it from EWRAM, where this
# code, linked for the cart, hangs. Carts don't care about the size.
if len(rom) <= 256 * 1024:
    rom += bytes(256 * 1024 + 256 - len(rom))
open(path, "wb").write(rom)
