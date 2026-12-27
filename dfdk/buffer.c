/*
 * DFDK - Denir Firmware Debug Kit
 * File: buffer.c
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
 * Shows data that was read as a whole, such as a UEFI variable. Read only.
 * 顯示一次整個讀入的資料，例如 UEFI 變數。唯讀。
 */
#include "hal.h"
#include "dfdk.h"


uint8_t buf_data[ BUF_SIZE ];

static uint32_t length;
static int id, page;
static const char *title, *file;


/*
 * After buf_data was filled. The texts have to stay where they are.
 * 在 buf_data 填好之後呼叫。傳入的字串必須持續有效。
 */
void buf_open( int new_id, uint32_t len, const char *new_title, const char *file_name ) {

    id = new_id;
    length = len;
    title = new_title;
    file = file_name;
    page = 0;
    hex_edit.row = hex_edit.col = hex_edit.input = 0;
}


/*
 * The name for saving the contents. name needs 13 characters, as for all
 * saved files.
 *
 * 存檔用的檔名。name 需要 13 個字元的空間，所有存檔皆同。
 */
void buf_file_name( char *name ) {

    text_add( name, file );
}


/*
 * Describes all of the contents, for saving and comparing.
 * 描述整份內容的範圍，供存檔與比較使用。
 */
void buf_region( SnapRegion *r ) {

    r->space = SNAP_BUFFER;
    r->bus = id;
    r->dev = 0;
    r->fun = 0;
    r->start = 0;
    r->len = length;
}


/*
 * 256 bytes at an offset. Beyond the end they are FF.
 * 取出某個偏移起的 256 位元組。超出結尾的部分為 FF。
 */
void buf_read( uint32_t off, uint8_t *to ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++, off++ ) {

        to[ i ] = (off < length) ? buf_data[ off ] : 0xff;
    }
}


/*
 * Offset of the cursor.
 * 游標所在的偏移。
 */
uint32_t buf_offset( void ) {

    return page * HAL_PAGE_SIZE + hex_cursor();
}


/*
 * Moves to the page with this offset.
 * 移動到包含此偏移的頁。
 */
void buf_goto( uint32_t off ) {

    page = off / HAL_PAGE_SIZE;
}


/*
 * Returns nonzero if Esc was pressed, to go back to the list
 * 按下 Esc 時傳回非零，表示要回到清單
 */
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
    // 結尾之後不顯示任何內容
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
