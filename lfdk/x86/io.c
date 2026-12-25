/*
 * LFDK - Linux Firmware Debug Kit
 * File: x86/io.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir.li@gmail.com>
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
#include "../hal.h"
#include "x86.h"


int hal_io_write8( uint16_t port, uint8_t value ) {

    x86_outb( value, port );
    return 0;
}


int hal_io_read_page( uint16_t port, uint8_t *buf ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = x86_inb( port + i );
    }

    return 0;
}
