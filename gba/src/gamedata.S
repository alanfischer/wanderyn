@ The game's data, read in place from the cartridge: the island and the cathedral (the renderer's
@ blobs) and their collision hulls, and the resource pack with the sprites (sprites.py --gba),
@ little-endian. The Makefile names the files.
    .section .rodata
    .align  4
    .global island_blob
island_blob:
    .incbin ISLAND_BLOB
    .align  4
    .global island_hulls
island_hulls:
    .incbin ISLAND_HULLS
    .align  4
    .global cathedral_blob
cathedral_blob:
    .incbin CATHEDRAL_BLOB
    .align  4
    .global cathedral_hulls
cathedral_hulls:
    .incbin CATHEDRAL_HULLS
    .align  4
    .global resource_pack
resource_pack:
    .incbin RESOURCE_PACK
