/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * Authors:
 *	Nyabsi <nyabsi@sovellus.cc>
 */

MEMORY
{
	/* Below 0x00412000 is Tundra's bootloader. The flash map's application region is 200 KB. */
	FLASH (rx)  : ORIGIN = 0x00412000, LENGTH = 0x00032000

	/* 0x20000000-0x20001FFF: the firmware stores its log here, it is persistent. */
	RAM   (rwx) : ORIGIN = 0x20002000, LENGTH = 0x00025C00

	/* 0x20027C00-0x20027FFF: the stack until FreeRTOS starts. */
}

ENTRY(Reset_Handler)

SECTIONS
{
	/* The bootloader expects the vector table at the start. */
	.text :
	{
		KEEP(*(.vectors))
		*(.text .text.*)
		*(.rodata .rodata.*)
		. = ALIGN(4);
	} > FLASH

	.ARM.exidx :
	{
		*(.ARM.exidx*)
	} > FLASH

	/* .ramfunc holds code that writes the flash, which must run from RAM. */
	.data :
	{
		. = ALIGN(4);
		_sdata = .;
		_sramfunc = .;
		*(.ramfunc .ramfunc.*)
		_eramfunc = .;
		*(.data .data.*)
		. = ALIGN(4);
		_edata = .;
	} > RAM AT > FLASH

	_sidata = LOADADDR(.data);

	.bss (NOLOAD) :
	{
		. = ALIGN(4);
		_sbss = .;
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(4);
		_ebss = .;
	} > RAM

	/* No C++ exceptions, so no unwinding tables. */
	/DISCARD/ :
	{
		*(.ARM.extab*)
	}
}
