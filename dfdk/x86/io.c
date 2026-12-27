/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/io.c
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
 * I/O ports for platforms where the program may access them directly.
 * 供程式可以直接存取的平台使用的 I/O port 函式。
 */
#include "../hal.h"
#include "x86.h"


/*
 * Writes one I/O port.
 * 寫入一個 I/O port。
 */
int hal_io_write( uint16_t port, uint32_t value, int size ) {

    x86_out( value, port, size );
    return 0;
}


/*
 * Reads one I/O port.
 * 讀取一個 I/O port。
 */
int hal_io_read( uint16_t port, uint32_t *value, int size ) {

    *value = x86_in( port, size );
    return 0;
}


/*
 * Reads 256 bytes of I/O ports, size bytes at a time.
 * 讀取 256 位元組的 I/O port，每次存取 size 位元組。
 */
int hal_io_read_page( uint16_t port, uint8_t *buf, int size ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        hal_put( buf + i, x86_in( port + i, size ), size );
    }

    return 0;
}
