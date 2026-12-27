/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/link.ld
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir-li@users.noreply.github.com>
 * Modified from LFDK (Linux Firmware Debug Kit) by Denir Li, 2026.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */
ENTRY( _start )

SECTIONS
{
    . = 1M;

    /*
     * Has to be within the first 8KB of the file
     * 必須位於檔案的前 8KB 之內
     */
    .multiboot  : { KEEP( *(.multiboot) ) }
    .text       : { *(.text .text.*) }
    .rodata     : { *(.rodata .rodata.*) }
    .data       : { *(.data .data.*) }
    .bss        : { *(.bss .bss.* COMMON) }

    /DISCARD/   : { *(.comment) *(.note .note.*) *(.eh_frame) }
}
