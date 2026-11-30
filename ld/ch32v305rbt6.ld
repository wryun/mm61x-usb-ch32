/*
 * Linker script for WCH CH32V305RBT6 (128 KiB zero-wait Flash, 32 KiB SRAM)
 */

__flash_size = 128K;
__ram_size   = 32K;
__stack_size = DEFINED(__STACK_SIZE) ? __STACK_SIZE : 3072;

MEMORY
{
	FLASH (rx) : ORIGIN = 0x00000000, LENGTH = __flash_size
	RAM (xrw)  : ORIGIN = 0x20000000, LENGTH = __ram_size
}

ENTRY(_start)

PROVIDE(_stack_size = __stack_size);

SECTIONS
{
	.init :
	{
		. = ALIGN(4);
		KEEP(*(SORT_NONE(.init)))
		. = ALIGN(4);
	} >FLASH AT>FLASH

	.vector :
	{
		. = ALIGN(4);
		KEEP(*(.vector))
		. = ALIGN(64);
	} >FLASH AT>FLASH

	.text :
	{
		. = ALIGN(4);
		*(.text)
		*(.text.*)
		*(.rodata)
		*(.rodata.*)
		*(.srodata.cst16)
		*(.srodata.cst8)
		*(.srodata.cst4)
		*(.srodata.cst2)
		*(.srodata .srodata.*)
		*(.gnu.linkonce.t.*)
		*(.gnu.linkonce.r.*)
		. = ALIGN(4);
	} >FLASH AT>FLASH

	PROVIDE(_etext = .);

	.data :
	{
		. = ALIGN(4);
		PROVIDE(_data_vma = .);
		*(.data .data.*)
		*(.gnu.linkonce.d.*)
		. = ALIGN(8);
		PROVIDE(__global_pointer$ = . + 0x800);
		*(.sdata .sdata.*)
		*(.sdata2.*)
		*(.gnu.linkonce.s.*)
		. = ALIGN(4);
		PROVIDE(_edata = .);
	} >RAM AT>FLASH

	PROVIDE(_data_lma = LOADADDR(.data));

	.bss (NOLOAD) :
	{
		. = ALIGN(4);
		PROVIDE(_sbss = .);
		*(.sbss*)
		*(.gnu.linkonce.sb.*)
		*(.bss*)
		*(.gnu.linkonce.b.*)
		*(COMMON*)
		. = ALIGN(4);
		PROVIDE(_ebss = .);
	} >RAM

	._stack (NOLOAD) :
	{
		. = ALIGN(8);
		PROVIDE(_end = .);
		PROVIDE(end = .);
		. = . + __stack_size;
		. = ALIGN(8);
	} >RAM

	PROVIDE(_susrstack = ORIGIN(RAM) + LENGTH(RAM) - __stack_size);
	PROVIDE(_eusrstack = ORIGIN(RAM) + LENGTH(RAM));
	ASSERT(_end <= _susrstack, "RAM overflowed into stack region")
}
