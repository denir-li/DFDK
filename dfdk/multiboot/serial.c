/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/serial.c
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
#include "../hal.h"
#include "../dfdk.h"
#include "../x86/x86.h"
#include "serial.h"


/*
 * 16550 registers
 * 16550 暫存器
 */
#define UART_DATA       0
#define UART_IER        1
#define UART_FCR        2
#define UART_LCR        3
#define UART_MCR        4
#define UART_LSR        5
#define UART_FIFO_SIZE  16

#define LCR_8N1         0x03
#define LCR_DLAB        0x80
#define FCR_ENABLE      0x07            /* and clear both FIFOs / 並清除兩個 FIFO */
#define FCR_ENABLED     0xc0            /* as read back / 讀回時的值 */
#define MCR_DTR_RTS     0x03
#define LSR_READY       0x01
#define LSR_THR_EMPTY   0x20
#define LSR_ALL_EMPTY   0x40

#define UART_CLOCK      115200u
#define DEFAULT_BAUD    115200u

#define CTRL_L          0x0c
#define ESC             0x1b

#define CELLS           (TUI_ROWS * TUI_COLS)
#define MAX_RUN         32
#define ESC_TIMEOUT     50              /* calls without a byte, about 1ms each / 沒有收到位元組的呼叫次數，每次約 1ms */


static uint16_t port;
static int fifo;                        /* bytes accepted when empty / 緩衝區為空時可接受的位元組數 */

/*
 * Character and attribute. 0 is never drawn, so it means unknown.
 * 字元與屬性。0 不會被繪製，因此代表未知。
 */
static uint16_t wanted[ CELLS ];
static uint16_t shown[ CELLS ];
static int dirty;
static int greet;                       /* the terminal needs its setup / 終端機需要重新設定 */
static int next_cell;                   /* where to look for changes / 從何處開始尋找變動 */
static int cursor;                      /* of the terminal, -1: unknown / 終端機目前的狀態，-1：未知 */
static int color;                       /* of the terminal, -1: unknown / 終端機目前的狀態，-1：未知 */

static char out[ 96 ];                  /* one run of text with its escapes / 一段文字與其控制碼 */
static int out_len, out_pos;


/*
 * Puts one byte into the line for sending.
 * 將一個位元組放入傳送佇列。
 */
static void put( char ch ) {

    out[ out_len++ ] = ch;
}


/*
 * The same for a text.
 * 同上，處理一段文字。
 */
static void put_text( const char *text ) {

    while( *text ) {

        put( *text++ );
    }
}


/*
 * The same for a decimal number.
 * 同上，處理十進位數字。
 */
static void put_dec( int value ) {

    if( value >= 10 ) {

        put( '0' + value / 10 );
    }
    put( '0' + value % 10 );
}


/*
 * Forgets what the terminal shows, so that all of it is sent again.
 * 清除終端機顯示狀態的紀錄，使全部內容重新傳送。
 */
static void repaint( void ) {

    int i;

    for( i = 0 ; i < CELLS ; i++ ) {

        shown[ i ] = 0;
    }

    dirty = 1;
    greet = 1;
    next_cell = 0;
    cursor = -1;
    color = -1;
}


/*
 * The next change, from where the last one ended so that all get their turn
 * 尋找下一個變動，從上次結束處繼續，讓各部分都有機會更新
 */
