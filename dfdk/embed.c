/*
 * DFDK - Denir Firmware Debug Kit
 * File: embed.c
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
/*
 * make EMBED=1: pci.ids inside the program, for when there is no file.
 * To be compiled in the directory of pci.ids.
 *
 * make EMBED=1：將 pci.ids 內建在程式中，供沒有檔案時使用。
 * 必須在 pci.ids 所在的目錄編譯。
 */
#define STRING( x )     STRING2( x )
#define STRING2( x )    #x
#define SYMBOL( x )     STRING( __USER_LABEL_PREFIX__ ) #x

__asm__( ".data\n"
         ".globl " SYMBOL( embed_pciids ) "\n"
         ".globl " SYMBOL( embed_pciids_end ) "\n"
         SYMBOL( embed_pciids ) ":\n"
         ".incbin \"pci.ids\"\n"
         SYMBOL( embed_pciids_end ) ":\n"
         ".byte 0\n"
         ".text\n" );
