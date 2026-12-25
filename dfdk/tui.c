/*
 * DFDK - Denir Firmware Debug Kit
 * File: tui.c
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
#include "hal.h"
#include "dfdk.h"


typedef struct {

    char            ch;
    unsigned char   attr;

} Cell;


static Cell screen[ TUI_ROWS ][ TUI_COLS ];     /* what should be shown */
static Cell shown[ TUI_ROWS ][ TUI_COLS ];      /* what is shown        */


static void put( int row, int col, unsigned char attr, char ch ) {

    if( (row >= 0) && (row < TUI_ROWS) && (col >= 0) && (col < TUI_COLS) ) {

        screen[ row ][ col ].ch = ((ch >= ' ') && (ch <= '~')) ? ch : '?';
        screen[ row ][ col ].attr = attr;
    }
}


void tui_clear( int row, int col, int height, int width, unsigned char attr ) {

    int i, j;

    for( i = 0 ; i < height ; i++ ) {

        for( j = 0 ; j < width ; j++ ) {

            put( row + i, col + j, attr, ' ' );
        }
    }
}


/* All text functions return the column after the text */
int tui_textn( int row, int col, unsigned char attr, const char *text, int max ) {

    for( ; *text && (max > 0) ; max-- ) {

        put( row, col++, attr, *text++ );
    }

    return col;
}


int tui_text( int row, int col, unsigned char attr, const char *text ) {

    return tui_textn( row, col, attr, text, TUI_COLS );
}


int tui_hex( int row, int col, unsigned char attr, uint64_t value, int digits ) {

    while( digits-- > 0 ) {

        put( row, col++, attr, "0123456789ABCDEF"[ (int)(value >> (digits * 4)) & 0x0f ] );
    }

    return col;
}


int tui_dec2( int row, int col, unsigned char attr, int value ) {

    put( row, col++, attr, '0' + value / 10 % 10 );
    put( row, col++, attr, '0' + value % 10 );

    return col;
}


int tui_dec( int row, int col, unsigned char attr, int value ) {

    char digits[ 12 ];

    text_dec( digits, value );
    return tui_text( row, col, attr, digits );
}


/* Text in memory. All return where it ends, and always end it. */
char *text_add( char *to, const char *text ) {

    while( (*to = *text++) ) {

        to++;
    }

    return to;
}


char *text_dec( char *to, int value ) {

    if( value >= 10 ) {

        to = text_dec( to, value / 10 );
    }
    *to++ = '0' + value % 10;
    *to = 0;

    return to;
}


char *text_hex( char *to, uint64_t value, int digits ) {

    while( digits-- > 0 ) {

        *to++ = "0123456789ABCDEF"[ (int)(value >> (digits * 4)) & 0x0f ];
    }
    *to = 0;

    return to;
}


void tui_flush( void ) {

    char text[ TUI_COLS ];
    int row, col, len, changed = 0;
    unsigned char attr;

    for( row = 0 ; row < TUI_ROWS ; row++ ) {

        for( col = 0 ; col < TUI_COLS ; col += len ) {

            attr = screen[ row ][ col ].attr;

            // Collect a run of changed cells with the same attribute
            for( len = 0 ; (col + len) < TUI_COLS ; len++ ) {

                Cell *want = &screen[ row ][ col + len ];
                Cell *have = &shown[ row ][ col + len ];

                if( (want->attr != attr) || ((want->ch == have->ch) && (want->attr == have->attr)) ) {

                    break;
                }

                text[ len ] = want->ch;
                *have = *want;
            }

            if( len ) {

                con_draw( row, col, attr, text, len );
                changed = 1;
            }
            else {

                len = 1;
            }
        }
    }

    if( changed ) {

        con_present();
    }
}


int text_length( const char *text ) {

    int len = 0;

    while( text[ len ] ) {

        len++;
    }

    return len;
}


int same_bytes( const void *a, const void *b, int len ) {

    const char *p = a, *q = b;

    while( len-- ) {

        if( *p++ != *q++ ) {

            return 0;
        }
    }

    return 1;
}


/* Lists: top is the first entry on the screen, bar the chosen line */
void list_move( int key, int count, int rows, int *top, int *bar ) {

    switch( key ) {

        case HKEY_UP:       (*bar)--;           break;
        case HKEY_DOWN:     (*bar)++;           break;
        case HKEY_PGUP:     *top -= rows;       break;
        case HKEY_PGDN:     *top += rows;       break;
    }

    // Scroll at the borders, and stay within the list
    if( *bar < 0 )                  { (*top)--;     *bar = 0; }
    if( *bar >= rows )              { (*top)++;     *bar = rows - 1; }
    if( *top > (count - rows) )     *top = count - rows;
    if( *top < 0 )                  *top = 0;
    if( (*top + *bar) >= count )    *bar = count - 1 - *top;
}


void list_goto( int at, int count, int rows, int *top, int *bar ) {

    if( (at < *top) || (at >= (*top + rows)) ) {

        *top = (at > (count - rows)) ? count - rows : at;
        if( *top < 0 ) {

            *top = 0;
        }
    }
    *bar = at - *top;
}
