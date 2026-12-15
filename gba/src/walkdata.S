@ The walk ROM's data, read in place from ROM: the renderer's map blob and the map's hulls. The
@ Makefile names the files (MAP_BLOB, HULL_BLOB), for the map WALK_MAP picks.
    .section .rodata
    .align  4
    .global map_blob
map_blob:
    .incbin MAP_BLOB
    .align  4
    .global hull_blob
hull_blob:
    .incbin HULL_BLOB