static void make_run( void ) {

    // PC attributes have the red and blue bits swapped
    // PC 屬性的紅色與藍色位元順序相反
    static const char ansi[] = "04261537";
    int i, at = next_cell, attr, left;

    if( greet ) {

        // Clear, hide the cursor, no automatic line wrap
        // 清除畫面、隱藏游標、停用自動換行
        put_text( "\033[0m\033[2J\033[?25l\033[?7l" );
        greet = 0;
        return;
    }

    // Skip what the terminal shows already. After a full round nothing is left to do.
    // 略過終端機已正確顯示的部分。繞完一圈都相同就表示沒有工作了。
    for( i = 0 ; (i < CELLS) && (wanted[ at ] == shown[ at ]) ; i++ ) {

        at = (at + 1) % CELLS;
    }
    if( i == CELLS ) {

        dirty = 0;
        return;
    }

    // Move the cursor only if it is not there already: ESC [ row ; column H
    // 只有游標不在該處時才移動：ESC [ 列 ; 欄 H
    if( at != cursor ) {

        put_text( "\033[" );
        put_dec( at / TUI_COLS + 1 );
        put( ';' );
        put_dec( at % TUI_COLS + 1 );
        put( 'H' );
    }

    // Colors, again only if they change. Bit 3 is the bright foreground, shown as bold.
    // 顏色同樣只在改變時才傳送。第 3 位元為高亮度前景，以粗體表示。
    attr = wanted[ at ] >> 8;
    if( attr != color ) {

        put_text( (attr & 0x08) ? "\033[0;1;3" : "\033[0;3" );
        put( ansi[ attr & 7 ] );
        put_text( ";4" );
        put( ansi[ (attr >> 4) & 7 ] );
        put( 'm' );
        color = attr;
    }

    // A space only needs the same background
    // 空白字元只需要背景色相同
    left = TUI_COLS - at % TUI_COLS;
    for( i = 0 ; (i < MAX_RUN) && (i < left) && (wanted[ at ] != shown[ at ]) ; i++, at++ ) {

        if( ((wanted[ at ] >> 8) != attr)
            && (((wanted[ at ] & 0xff) != ' ') || (((wanted[ at ] >> 8) ^ attr) & 0x70)) ) {

            break;
        }

        put( wanted[ at ] & 0xff );
        shown[ at ] = wanted[ at ];
    }

    // In the last column the cursor position depends on the terminal
    // 位於最後一欄時，游標位置因終端機而異
    cursor = (at % TUI_COLS) ? at : -1;
    next_cell = at % CELLS;
}


/*
 * Sends as much as the port takes now, without waiting.
 * 送出目前序列埠可接受的量，不等待。
 */
void serial_send( void ) {

    int room;

    if( !port || (!dirty && (out_pos == out_len)) || !(x86_inb( port + UART_LSR ) & LSR_THR_EMPTY) ) {

        return;
    }

    for( room = fifo ; room ; room-- ) {

        if( out_pos == out_len ) {

            out_pos = out_len = 0;
            make_run();
            if( !out_len ) {

                return;
            }
        }
        x86_outb( out[ out_pos++ ], port + UART_DATA );
    }
}


/*
 * Notes what should be shown. It is sent later.
 * 記錄應顯示的內容，稍後才傳送。
 */
void serial_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    int at = row * TUI_COLS + col;

    while( len-- > 0 ) {

        wanted[ at++ ] = (attr << 8) | (unsigned char)*text++;
    }
    dirty = 1;
}


/*
 * Keys. '[' is a command of its own, so an escape sequence that does not go
 * on is given up after a while.
 *
 * 按鍵。'[' 本身也是命令，所以未完成的控制序列過一段時間後會放棄。
 */
int serial_getkey( void ) {

    static int state;       /* 1: after ESC, 2: after ESC [ or ESC O / 1：收到 ESC 之後，2：收到 ESC [ 或 ESC O 之後 */
    static int param, idle;
    uint8_t ch;

    if( !port ) {

        return HKEY_NONE;
    }

    while( (x86_inb( port + UART_LSR ) & (LSR_READY | 0x80)) == LSR_READY ) {

        ch = x86_inb( port + UART_DATA );
        idle = 0;

        if( ch == ESC ) {

            state = 1;
            continue;
        }

        if( state == 1 ) {

            state = 0;
            if( (ch == '[') || (ch == 'O') ) {

                state = 2;
                param = 0;
                continue;
            }
        }
        else if( state == 2 ) {

            if( ((ch >= '0') && (ch <= '9')) || (ch == ';') ) {

                param = (ch == ';') ? param : param * 10 + ch - '0';
                continue;
            }

            state = 0;
            switch( ch ) {

                case 'A':   return HKEY_UP;
                case 'B':   return HKEY_DOWN;
                case 'C':   return HKEY_RIGHT;
                case 'D':   return HKEY_LEFT;
                // Keys with a number in the sequence, such as ESC [ 5 ~
                // 控制序列中帶有數字的按鍵，例如 ESC [ 5 ~
                case '~':   if( param == 5 )    return HKEY_PGUP;
                            if( param == 6 )    return HKEY_PGDN;
                            if( param == 18 )   return HKEY_F7;
            }
            continue;
        }

        if( ch == CTRL_L ) {

            repaint();
        }
        else if( (ch == '\r') || (ch == '\n') ) {

            return HKEY_ENTER;
        }
        else if( (ch == 0x08) || (ch == 0x7f) ) {

            return HKEY_BACKSPACE;
        }
        else if( (ch >= ' ') && (ch <= '~') ) {

            return ch;
        }
    }

    if( state && (++idle > ESC_TIMEOUT) ) {

        // It was the key itself
        // 就是該按鍵本身
        state = 0;
        return HKEY_ESC;
    }

    return HKEY_NONE;
}


