/*
 * DFDK - Denir Firmware Debug Kit
 * File: tui.c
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
 * The screen as a buffer of 80x25 characters. Drawing only changes the
 * buffer, tui_flush() then sends what is different to the console. That keeps
 * slow consoles, such as a serial port, usable.
 *
 * 以 80x25 字元的緩衝區代表畫面。繪製只會改變緩衝區，再由 tui_flush() 將不同
 * 之處送到主控台，讓序列埠之類的慢速主控台也能順暢使用。
 */
#include "hal.h"
#include "dfdk.h"


typedef struct {

    char            ch;
    unsigned char   attr;

} Cell;


static Cell screen[ TUI_ROWS ][ TUI_COLS ];     /* what should be shown / 應該顯示的內容 */
static Cell shown[ TUI_ROWS ][ TUI_COLS ];      /* what is shown / 目前已顯示的內容 */


/*
 * One character. Outside of the screen it is ignored, and a question mark
 * stands for all that is not ASCII.
 *
 * 放入一個字元。超出畫面則忽略，非 ASCII 字元以問號代替。
 */
static void put( int row, int col, unsigned char attr, char ch ) {

    if( (row >= 0) && (row < TUI_ROWS) && (col >= 0) && (col < TUI_COLS) ) {

        screen[ row ][ col ].ch = ((ch >= ' ') && (ch <= '~')) ? ch : '?';
        screen[ row ][ col ].attr = attr;
    }
}


/*
 * Fills a rectangle with spaces.
 * 以空白填滿一個矩形區域。
 */
void tui_clear( int row, int col, int height, int width, unsigned char attr ) {

    int i, j;

    for( i = 0 ; i < height ; i++ ) {

        for( j = 0 ; j < width ; j++ ) {

            put( row + i, col + j, attr, ' ' );
        }
    }
}


/*
 * All text functions return the column after the text
 * 所有文字函式都傳回文字結束後的欄位置
 */
int tui_textn( int row, int col, unsigned char attr, const char *text, int max ) {

    for( ; *text && (max > 0) ; max-- ) {

        put( row, col++, attr, *text++ );
    }

    return col;
}


/*
 * Text up to the right border.
 * 顯示文字，最多到右邊界。
 */
int tui_text( int row, int col, unsigned char attr, const char *text ) {

    return tui_textn( row, col, attr, text, TUI_COLS );
}


/*
 * A number with a fixed count of hex digits.
 * 以固定位數顯示十六進位數字。
 */
int tui_hex( int row, int col, unsigned char attr, uint64_t value, int digits ) {

    while( digits-- > 0 ) {

        put( row, col++, attr, "0123456789ABCDEF"[ (int)(value >> (digits * 4)) & 0x0f ] );
    }

    return col;
}


/*
 * A number with two digits, for the clock.
 * 顯示兩位數字，供時鐘使用。
 */
int tui_dec2( int row, int col, unsigned char attr, int value ) {

    put( row, col++, attr, '0' + value / 10 % 10 );
    put( row, col++, attr, '0' + value % 10 );

    return col;
}


/*
 * A decimal number, not negative.
 * 顯示十進位數字，不處理負數。
 */
int tui_dec( int row, int col, unsigned char attr, int value ) {

    char digits[ 12 ];

    text_dec( digits, value );
    return tui_text( row, col, attr, digits );
}


/*
 * Text in memory. All return where it ends, and always end it.
 * 處理記憶體中的文字。皆傳回結尾位置，並保證加上結尾字元。
 */
char *text_add( char *to, const char *text ) {

    while( (*to = *text++) ) {

        to++;
    }

    return to;
}


/*
 * Adds a decimal number, not negative.
 * 附加十進位數字，不處理負數。
 */
char *text_dec( char *to, int value ) {

    if( value >= 10 ) {

        to = text_dec( to, value / 10 );
    }
    *to++ = '0' + value % 10;
    *to = 0;

    return to;
}


/*
 * Adds a number with a fixed count of hex digits.
 * 附加固定位數的十六進位數字。
 */
char *text_hex( char *to, uint64_t value, int digits ) {

    while( digits-- > 0 ) {

        *to++ = "0123456789ABCDEF"[ (int)(value >> (digits * 4)) & 0x0f ];
    }
    *to = 0;

    return to;
}


/*
 * Sends the cells that changed since the last time, in runs as long as
 * possible.
 *
 * 將上次之後有變動的字元送出，每次盡可能合併成較長的一段。
 */
void tui_flush( void ) {

    char text[ TUI_COLS ];
    int row, col, len, changed = 0;
    unsigned char attr;

    for( row = 0 ; row < TUI_ROWS ; row++ ) {

        for( col = 0 ; col < TUI_COLS ; col += len ) {

            attr = screen[ row ][ col ].attr;

            // Collect a run of changed cells with the same attribute
            // 收集一段屬性相同且有變動的字元
            for( len = 0 ; (col + len) < TUI_COLS ; len++ ) {

                Cell *want = &screen[ row ][ col + len ];
                Cell *have = &shown[ row ][ col + len ];

                if( (want->attr != attr) || ((want->ch == have->ch) && (want->attr == have->attr)) ) {

                    break;
                }

                text[ len ] = want->ch;
                // Will be shown right after this loop
                // 迴圈結束後會立刻送出顯示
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


/*
 * Like strlen().
 * 功能同 strlen()。
 */
int text_length( const char *text ) {

    int len = 0;

    while( text[ len ] ) {

        len++;
    }

    return len;
}


/*
 * Whether two pieces of memory are equal.
 * 判斷兩段記憶體是否相同。
 */
int same_bytes( const void *a, const void *b, int len ) {

    const char *p = a, *q = b;

    while( len-- ) {

        if( *p++ != *q++ ) {

            return 0;
        }
    }

    return 1;
}


/*
 * Lists: top is the first entry on the screen, bar the chosen line
 * 清單：top 為畫面上的第一個項目，bar 為選取的行
 */
void list_move( int key, int count, int rows, int *top, int *bar ) {

    switch( key ) {

        case HKEY_UP:       (*bar)--;           break;
        case HKEY_DOWN:     (*bar)++;           break;
        case HKEY_PGUP:     *top -= rows;       break;
        case HKEY_PGDN:     *top += rows;       break;
    }

    // Scroll at the borders, and stay within the list
    // 在邊界處捲動，並維持在清單範圍內
    if( *bar < 0 )                  { (*top)--;     *bar = 0; }
    if( *bar >= rows )              { (*top)++;     *bar = rows - 1; }
    if( *top > (count - rows) )     *top = count - rows;
    if( *top < 0 )                  *top = 0;
    if( (*top + *bar) >= count )    *bar = count - 1 - *top;
}


/*
 * Chooses an entry, and scrolls only if it is not on the screen.
 * 選取某個項目，只有不在畫面上時才捲動。
 */
void list_goto( int at, int count, int rows, int *top, int *bar ) {

    if( (at < *top) || (at >= (*top + rows)) ) {

        *top = (at > (count - rows)) ? count - rows : at;
        if( *top < 0 ) {

            *top = 0;
        }
    }
    *bar = at - *top;
}
