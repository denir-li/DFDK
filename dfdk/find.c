/*
 * DFDK - Denir Firmware Debug Kit
 * File: find.c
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
 * / finds text in the lists, and bytes or text on the other screens. An empty
 * input goes on with what was looked for before.
 *
 * / 在清單中搜尋文字，在其他畫面搜尋位元組或文字。直接按 Enter 會繼續搜尋上次
 * 的內容。
 */
#include "hal.h"
#include "dfdk.h"


#define MAX_LEN     40


static int asking;
static char typed[ MAX_LEN + 1 ];
static int count;

static char wanted[ MAX_LEN + 1 ];      /* what was confirmed / 已確認的搜尋內容 */
static const char *words;               /* the same without the quote / 相同內容，但去掉引號 */


/*
 * A letter in lower case, anything else as it is.
 * 將字母轉為小寫，其他字元維持不變。
 */
static char lower( char ch ) {

    return ((ch >= 'A') && (ch <= 'Z')) ? ch + 'a' - 'A' : ch;
}


/*
 * Whether the text has what is looked for in it, in any case
 * 判斷文字中是否包含搜尋內容，不分大小寫
 */
int find_in( const char *text ) {

    int i;

    for( ; *text ; text++ ) {

        for( i = 0 ; words[ i ] && (lower( text[ i ] ) == lower( words[ i ] )) ; i++ ) {

        }
        if( !words[ i ] ) {

            return 1;
        }
    }

    return 0;
}


/*
 * Pairs of hex digits. Returns the number of bytes, 0 if it is something else.
 * 成對的十六進位數字。傳回位元組數，若不是這種格式則傳回 0。
 */
static int parse_hex( const char *text, uint8_t *bytes ) {

    int digits = 0, value;

    for( ; *text ; text++ ) {

        if( *text == ' ' ) {

            continue;
        }
        value = hex_digit( *text );
        if( value < 0 ) {

            return 0;
        }
        bytes[ digits / 2 ] = (digits % 2) ? (bytes[ digits / 2 ] << 4) | value : value;
        digits++;
    }

    return (digits % 2) ? 0 : digits / 2;
}


/*
 * Looks for what was entered, in the way that fits the current screen.
 * 依目前畫面適合的方式，搜尋輸入的內容。
 */
static void find( void ) {

    uint8_t bytes[ MAX_LEN ];
    int space = snap_space();
    int i, n, found, as_text = 0;

    if( count ) {

        text_add( wanted, typed );
    }

    words = wanted;
    if( (wanted[ 0 ] == '\'') || (wanted[ 0 ] == '"') ) {

        as_text = 1;
        words++;
    }
    if( !words[ 0 ] ) {

        return;
    }

    switch( space ) {

        case SNAP_PCI_LIST:     found = pci_find();     break;
        case SNAP_TABLES:       found = table_find();   break;
        case SNAP_MSR:          found = msr_find();     break;
        case SNAP_VAR_LIST:     found = var_find();     break;
        case SNAP_TEXT:         found = text_find();    break;

        default:
            n = as_text ? 0 : parse_hex( words, bytes );
            if( n ) {

                snap_find( bytes, n, 0 );
                return;
            }

            for( i = 0 ; words[ i ] ; i++ ) {

                bytes[ i ] = lower( words[ i ] );
            }
            snap_find( bytes, i, 1 );
            return;
    }

    if( !found ) {

        dfdk_message( "Not found" );
    }
}


/*
 * Whether the input line is open.
 * 搜尋輸入列是否開啟中。
 */
int find_asking( void ) {

    return asking;
}


/*
 * While find_asking() all keys go here
 * find_asking() 為真時，所有按鍵都交到這裡
 */
void find_answer( int key ) {

    if( key == HKEY_ENTER ) {

        asking = 0;
        find();
    }
    else if( key == HKEY_ESC ) {

        asking = 0;
    }
    else if( (key == HKEY_BACKSPACE) && count ) {

        typed[ --count ] = 0;
    }
    else if( (key >= ' ') && (key <= '~') && (count < MAX_LEN) ) {

        typed[ count++ ] = key;
        typed[ count ] = 0;
    }
}


/*
 * Opens the input line on the key /, if the screen can be searched.
 * 按下 / 時開啟輸入列（畫面必須支援搜尋）。
 */
void find_key( int key ) {

    if( (key == '/') && (snap_space() != SNAP_NONE) ) {

        asking = 1;
        count = 0;
        typed[ 0 ] = 0;
    }
}


/*
 * Draws the input line. After everything else, as it lies above it.
 * 繪製輸入列。因為它覆蓋在其他內容上，所以最後才繪製。
 */
void find_draw( void ) {

    int col, space = snap_space();

    if( !asking ) {

        return;
    }

    tui_clear( 21, 0, 1, TUI_COLS, WHITE_BLUE );
    if( (space == SNAP_PCI_LIST) || (space == SNAP_TABLES) || (space == SNAP_MSR) || (space == SNAP_VAR_LIST)
        || (space == SNAP_TEXT) ) {

        col = tui_text( 21, 0, YELLOW_RED, "Find: " );
    }
    else {

        col = tui_text( 21, 0, YELLOW_RED, "Find hex bytes, or 'text: " );
    }

    col = tui_text( 21, col, hex_blink(), count ? typed : " " );
    if( !count && wanted[ 0 ] ) {

        col = tui_text( 21, col, CYAN_BLUE, "  Enter: " );
        tui_text( 21, col, CYAN_BLUE, wanted );
    }
}
