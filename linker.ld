/* SPDX-License-Identifier: GPL-2.0-only */
ENTRY(krnl_stack_change)

PHDRS
{
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
}

SECTIONS
{
    . = 0xffffffff80000000;
    _kernel_vma = .;

    .text : ALIGN(4096) {
        _kernel_text = .;
        *(.text .text.*)
        *(.init.text)
    } :text
    . = ALIGN(4096);
    _kernel_text_end = .;

    .rodata : ALIGN(4096) {
        _kernel_rodata = .;
        *(.rodata .rodata.*)
    } :rodata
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
    } :rodata
    .bug_table : ALIGN(8) {
        __start___bug_table = .;
        KEEP(*(__bug_table))
        __stop___bug_table = .;
    } :rodata
    . = ALIGN(4096);
    _kernel_rodata_end = .;

    .data : ALIGN(4096) {
        _kernel_data = .;
        *(.data .data.*)
    } :data

    .bss : ALIGN(4096) {
        *(COMMON)
        *(.bss .bss.*)
    } :data
    . = ALIGN(4096);
    _kernel_data_end = .;
    _kernel_vma_end = .;

    /DISCARD/ : {
        *(.comment)
        *(.eh_frame)
        *(.note.gnu.build-id)
        *(.note.GNU-stack)
        *(.got .got.plt)
        *(.iplt .igot.plt)
        *(.rela.*)
    }

    .debug_info 0 : { *(.debug_info) }
    .debug_abbrev 0 : { *(.debug_abbrev) }
    .debug_aranges 0 : { *(.debug_aranges) }
    .debug_rnglists 0 : { *(.debug_rnglists) }
    .debug_line 0 : { *(.debug_line) }
    .debug_str 0 : { *(.debug_str) }
    .debug_line_str 0 : { *(.debug_line_str) }
    .debug_frame 0 : { *(.debug_frame) }
}
