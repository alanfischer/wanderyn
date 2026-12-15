/* GBA memory map. Hot code (render.o, ARM) and data go to IWRAM; big buffers to EWRAM. */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(_start)

MEMORY {
    rom   (rx)  : ORIGIN = 0x08000000, LENGTH = 32M
    iwram (rwx) : ORIGIN = 0x03000000, LENGTH = 0x6F00   /* the rest: 4 KB stack, BIOS area */
    ewram (rwx) : ORIGIN = 0x02000000, LENGTH = 256K
}

SECTIONS {
    .text : {
        KEEP(*(.crt0))
        *(.rom_text .rom_text.*)
        *(EXCLUDE_FILE(*render.o) .text EXCLUDE_FILE(*render.o) .text.*)
        *(.glue_7 .glue_7t .v4_bx .vfp11_veneer)
        . = ALIGN(4);
    } > rom
    .rodata : { *(.rodata .rodata.*) . = ALIGN(4); } > rom
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > rom
    .init_array : {
        __init_array_start = .;
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array))
        __init_array_end = .;
    } > rom
    . = ALIGN(4);
    __iwram_lma = .;

    .iwram : AT(__iwram_lma) {
        __iwram_start = .;
        *render.o(.text .text.*)
        *(.iwram .iwram.* .iwram_data)
        *(.data .data.*)
        . = ALIGN(4);
        __iwram_end = .;
    } > iwram
    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > iwram

    __ewram_lma = __iwram_lma + SIZEOF(.iwram);
    .ewram : AT(__ewram_lma) {
        __ewram_start = .;
        *(.ewram .ewram.*)
        . = ALIGN(4);
        __ewram_end = .;
    } > ewram
    .ewram_bss (NOLOAD) : {
        __ewram_bss_start = .;
        *(.ewram_bss .ewram_bss.*)
        . = ALIGN(4);
        __ewram_bss_end = .;
        __end__ = .;
        end = .;
    } > ewram

    /DISCARD/ : { *(.comment) *(.ARM.attributes) }
}
