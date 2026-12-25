/*
 * DFDK - Denir Firmware Debug Kit
 * File: buffer.c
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
/*
 * Shows data that was read as a whole, such as a UEFI variable. Read only.
 */
#include "hal.h"
#include "dfdk.h"


uint8_t buf_data[ BUF_SIZE ];

static uint32_t length;
static int id, page;
static const char *title, *file;


/* After buf_data was filled. The texts have to stay where they are. */
void buf_open( int new_id, uint32_t len, const char *new_title, const char *file_name ) {

    id = new_id;
    length = len;
    title = new_title;
    file = file_name;
    page = 0;
    hex_edit.row = hex_edit.col = hex_edit.input = 0;
}


void buf_file_name( char *name ) {

    text_add( name, file );
}


void buf_region( SnapRegion *r ) {

    r->space = SNAP_BUFFER;
    r->bus = id;
    r->dev = 0;
    r->fun = 0;
    r->start = 0;
    r->len = length;
}


void buf_read( uint32_t off, uint8_t *to ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++, off++ ) {

        to[ i ] = (off < length) ? buf_data[ off ] : 0xff;
    }
}


uint32_t buf_offset( void ) {

    return page * HAL_PAGE_SIZE + hex_cursor();
}


void buf_goto( uint32_t off ) {

    page = off / HAL_PAGE_SIZE;
}


/* Returns nonzero if Esc was pressed, to go back to the list */
int buf_screen( int key ) {

    uint8_t now[ HAL_PAGE_SIZE ];
    const uint8_t *old;
    int i, col, pages = length ? (length - 1) / HAL_PAGE_SIZE + 1 : 1;

    hex_width( 0 );

    if( hex_digit( key ) >= 0 ) {

        dfdk_message( "This is read only" );
        key = HKEY_NONE;
    }

    if( key == HKEY_ESC ) {

        return 1;
    }
    else if( (key == HKEY_PGDN) && (page < (pages - 1)) ) {

        page++;
    }
    else if( (key == HKEY_PGUP) && page ) {

        page--;
    }
    else if( (key == HKEY_UP) && !hex_edit.row && page ) {

        page--;
        hex_edit.row = 15;
    }
    else if( (key == HKEY_DOWN) && (hex_edit.row == 15) && (page < (pages - 1)) ) {

        page++;
        hex_edit.row = 0;
    }
    else {

        hex_key( key );
    }

    buf_read( page * HAL_PAGE_SIZE, now );
    snap_view( SNAP_BUFFER, id, 0, 0, 0, length );
    old = snap_old( SNAP_BUFFER, id, 0, 0, page * HAL_PAGE_SIZE, now );

    tui_textn( 1, 1, CYAN_BLUE, title, 78 );
    hex_offsets( page * HAL_PAGE_SIZE, page * HAL_PAGE_SIZE );
    hex_bytes( now, old );
    hex_ascii( now );

    // Nothing behind the end
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        if( (uint32_t)(page * HAL_PAGE_SIZE + i) >= length ) {

            tui_text( 5 + i / 16, 58 + i % 16, CYAN_BLUE, " " );
            if( i != hex_cursor() ) {

                tui_text( 5 + i / 16, 6 + (i % 16) * 3, WHITE_BLUE, "  " );
            }
        }
    }

    col = tui_text( 22, 0, WHITE_BLUE, "Length: " );
    col = tui_hex( 22, col, WHITE_BLUE, length, 8 );
    col = tui_text( 22, col, WHITE_BLUE, "h    Page: " );
    col = tui_hex( 22, col, WHITE_BLUE, page, 2 );
    col = tui_text( 22, col, WHITE_BLUE, " of " );
    col = tui_hex( 22, col, WHITE_BLUE, pages - 1, 2 );
    tui_text( 22, col, WHITE_BLUE, "    Read only, Esc: list" );

    snap_draw( old, now );
    return 0;
}
