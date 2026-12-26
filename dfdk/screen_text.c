/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_text.c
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
/*
 * Text that explains registers, made again every second. PCI devices and the
 * TCO watchdog use it.
 */
#include "hal.h"
#include "dfdk.h"


#define ROWS        20
#define WIDTH       79
#define TAB         2           /* narrow, so that fewer lines have to be split */
#define FURTHER     4
#define MAX_LINES   4096


typedef struct {

    uint16_t    start;          /* in the text */
    uint8_t     len;
    uint8_t     col;

} Line;

static Line lines[ MAX_LINES ];
static int count, top, bar;

static const char *text = "";
static uint32_t text_len;
static int stale;               /* read it now */
static const char *other_name;  /* file, if it is not a PCI device */


void text_enter( void ) {

    top = bar = 0;
    stale = 1;
}


void text_file_name( const SnapRegion *r, char *name ) {

    if( r->bus < 0 ) {

        text_add( name, other_name );
        return;
    }

    name = text_hex( name, r->bus, 2 );
    name = text_add( name, "_" );
    name = text_hex( name, r->dev, 2 );
    name = text_add( name, "_" );
    name = text_hex( name, r->fun, 1 );
    text_add( name, ".TXT" );
}


/* 256 bytes for saving */
void text_read( uint32_t off, uint8_t *to ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++, off++ ) {

        to[ i ] = (off < text_len) ? text[ off ] : 0;
    }
}


/* Long lines go on in the next one, a bit more to the right */
static void split_lines( void ) {

    uint32_t at = 0, end, cut;
    int col, room;

    count = 0;
    while( text[ at ] && (count < MAX_LINES) ) {

        for( col = 0 ; text[ at ] == '\t' ; at++ ) {

            col += TAB;
        }
        for( end = at ; text[ end ] && (text[ end ] != '\n') ; end++ );

        do {

            room = WIDTH - col;
            cut = end;
            if( (cut - at) > (uint32_t)room ) {

                for( cut = at + room ; (cut > at) && (text[ cut ] != ' ') ; cut-- );
                if( cut == at ) {

                    cut = at + room;
                }
            }

            lines[ count ].start = at;
            lines[ count ].len = cut - at;
            lines[ count ].col = col;
            if( cut == end ) {

                col = 0;
            }
            else if( !count || (lines[ count - 1 ].start + lines[ count - 1 ].len + 1 != (int)at) ) {

                col += FURTHER;
            }
            count++;

            for( at = cut ; (at < end) && (text[ at ] == ' ') ; at++ );

        } while( (at < end) && (count < MAX_LINES) );

        at = end + (text[ end ] == '\n');
    }
}


/* One line for the screen. A tab within it, after a name, becomes a space. */
static const char *line_text( const Line *l ) {

    static char line[ WIDTH + 1 ];
    int i;

    for( i = 0 ; i < l->len ; i++ ) {

        line[ i ] = (text[ l->start + i ] == '\t') ? ' ' : text[ l->start + i ];
    }
    line[ i ] = 0;
    return line;
}


int text_find( void ) {

    int i, at;

    for( i = 1 ; i <= count ; i++ ) {

        at = (top + bar + i) % count;
        if( find_in( line_text( &lines[ at ] ) ) ) {

            list_goto( at, count, ROWS, &top, &bar );
            return 1;
        }
    }

    return 0;
}


/* Tabs are spaces here, so what begins with one tab is in column TAB */
static int is_capability( const Line *l ) {

    return (l->col == TAB) && same_bytes( text + l->start, "Capabilities", (l->len < 12) ? l->len : 12 );
}


/*
 * Nonzero if the text has to be made now, then text_set() has to follow. It
 * has to stay where it is.
 */
int text_due( void ) {

    static int last_sec;
    int hour, min, sec;

    sys_time( &hour, &min, &sec );
    if( !stale && (sec == last_sec) ) {

        return 0;
    }

    last_sec = sec;
    stale = 0;
    return 1;
}


void text_set( const char *new_text ) {

    text = new_text;
    text_len = text_length( text );
    split_lines();
}


/* hint: keys, for the status line */
void text_show( int key, const char *hint ) {

    const Line *l;
    int i, n, attr;

    list_move( key, count, ROWS, &top, &bar );

    for( i = 0 ; (i < ROWS) && ((top + i) < count) ; i++ ) {

        l = &lines[ top + i ];
        attr = (i == bar) ? BLACK_YELLOW : (l->col == 0) ? CYAN_BLUE : is_capability( l ) ? YELLOW_BLUE : WHITE_BLUE;
        tui_text( 1 + i, l->col, attr, line_text( l ) );
    }

    n = tui_text( 22, 0, WHITE_BLUE, "Line " );
    n = tui_dec( 22, n, WHITE_BLUE, top + bar + 1 );
    n = tui_text( 22, n, WHITE_BLUE, " of " );
    n = tui_dec( 22, n, WHITE_BLUE, count );
    tui_text( 22, n + 4, WHITE_BLUE, hint );
}


/* A PCI device */
int text_screen( int bus, int dev, int fun, int len, int key ) {

    static uint8_t config[ 4096 ];
    int i;

    if( text_due() ) {

        for( i = 0 ; i < len ; i += HAL_PAGE_SIZE ) {

            if( hal_pci_read_page( bus, dev, fun, i / HAL_PAGE_SIZE, config + i ) ) {

                return 1;
            }
        }
        text_set( pci_text( bus, dev, fun, config, len ) );
    }

    text_show( key, (len > HAL_PAGE_SIZE) ? "[ ] Device    / Find    S Save    L or Esc: registers"
                                          : "[ ] Device    L or Esc: registers    Only 256 bytes readable" );
    snap_view( SNAP_TEXT, bus, dev, fun, 0, text_len );
    return 0;
}


/* Any other text. The name is for saving it. */
void text_other( int key, const char *hint, const char *file ) {

    other_name = file;
    text_show( key, hint );
    snap_view( SNAP_TEXT, -1, 0, 0, 0, text_len );
}
