    .section .rodata
    .align  4
    .global map_blob
map_blob:
    .incbin "build/cathedral.bin"
