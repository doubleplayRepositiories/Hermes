OUTPUT_FORMAT("elf64-x86-64")
OUTPUT_ARCH(i386:x86-64)
ENTRY(start)

SECTIONS
{
    . = 0x100000;

    __kernel_start = .;

    .text ALIGN(4096) : AT(ADDR(.text))
    {
        __text_start = .;

        KEEP(*(.multiboot))

        *(.text._start)
        *(.text.start)
        *(.text)
        *(.text.*)
        *(.gnu.linkonce.t.*)

        . = ALIGN(8);
        __text_end = .;
    }

    .rodata ALIGN(4096) : AT(ADDR(.rodata))
    {
        __rodata_start = .;

        *(.rodata)
        *(.rodata.*)
        *(.gnu.linkonce.r.*)

        . = ALIGN(8);
        __rodata_end = .;
    }

    .data ALIGN(4096) : AT(ADDR(.data))
    {
        __data_start = .;

        *(.data)
        *(.data.*)
        *(.gnu.linkonce.d.*)

        . = ALIGN(8);
        __data_end = .;
    }

    .bss ALIGN(4096) : AT(ADDR(.bss))
    {
        __bss_start = .;

        *(.bss)
        *(.bss.*)
        *(.gnu.linkonce.b.*)
        *(COMMON)

        . = ALIGN(4096);
        __bss_end = .;
    }

    __kernel_end = .;

    /DISCARD/ :
    {
        *(.comment)
        *(.note.*)
        *(.eh_frame)
        *(.eh_frame_hdr)
        *(.gcc_except_table)
        *(.gnu.version)
        *(.gnu.version_r)
        *(.gnu.version_d)
    }
}
