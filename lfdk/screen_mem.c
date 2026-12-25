/*
 * LFDK - Linux Firmware Debug Kit
 * File: screen_mem.c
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
#include "hal.h"
#include "lfdk.h"


static uint8_t buf[ HAL_PAGE_SIZE ];

static uint64_t phyaddr;
static unsigned int ioaddr;
static int mem_input, io_input;     /* 1: address input, 2: digits typed */


static int cursor( void ) {

    return hex_edit.row * LFDK_BYTE_PER_LINE + hex_edit.col;
}


static void show( void ) {

    hex_offsets( 0 );
    hex_bytes( buf );
    hex_ascii( buf );
}


static void blank( void ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = 0xff;
    }
}


void mem_enter( void ) {

    mem_input = 1;
}


int mem_screen( int key ) {

    int col, digit = hex_digit( key );
    uint64_t limit = (hal_caps() & HAL_CAP_MEM64) ? ~(uint64_t)0 : 0xffffffff;

    if( mem_input ) {

        if( key == HKEY_ENTER ) {

            mem_input = 0;
        }
        else if( digit >= 0 ) {

            // The first digit starts a new address
            phyaddr = (mem_input == 1) ? 0 : phyaddr;
            phyaddr = ((phyaddr << 4) | digit) & limit;
            mem_input = 2;
        }
    }
    else {

        if( key == HKEY_PGDN ) {

            phyaddr = ((limit - phyaddr) >= HAL_PAGE_SIZE) ? phyaddr + HAL_PAGE_SIZE : 0;
        }
        else if( key == HKEY_PGUP ) {

            // Before address 0 comes the top of 4GB, where the firmware is
            phyaddr = (phyaddr >= HAL_PAGE_SIZE) ? phyaddr - HAL_PAGE_SIZE : 0xffffff00;
        }

        if( hex_key( key ) && hal_mem_write8( phyaddr + cursor(), hex_edit.value ) ) {

            return 1;
        }
    }

    if( mem_input ) {

        blank();
    }
    else if( hal_mem_read_page( phyaddr, buf ) ) {

        return 1;
    }

    col = tui_text( 22, 0, WHITE_BLUE, "Type: Memory    Address: " );
    col = tui_hex( 22, col, mem_input ? hex_blink() : WHITE_BLUE, phyaddr, (phyaddr >> 32) ? 16 : 8 );
    tui_text( 22, col, WHITE_BLUE, "h" );

    show();
    return 0;
}


void io_enter( void ) {

    io_input = 1;
}


int io_screen( int key ) {

    int col, digit = hex_digit( key );

    if( io_input ) {

        if( key == HKEY_ENTER ) {

            io_input = 0;
        }
        else if( digit >= 0 ) {

            ioaddr = (io_input == 1) ? 0 : ioaddr;
            ioaddr = ((ioaddr << 4) | digit) & 0xffff;
            io_input = 2;
        }
    }
    else {

        if( key == HKEY_PGDN ) {

            ioaddr = (ioaddr + HAL_PAGE_SIZE) & 0xffff;
        }
        else if( key == HKEY_PGUP ) {

            ioaddr = (ioaddr - HAL_PAGE_SIZE) & 0xffff;
        }

        if( hex_key( key ) && hal_io_write8( ioaddr + cursor(), hex_edit.value ) ) {

            return 1;
        }
    }

    if( io_input ) {

        blank();
    }
    else if( hal_io_read_page( ioaddr, buf ) ) {

        return 1;
    }

    col = tui_text( 22, 0, WHITE_BLUE, "Type: I/O Space Address:     " );
    col = tui_hex( 22, col, io_input ? hex_blink() : WHITE_BLUE, ioaddr, 4 );
    tui_text( 22, col, WHITE_BLUE, "h" );

    show();
    return 0;
}


int cmos_screen( int key ) {

    if( hex_key( key ) && hal_cmos_write8( cursor(), hex_edit.value ) ) {

        return 1;
    }

    if( hal_cmos_read_page( buf ) ) {

        return 1;
    }

    tui_text( 22, 0, WHITE_BLUE, "Type: CMOS" );

    show();
    return 0;
}
