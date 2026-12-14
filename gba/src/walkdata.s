@ The walk ROM's data, read in place from ROM: the renderer's map blob and the cathedral's hulls.
    .section .rodata
    .align  4
    .global map_blob
map_blob:
    .incbin "build/cathedral.bin"
    .align  4
    .global hull_blob
hull_blob:
    .incbin "build/cathedral_hulls.bin"
