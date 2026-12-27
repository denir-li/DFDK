/*
 * DFDK - Denir Firmware Debug Kit
 * File: hexview.c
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
 * The hex editor that the PCI, memory, I/O, CMOS and chip screens share:
 * cursor, input and drawing of 256 bytes. The screens do the reading and
 * writing.
 *
 * PCI、記憶體、I/O、CMOS 與晶片畫面共用的十六進位編輯器：負責 256 位元組的游
 * 標、輸入與繪製。實際讀寫由各畫面執行。
 */
#include "hal.h"
#include "dfdk.h"


#define BLINK_FRAMES    128


HexEdit hex_edit = { .width = 1 };
static int wanted_width = 1;


/*
 * The value of a hex digit in either case, or -1.
 * 十六進位數字的值（不分大小寫），不是則為 -1。
 */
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


/*
 * The attribute of a value being typed. It changes now and then, so that it
 * blinks.
 *
 * 輸入中數值的顯示屬性。會定時切換，產生閃爍效果。
 */
int hex_blink( void ) {

    static unsigned int counter = 0;

    return (counter++ / BLINK_FRAMES) % 2 ? YELLOW_RED : YELLOW_BLACK;
}


/*
 * Offset of the cursor in the page, 0 - 255.
 * 游標在頁內的偏移，0 - 255。
 */
int hex_cursor( void ) {

    return hex_edit.row * DFDK_BYTE_PER_LINE + hex_edit.col;
}


/*
 * 8, 16, 32 bits, and again
 * 依序切換 8、16、32 位元，再回到開頭
 */
void hex_next_width( void ) {

    wanted_width = (wanted_width == 4) ? 1 : wanted_width * 2;
}


/*
 * Applies the chosen access width, or single bytes for spaces that have
 * nothing else. The cursor moves to the beginning of its value.
 *
 * 套用選擇的存取寬度；只支援位元組的空間則固定為 1。游標會移到所在數值的開
 * 頭。
 */
void hex_width( int bytes_only ) {

    hex_edit.width = bytes_only ? 1 : wanted_width;
    hex_edit.col &= ~(hex_edit.width - 1);
}


/*
 * Cursor movement and value input. Returns 1 when Enter confirmed a value,
 * to be written at offset hex_cursor() of the page. Any other key than a digit
 * or Backspace drops an unconfirmed value.
 *
 * 處理游標移動與數值輸入。按 Enter 確認數值時傳回 1，應寫入頁內偏移
 * hex_cursor() 處。除了數字與 Backspace 之外的按鍵，都會捨棄尚未確認的值。
 */
int hex_key( int key ) {

    HexEdit *e = &hex_edit;
    int digit = hex_digit( key );

    if( key == HKEY_NONE ) {

        return 0;
    }

    if( digit >= 0 ) {

        if( !e->input ) {

            e->value = 0;
        }
        if( e->input < (e->width * 2) ) {

            e->input++;
        }

        e->value = (e->value << 4) | digit;
        if( e->width < 4 ) {

            e->value &= (1u << (e->width * 8)) - 1;
        }
        return 0;
    }

    if( e->input && (key == HKEY_BACKSPACE) ) {

        e->value >>= 4;
        e->input--;
        return 0;
    }

    if( e->input && (key == HKEY_ENTER) ) {

        e->input = 0;
        return 1;
    }

    e->input = 0;
    switch( key ) {

        case HKEY_UP:       if( e->row > 0 )                    e->row--;               break;
        case HKEY_DOWN:     if( e->row < 15 )                   e->row++;               break;
        case HKEY_LEFT:     if( e->col > 0 )                    e->col -= e->width;     break;
        case HKEY_RIGHT:    if( (e->col + e->width) < 16 )      e->col += e->width;     break;
    }

    return 0;
}


/*
 * Address input. input is 1 when it starts, 2 once the address was changed,
 * and 0 at the end. Esc and other keys bring the old address back.
 *
 * 位址輸入。input 開始時為 1，位址變更後為 2，結束時為 0。按 Esc 或其他按鍵會
 * 恢復原本的位址。
 */
int hex_address( int key, uint64_t *addr, int *input ) {

    static uint64_t old;
    int digit = hex_digit( key );

    if( *input == 1 ) {

        old = *addr;
    }

    if( digit >= 0 ) {

        // The first digit starts a new address
        // 第一個數字會開始一個新的位址
        *addr = (((*input == 1) ? 0 : *addr) << 4) | digit;
        *input = 2;
    }
    else if( key == HKEY_BACKSPACE ) {

        *addr >>= 4;
        *input = 2;
    }
    else if( key != HKEY_NONE ) {

        if( key != HKEY_ENTER ) {

            *addr = old;
        }
        *input = 0;
    }

    return *input;
}


/*
 * first is what the cursor position is counted from, base the row labels
 * first 為游標位置的起算值，base 為列標籤的起算值
 */
void hex_offsets( int base, int first ) {

    int i;

    tui_hex( 4, 1, RED_BLUE, first + hex_cursor(), 4 );
    for( i = 0 ; i < DFDK_BYTE_PER_LINE ; i++ ) {

        if( !(i % hex_edit.width) ) {

            tui_hex( 4, 6 + i * 3, RED_BLUE, i, hex_edit.width * 2 );
        }
        tui_hex( 5 + i, 1, RED_BLUE, base + i * DFDK_BYTE_PER_LINE, 4 );
    }
}


/*
 * Draws the values. If old is given, those that differ from it are marked. A
 * value of several bytes is shown as a number, the high byte first.
 *
 * 繪製數值。有提供 old 時，會標示不同之處。多位元組的數值以數字形式顯示，高位
 * 元組在前。
 */
void hex_bytes( const uint8_t *buf, const uint8_t *old ) {

    int i, j, attr;
    uint32_t value;

    for( i = 0 ; i < DFDK_BYTE_PER_LINE ; i++ ) {

        for( j = 0 ; j < DFDK_BYTE_PER_LINE ; j += hex_edit.width ) {

            value = hal_get( buf + i * DFDK_BYTE_PER_LINE + j, hex_edit.width );
            attr = value ? YELLOW_BLUE : WHITE_BLUE;
            if( old && (value != hal_get( old + i * DFDK_BYTE_PER_LINE + j, hex_edit.width )) ) {

                attr = CHANGED;
            }

            if( (i == hex_edit.row) && (j == hex_edit.col) ) {

                if( hex_edit.input ) {

                    value = hex_edit.value;
                    attr = hex_blink();
                }
                else {

                    attr = BLACK_YELLOW;
                }
            }

            tui_hex( 5 + i, 6 + j * 3, attr, value, hex_edit.width * 2 );
        }
    }
}


/*
 * Draws the 256 bytes as characters, a dot for those that are none.
 * 將 256 位元組以字元顯示，無法顯示的以點代替。
 */
void hex_ascii( const uint8_t *buf ) {

    char line[ 2 ] = { 0, 0 };
    int i;

    tui_text( 4, 58, CYAN_BLUE, "0123456789ABCDEF" );
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        line[ 0 ] = ((buf[ i ] >= '!') && (buf[ i ] <= '~')) ? (char)buf[ i ] : '.';
        tui_text( 5 + i / DFDK_BYTE_PER_LINE, 58 + i % DFDK_BYTE_PER_LINE, CYAN_BLUE, line );
    }
}
