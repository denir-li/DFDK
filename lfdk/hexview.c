/*
 * LFDK - Linux Firmware Debug Kit
 * File: hexview.c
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


#define BLINK_FRAMES    128


HexEdit hex_edit;


int hex_digit( int key ) {

    if( (key >= '0') && (key <= '9') ) {

        return key - '0';
    }
    if( (key >= 'a') && (key <= 'f') ) {

        return key - 'a' + 10;
    }
    if( (key >= 'A') && (key <= 'F') ) {

        return key - 'A' + 10;
    }

    return -1;
}


int hex_blink( void ) {

    static unsigned int counter = 0;

    return (counter++ / BLINK_FRAMES) % 2 ? YELLOW_RED : YELLOW_BLACK;
}


/*
 * Cursor movement and value input. Returns 1 when Enter confirmed a value,
 * to be written at offset hex_edit.row * 16 + hex_edit.col.
 */
int hex_key( int key ) {

    HexEdit *e = &hex_edit;
    int digit = hex_digit( key );

    if( digit >= 0 ) {

        if( !e->input ) {

            e->value = 0;
            e->input = 1;
        }

        e->value = (e->value << 4) | digit;
        return 0;
    }

    switch( key ) {

        case HKEY_UP:       if( e->row > 0 )    e->row--;   break;
        case HKEY_DOWN:     if( e->row < 15 )   e->row++;   break;
        case HKEY_LEFT:     if( e->col > 0 )    e->col--;   break;
        case HKEY_RIGHT:    if( e->col < 15 )   e->col++;   break;
        case HKEY_PGUP:
        case HKEY_PGDN:     break;

        case HKEY_ENTER:
            if( e->input ) {

                e->input = 0;
                return 1;
            }
            return 0;

        default:
            return 0;
    }

    // Moving away drops an unconfirmed value
    e->input = 0;
    return 0;
}


void hex_offsets( int base ) {

    int i;

    tui_text( 4, 1, RED_BLUE, "0000" );
    for( i = 0 ; i < LFDK_BYTE_PER_LINE ; i++ ) {

        tui_hex( 4, 6 + i * 3, RED_BLUE, i, 2 );
        tui_hex( 5 + i, 1, RED_BLUE, base + i * LFDK_BYTE_PER_LINE, 4 );
    }
}


void hex_bytes( const uint8_t *buf ) {

    int i, j, attr;
    uint8_t value;

    for( i = 0 ; i < LFDK_BYTE_PER_LINE ; i++ ) {

        for( j = 0 ; j < LFDK_BYTE_PER_LINE ; j++ ) {

            value = buf[ i * LFDK_BYTE_PER_LINE + j ];
            attr = value ? YELLOW_BLUE : WHITE_BLUE;

            if( (i == hex_edit.row) && (j == hex_edit.col) ) {

                if( hex_edit.input ) {

                    value = hex_edit.value;
                    attr = hex_blink();
                }
                else {

                    attr = BLACK_YELLOW;
                }
            }

            tui_hex( 5 + i, 6 + j * 3, attr, value, 2 );
        }
    }
}


void hex_ascii( const uint8_t *buf ) {

    char line[ 2 ] = { 0, 0 };
    int i;

    tui_text( 4, 58, CYAN_BLUE, "0123456789ABCDEF" );
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        line[ 0 ] = ((buf[ i ] >= '!') && (buf[ i ] <= '~')) ? (char)buf[ i ] : '.';
        tui_text( 5 + i / LFDK_BYTE_PER_LINE, 58 + i % LFDK_BYTE_PER_LINE, CYAN_BLUE, line );
    }
}
