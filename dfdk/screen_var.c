/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_var.c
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
 * UEFI variables. There is no way to change one, as that can brick a machine.
 * UEFI 變數。刻意不提供修改功能，因為改錯可能讓機器無法開機。
 */
#include "hal.h"
#include "dfdk.h"


#define ROWS_PER_PAGE   20
#define MAX_VARS        512
#define FILE_NAME_LEN   32


typedef struct {

    HalVar      var;
    uint32_t    len;            /* 0: cannot be read / 0：無法讀取 */
    uint32_t    attr;
    uint8_t     mark;           /* 1: changed, 2: was not saved / 1：已變更，2：未曾存檔 */

} Variable;

static Variable list[ MAX_VARS ];
static int count, top, bar, showing;
static char title[ 200 ], file[ 64 ];


/*
 * The name as ASCII, with a question mark for anything else.
 * 轉為 ASCII 的名稱，其他字元以問號代替。
 */
static void ascii_name( const HalVar *v, char *to, int max ) {

    int i;

    for( i = 0 ; v->name[ i ] && (i < (max - 1)) ; i++ ) {

        to[ i ] = ((v->name[ i ] >= ' ') && (v->name[ i ] <= '~')) ? v->name[ i ] : '?';
    }
    to[ i ] = 0;
}


/*
 * Adds a GUID in the usual form.
 * 附加一般格式的 GUID。
 */
static char *add_guid( char *to, const uint8_t *guid ) {

    int i;

    to = text_hex( to, hal_get( guid, 4 ), 8 );
    to = text_add( to, "-" );
    to = text_hex( to, hal_get( guid + 4, 2 ), 4 );
    to = text_add( to, "-" );
    to = text_hex( to, hal_get( guid + 6, 2 ), 4 );
    for( i = 8 ; i < 16 ; i++ ) {

        if( (i == 8) || (i == 10) ) {

            to = text_add( to, "-" );
        }
        to = text_hex( to, guid[ i ], 2 );
    }

    return to;
}


/*
 * Adds the attributes in short form: NV (non-volatile), BS (boot services),
 * RT (runtime), AT (writing needs authentication).
 *
 * 附加縮寫形式的屬性：NV（非揮發性）、BS（開機服務）、RT（執行階段）、AT（寫
 * 入需要驗證）。
 */
static char *add_attributes( char *to, uint32_t attr ) {

    to = text_add( to, (attr & 0x01) ? "NV " : "-- " );
    to = text_add( to, (attr & 0x02) ? "BS " : "-- " );
    to = text_add( to, (attr & 0x04) ? "RT " : "-- " );
    return text_add( to, (attr & 0x30) ? "AT" : "--" );
}


/*
 * Reads a variable into the buffer
 * 將變數內容讀入緩衝區
 */
static void load( int i ) {

    Variable *v = &list[ i ];
    char *p;
    long len = hal_var_read( &v->var, &v->attr, buf_data, BUF_SIZE );
    int j;

    v->len = (len > 0) ? len : 0;

    ascii_name( &v->var, title, 100 );
    p = title + text_length( title );
    p = text_add( p, "  " );
    p = add_guid( p, v->var.guid );
    p = text_add( p, "  " );
    add_attributes( p, v->attr );

    // Not all characters are possible in a file name
    // 並非所有字元都能用於檔名
    ascii_name( &v->var, file, FILE_NAME_LEN + 1 );
    for( j = 0 ; file[ j ] ; j++ ) {

        if( !(((file[ j ] >= '0') && (file[ j ] <= '9')) || ((file[ j ] >= 'A') && (file[ j ] <= 'Z'))
              || ((file[ j ] >= 'a') && (file[ j ] <= 'z'))) ) {

            file[ j ] = '_';
        }
    }
    p = text_add( file + j, "_" );
    p = text_hex( p, hal_get( v->var.guid, 4 ), 8 );
    text_add( p, ".VAR" );

    buf_open( i + 1, v->len, title, file );
}


/*
 * Called when the screen is chosen: makes the list again.
 * 選擇此畫面時呼叫：重新建立清單。
 */
void var_enter( void ) {

    static HalVar v;

    count = top = bar = showing = 0;
    if( !(hal_caps() & HAL_CAP_VARS) ) {

        return;
    }

    while( (count < MAX_VARS) && !hal_var_next( &v, !count ) ) {

        list[ count ].var = v;
        list[ count ].mark = 0;
        count++;
        load( count - 1 );
    }
}


/*
 * Reads variable i into the buffer and describes it. 0 after the last one.
 * 將第 i 個變數讀入緩衝區並描述其範圍。超過最後一個時傳回 0。
 */
int var_region( int i, SnapRegion *r ) {

    if( i >= count ) {

        return 0;
    }

    load( i );
    buf_region( r );
    return 1;
}


/*
 * Marks variable i in the list.
 * 標示清單中的第 i 個變數。
 */
void var_mark( int i, int mark ) {

    list[ i ].mark = mark;
}


/*
 * Finds a variable by its name.
 * 依名稱搜尋變數。
 */
int var_find( void ) {

    char name[ 100 ];
    int i, at;

    for( i = 1 ; i <= count ; i++ ) {

        at = (top + bar + i) % count;
        ascii_name( &list[ at ].var, name, sizeof( name ) );
        if( find_in( name ) ) {

            list_goto( at, count, ROWS_PER_PAGE, &top, &bar );
            return 1;
        }
    }

    return 0;
}


/*
 * One frame of the list, or of the contents of one variable.
 * 繪製一次清單，或某個變數的內容。
 */
void var_screen( int key ) {

    const Variable *v;
    char text[ 48 ];
    SnapRegion r;
    int i, attr;

    if( showing ) {

        if( !buf_screen( key ) ) {

            return;
        }
        showing = 0;
        key = HKEY_NONE;
    }

    if( !count ) {

        tui_text( 10, 24, WHITE_BLUE, "No UEFI variables available here" );
        return;
    }

    if( key == HKEY_ENTER ) {

        var_region( top + bar, &r );
        showing = 1;
        snap_view( r.space, r.bus, r.dev, r.fun, r.start, r.len );
        snap_device();
        buf_screen( HKEY_NONE );
        return;
    }

    list_move( key, count, ROWS_PER_PAGE, &top, &bar );

    tui_text( 1, 0, BLACK_GREEN, " Name                                     Vendor GUID  Length    Attributes      " );
    for( i = 0 ; (i < ROWS_PER_PAGE) && ((top + i) < count) ; i++ ) {

        v = &list[ top + i ];
        attr = (i == bar) ? BLACK_YELLOW : v->mark ? CHANGED : WHITE_BLUE;

        tui_text( 2 + i, 0, attr, (v->mark == 1) ? "!" : (v->mark == 2) ? "+" : " " );
        ascii_name( &v->var, text, 40 );
        tui_text( 2 + i, 1, attr, text );
        add_guid( text, v->var.guid );
        tui_textn( 2 + i, 42, attr, text, 8 );
        tui_text( 2 + i, 50, attr, "..." );
        tui_hex( 2 + i, 55, attr, v->len, 8 );
        add_attributes( text, v->attr );
        tui_text( 2 + i, 65, attr, text );
    }

    tui_text( 22, 0, WHITE_BLUE, "Type: UEFI variables, read only    Enter shows the contents" );
    snap_view( SNAP_VAR_LIST, 0, 0, 0, 0, 0 );
    snap_draw( NULL, NULL );
}
