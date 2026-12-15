@ The renderer ROM's map blob, read in place from ROM. The Makefile names the file (MAP_BLOB):
@ the cathedral's, or the island's for `make island`.
    .section .rodata
    .align  4
    .global map_blob
map_blob:
    .incbin MAP_BLOB
