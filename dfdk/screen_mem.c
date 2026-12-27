/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_mem.c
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
 * The screens for memory, I/O ports and CMOS. They only differ in how the 256
 * bytes are read and written.
 *
 * 記憶體、I/O port 與 CMOS 畫面。三者的差別只在於 256 位元組的讀寫方式。
 */
#include "hal.h"
#include "dfdk.h"


static uint8_t buf[ HAL_PAGE_SIZE ];

static uint64_t phyaddr, ioaddr;
static int mem_input, io_input;     /* see hex_address() / 請見 hex_address() */


/*
 * first is what the cursor position is counted from
 * first 為游標位置的起算值
 */
static void show( int first, const uint8_t *old ) {

    int col;

    hex_offsets( 0, first );
    hex_bytes( buf, old );
    hex_ascii( buf );

    col = tui_text( 22, 56, CYAN_BLUE, "Data Width : " );
    col = tui_text( 22, col, CYAN_BLUE, (hex_edit.width == 1) ? "8" : (hex_edit.width == 2) ? "16" : "32" );
    tui_text( 22, col, CYAN_BLUE, " bits" );
    snap_draw( old, buf );
}


/*
 * What is shown while an address is being typed: FF. Nothing is read then, as
 * the half of an address could be anything.
 *
 * 輸入位址期間顯示的內容：全為 FF。此時不進行讀取，因為輸入到一半的位址可能指
 * 向任何東西。
 */
static void blank( void ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = 0xff;
    }
}


/*
 * Shows this address, for the tables and for finding.
 * 顯示此位址，供表格與搜尋功能使用。
 */
void mem_goto( uint64_t addr ) {

    phyaddr = addr;
    mem_input = 0;
    hex_edit.row = hex_edit.col = hex_edit.input = 0;
}


/*
 * Shows this port, for finding.
 * 顯示此埠，供搜尋功能使用。
 */
void io_goto( uint16_t port ) {

    ioaddr = port;
    io_input = 0;
}


/*
 * An address that was not confirmed does not stay
 * 尚未確認的位址不保留
 */
void mem_leave( void ) {

    if( mem_input ) {

        hex_address( HKEY_ESC, &phyaddr, &mem_input );
    }
    if( io_input ) {

        hex_address( HKEY_ESC, &ioaddr, &io_input );
    }
}


/*
 * Called when the screen is chosen: asks for an address.
 * 選擇此畫面時呼叫：要求輸入位址。
 */
void mem_enter( void ) {

    mem_input = 1;
}


/*
 * One frame of physical memory. Nonzero if the HAL failed.
 * 繪製一次實體記憶體畫面。HAL 失敗時傳回非零。
 */
int mem_screen( int key ) {

    int col;
    uint64_t limit = (hal_caps() & HAL_CAP_MEM64) ? ~(uint64_t)0 : 0xffffffff;

    hex_width( 0 );

    if( mem_input ) {

        hex_address( key, &phyaddr, &mem_input );
        phyaddr &= limit;
        key = HKEY_NONE;
    }

    if( mem_input ) {

        blank();
    }
    else {

        phyaddr &= ~(uint64_t)(hex_edit.width - 1);

        if( key == HKEY_PGDN ) {

            phyaddr = ((limit - phyaddr) >= HAL_PAGE_SIZE) ? phyaddr + HAL_PAGE_SIZE : 0;
        }
        else if( key == HKEY_PGUP ) {

            // Before address 0 comes the top of 4GB, where the firmware is
            // 位址 0 之前是 4GB 的頂端，也就是韌體所在位置
            phyaddr = (phyaddr >= HAL_PAGE_SIZE) ? phyaddr - HAL_PAGE_SIZE : 0xffffff00;
        }

        if( (hex_key( key ) && hal_mem_write( phyaddr + hex_cursor(), hex_edit.value, hex_edit.width ))
            || hal_mem_read_page( phyaddr, buf, hex_edit.width ) ) {

            return 1;
        }
    }

    col = tui_text( 22, 0, WHITE_BLUE, "Type: Memory    Address: " );
    col = tui_hex( 22, col, mem_input ? hex_blink() : WHITE_BLUE, phyaddr, (phyaddr >> 32) ? 16 : 8 );
    tui_text( 22, col, WHITE_BLUE, "h" );

    snap_view( mem_input ? SNAP_NONE : SNAP_MEM, 0, 0, 0, phyaddr, HAL_PAGE_SIZE );
    show( phyaddr, mem_input ? NULL : snap_old( SNAP_MEM, 0, 0, 0, phyaddr, buf ) );
    return 0;
}


/*
 * Called when the screen is chosen: asks for a port.
 * 選擇此畫面時呼叫：要求輸入埠位址。
 */
void io_enter( void ) {

    io_input = 1;
}


/*
 * One frame of I/O ports. Note that reading some ports has effects.
 * 繪製一次 I/O port 畫面。請注意，讀取某些埠會產生副作用。
 */
int io_screen( int key ) {

    int col;

    hex_width( 0 );

    if( io_input ) {

        hex_address( key, &ioaddr, &io_input );
        key = HKEY_NONE;
    }

    if( io_input ) {

        blank();
    }
    else {

        ioaddr &= ~(uint64_t)(hex_edit.width - 1);

        if( key == HKEY_PGDN ) {

            ioaddr += HAL_PAGE_SIZE;
        }
        else if( key == HKEY_PGUP ) {

            ioaddr -= HAL_PAGE_SIZE;
        }
    }
    ioaddr &= 0xffff;

    if( !io_input && ((hex_key( key ) && hal_io_write( ioaddr + hex_cursor(), hex_edit.value, hex_edit.width ))
                      || hal_io_read_page( ioaddr, buf, hex_edit.width )) ) {

        return 1;
    }

    col = tui_text( 22, 0, WHITE_BLUE, "Type: I/O Space Address:     " );
    col = tui_hex( 22, col, io_input ? hex_blink() : WHITE_BLUE, ioaddr, 4 );
    tui_text( 22, col, WHITE_BLUE, "h" );

    snap_view( io_input ? SNAP_NONE : SNAP_IO, 0, 0, 0, ioaddr, HAL_PAGE_SIZE );
    show( ioaddr, io_input ? NULL : snap_old( SNAP_IO, 0, 0, 0, ioaddr, buf ) );
    return 0;
}


/*
 * One frame of the 256 bytes of CMOS.
 * 繪製一次 CMOS 的 256 位元組。
 */
int cmos_screen( int key ) {

    hex_width( 1 );

    if( hex_key( key ) && hal_cmos_write8( hex_cursor(), hex_edit.value ) ) {

        return 1;
    }

    if( hal_cmos_read_page( buf ) ) {

        return 1;
    }

    tui_text( 22, 0, WHITE_BLUE, "Type: CMOS" );

    snap_view( SNAP_CMOS, 0, 0, 0, 0, HAL_PAGE_SIZE );
    show( 0, snap_old( SNAP_CMOS, 0, 0, 0, 0, buf ) );
    return 0;
}
