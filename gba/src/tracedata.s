@ Spike 0b's data, read in place from ROM: the cathedral's hulls and the trace set.
    .section .rodata
    .align  4
    .global hull_blob
hull_blob:
    .incbin "build/cathedral_hulls.bin"
    .align  4
    .global trace_blob
trace_blob:
    .incbin "build/cathedral_traces.bin"
