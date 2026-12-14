ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 1024K
    SRAM  (rwx) : ORIGIN = 0x20000000, LENGTH = 124K
    STACK (rw)  : ORIGIN = 0x2001F000, LENGTH = 4K
    CCM   (rw)  : ORIGIN = 0x10000000, LENGTH = 64K
}

PHDRS
{
    flash PT_LOAD FLAGS(5);
    ram   PT_LOAD FLAGS(6);
    stack PT_GNU_STACK FLAGS(6);
}

SECTIONS
{
    .isr_vector : {
        KEEP(*(.isr_vector))
    } > FLASH :flash

    .text : {
        *(.text .text.* .gnu.linkonce.t.*)
        . = ALIGN(4);
    } > FLASH :flash

    .rodata : { *(.rodata .rodata.* .gnu.linkonce.r.*) } > FLASH :flash

    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } > FLASH :flash
    .ARM.exidx : {
        __exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __exidx_end = .;
    } > FLASH :flash

    .preinit_array : {
        . = ALIGN(4);
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } > FLASH :flash

    .init_array : {
        . = ALIGN(4);
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > FLASH :flash

    .fini_array : {
        . = ALIGN(4);
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*)))
        KEEP(*(.fini_array))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > FLASH :flash

    .data : {
        . = ALIGN(8);
        __data_start = .;
        *(.data .data.* .gnu.linkonce.d.*)
        . = ALIGN(8);
        __data_end = .;
    } > SRAM AT > FLASH :ram
    __data_load = LOADADDR(.data);

    .bss (NOLOAD) : {
        . = ALIGN(8);
        __bss_start = .;
        *(.bss .bss.* .gnu.linkonce.b.*)
        *(COMMON)
        . = ALIGN(8);
        __bss_end = .;
    } > SRAM :NONE

    .noinit (NOLOAD) : {
        . = ALIGN(8);
        *(.noinit .noinit.*)
        . = ALIGN(8);
    } > SRAM :NONE

    .heap (NOLOAD) : {
        . = ALIGN(8);
        __heap_start = .;
        . += 0x400;
        __heap_end = .;
    } > SRAM :NONE

    .stack (NOLOAD) : {
        __stack_bottom = .;
        . += LENGTH(STACK);
        __stack_top = .;
    } > STACK :NONE

    ASSERT(ADDR(.isr_vector) == ORIGIN(FLASH), "Invalid vector table address")
    ASSERT(SIZEOF(.isr_vector) == 98 * 4, "Invalid STM32F405 vector table length")
    ASSERT(__heap_end <= __stack_bottom, "Main SRAM overflow")
    ASSERT(__data_load + SIZEOF(.data) <= ORIGIN(FLASH) + LENGTH(FLASH), "Flash overflow")
}
