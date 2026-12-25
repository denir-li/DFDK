/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/cmos.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir.li@gmail.com>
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
#include "../hal.h"
#include "x86.h"


#define CMOS_ADDR_PORT      0x70
#define CMOS_DATA_PORT      0x71


int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    x86_outb( idx, CMOS_ADDR_PORT );
    x86_outb( value, CMOS_DATA_PORT );
    return 0;
}


int hal_cmos_read_page( uint8_t *buf ) {

    int i;

    // The timer interrupt may use the index register too
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        x86_outb( i, CMOS_ADDR_PORT );
        buf[ i ] = x86_inb( CMOS_DATA_PORT );
    }

    // Bit 7 of the index masks NMI, do not leave it set
    x86_outb( 0x0d, CMOS_ADDR_PORT );
    x86_inb( CMOS_DATA_PORT );
    return 0;
}
