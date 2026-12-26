/* SPDX-License-Identifier: GPL-2.0-only */
ENTRY(krnl_stack_change)

SECTIONS
{
    . = 0xffffffff80000000;
    _kernel_vma = .;

    .text : ALIGN(4096) {
        *(.text .text.*)
        *(.init.text)
    }

    .rodata : ALIGN(4096) {
        _rodata_kernel = .;
        *(.rodata .rodata.*)
    }
    .initcalls : ALIGN(8) {
        __initcall_start = .;
        KEEP(*(.initcall0.init))
        KEEP(*(.initcall1.init))
        KEEP(*(.initcall2.init))
        KEEP(*(.initcall3.init))
        KEEP(*(.initcall4.init))
        KEEP(*(.initcall5.init))
        KEEP(*(.initcall6.init))
        KEEP(*(.initcall7.init))
        __initcall_end = .;
    }
    _rodata_kernel_end = .;

    .data : ALIGN(4096) {
        *(.data .data.*)
    }

    .bss : ALIGN(4096) {
        *(COMMON)
        *(.bss .bss.*)
    }

    .bug_table : ALIGN(8) {
        __start___bug_table = .;
        KEEP(*(__bug_table))
        __stop___bug_table = .;
    }

    _kernel_vma_end = .;

    /DISCARD/ : {
        *(.comment)
        *(.eh_frame)
        *(.note.gnu.build-id)
    }
}
