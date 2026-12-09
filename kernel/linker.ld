OUTPUT_FORMAT(elf64-x86-64)
ENTRY(kernel_main_bootstrap)

PHDRS {
    text    PT_LOAD;
    rodata  PT_LOAD;
    data    PT_LOAD;
}

SECTIONS {
    . = 0xffffffff80000000;
    __kernel_start = .;

    /* Each part starts on its own page, so vmm_init can give it its own
       permissions: text = read + execute, rodata = read, data/bss = read + write. */
    __text_start = .;
    .text : { *(.text .text.*) } :text
    __text_end = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));
    __rodata_start = .;
    .rodata : { *(.rodata .rodata.*) } :rodata

    /* C++ global constructors, run by boot/entry.cpp */
    .init_array : {
        __init_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
        KEEP(*(.init_array .ctors))
        __init_array_end = .;
    } :rodata
    __rodata_end = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));
    __data_start = .;
    .data : {
        *(.data .data.*)
        KEEP(*(.limine_requests_start))
        KEEP(*(.limine_requests))
        KEEP(*(.limine_requests_end))
    } :data
    .bss : { *(.bss .bss.*) *(COMMON) } :data

    __kernel_end = .;
    /DISCARD/ : { *(.eh_frame*) *(.note .note.*) *(.comment) }
}
