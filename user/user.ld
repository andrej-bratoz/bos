/* Memory layout of a user program. The kernel's ELF loader gives each segment
   its own permissions, so each one starts on a new page. */
OUTPUT_FORMAT(elf64-x86-64)
ENTRY(_start)

PHDRS {
    text    PT_LOAD FLAGS(5);   /* read + execute */
    rodata  PT_LOAD FLAGS(4);   /* read */
    data    PT_LOAD FLAGS(6);   /* read + write */
    tls     PT_TLS FLAGS(4);    /* initial values of _Thread_local variables */
}

SECTIONS {
    . = 0x400000;
    .text : { *(.text .text.*) } :text

    . = ALIGN(0x1000);
    .rodata : { *(.rodata .rodata.*) } :rodata
    .init_array : {
        __init_array_start = .;
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
        KEEP(*(.init_array))
        __init_array_end = .;
    } :rodata

    . = ALIGN(0x1000);
    /* Copied for every thread by libc/thread.c. .tbss takes up no room here. */
    .tdata : { *(.tdata .tdata.*) } :data :tls
    .tbss : { *(.tbss .tbss.*) } :data :tls
    __tls_start = ADDR(.tdata);
    __tls_file_size = SIZEOF(.tdata);
    __tls_size = ADDR(.tbss) + SIZEOF(.tbss) - ADDR(.tdata);

    .data : { *(.data .data.*) *(.got .got.*) } :data
    .bss : { *(.bss .bss.*) *(COMMON) } :data

    /DISCARD/ : { *(.eh_frame*) *(.note .note.*) *(.comment) }
}
