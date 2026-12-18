ENTRY(_start)
SECTIONS
{
    . = 0;
    .text : { KEEP(*(.text.head)) *(.text*) }
    .rodata : { *(.rodata*) }
    .data : { *(.data*) }
    . = ALIGN(4096);
    _image_end = .;
    .bss : { _bss_start = .; *(.bss*) *(COMMON) _bss_end = .; }
    /DISCARD/ : { *(.note*) *(.comment*) *(.eh_frame*) }
}