/*
 * Setup
 * 設定
 */

/*
 * Reads a number in a base of up to 16. Returns the text after it, value is 0
 * if there is none.
 *
 * 讀取最高 16 進位的數字。傳回其後的文字；沒有數字時 value 為 0。
 */
static const char *number( const char *text, unsigned int base, unsigned int *value ) {

    int digit;

    for( *value = 0 ; ((digit = hex_digit( *text )) >= 0) && ((unsigned int)digit < base) ; text++ ) {

        *value = *value * base + digit;
    }

    return text;
}


/*
 * The text after name, if the rest starts with it
 * 若其餘內容以 name 開頭，傳回其後的文字
 */
static const char *after( const char *text, const char *name ) {

    while( *name ) {

        if( *text++ != *name++ ) {

            return NULL;
        }
    }

    return text;
}


/*
 * Port and speed from the command line. 0 if no console is wanted.
 * 由命令列取得埠與速率。不需要主控台時為 0。
 */
static unsigned int parse( const char *cmdline, unsigned int *baud ) {

    static const uint16_t com[ 4 ] = { 0x3f8, 0x2f8, 0x3e8, 0x2e8 };
    const char *text = NULL, *p;
    unsigned int value;

    for( ; *cmdline && !text ; cmdline++ ) {

        text = after( cmdline, "console=" );
    }
    if( !text ) {

        return 0;
    }

    if( (p = after( text, "ttyS" )) ) {

        text = number( p, 10, &value );
        value = (value < 4) ? com[ value ] : 0;
    }
    else if( (p = after( text, "0x" )) ) {

        text = number( p, 16, &value );
        value = (value <= 0xfff8) ? value : 0;
    }
    else {

        return 0;
    }

    *baud = 0;
    if( *text == ',' ) {

        number( text + 1, 10, baud );
    }

    return value;
}


/*
 * The I/O address in use, or 0.
 * 使用中的 I/O 位址，或 0。
 */
uint16_t serial_port( void ) {

    return port;
}


/*
 * Sends everything that is waiting, as far as the port takes it
 * 送出所有等待中的內容，直到序列埠無法再接受
 */
static void drain( void ) {

    int tries;

    for( tries = 0 ; (tries < 1000000) && (dirty || (out_pos < out_len)
         || !(x86_inb( port + UART_LSR ) & LSR_ALL_EMPTY)) ; tries++ ) {

        serial_send();
    }
}


/*
 * Sets the port up, if the command line asks for it.
 * 命令列有要求時，設定序列埠。
 */
void serial_open( const char *cmdline ) {

    unsigned int baud, divisor;
    uint16_t base = parse( cmdline, &baud );

    // All ones: there is no such port
    // 全為 1：沒有此埠
    if( !base || (x86_inb( base + UART_LSR ) == 0xff) ) {

        return;
    }

    if( !baud || (baud > UART_CLOCK) ) {

        baud = DEFAULT_BAUD;
    }
    divisor = UART_CLOCK / baud;

    // No interrupts. With DLAB set, the first two registers take the divisor instead.
    // 不使用中斷。設定 DLAB 後，前兩個暫存器改為寫入除數（鮑率）。
    x86_outb( 0, base + UART_IER );
    x86_outb( LCR_DLAB | LCR_8N1, base + UART_LCR );
    x86_outb( divisor & 0xff, base + UART_DATA );
    x86_outb( divisor >> 8, base + UART_IER );
    x86_outb( LCR_8N1, base + UART_LCR );
    x86_outb( FCR_ENABLE, base + UART_FCR );
    x86_outb( MCR_DTR_RTS, base + UART_MCR );
    fifo = ((x86_inb( base + UART_FCR ) & FCR_ENABLED) == FCR_ENABLED) ? UART_FIFO_SIZE : 1;

    port = base;
    repaint();
}


/*
 * Shows the cursor again and resets the colors.
 * 恢復顯示游標並重設顏色。
 */
void serial_close( void ) {

    if( port ) {

        drain();
        out_pos = out_len = 0;
        put_text( "\033[0m\033[?7h\033[?25h\033[2J\033[H" );
        drain();
    }
}
