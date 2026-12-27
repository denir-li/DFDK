/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/cmos.c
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
 * CMOS through ports 70h and 71h, for platforms with I/O privilege.
 * 透過 70h 與 71h 埠存取 CMOS，供具有 I/O 權限的平台使用。
 */
#include "../hal.h"
#include "x86.h"


#define CMOS_ADDR_PORT      0x70
#define CMOS_DATA_PORT      0x71


/*
 * Writes one byte of CMOS.
 * 寫入 CMOS 的一個位元組。
 */
int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    x86_outb( idx, CMOS_ADDR_PORT );
    x86_outb( value, CMOS_DATA_PORT );
    return 0;
}


/*
 * Reads all 256 bytes of CMOS.
 * 讀取 CMOS 全部的 256 位元組。
 */
int hal_cmos_read_page( uint8_t *buf ) {

    int i;

    // The timer interrupt may use the index register too
    // 計時器中斷也可能使用 index 暫存器
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        x86_outb( i, CMOS_ADDR_PORT );
        buf[ i ] = x86_inb( CMOS_DATA_PORT );
    }

    // Bit 7 of the index masks NMI, do not leave it set
    // index 的第 7 位元會遮罩 NMI，不可維持在設定狀態
    x86_outb( 0x0d, CMOS_ADDR_PORT );
    x86_inb( CMOS_DATA_PORT );
    return 0;
}
