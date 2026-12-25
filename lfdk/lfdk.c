/*
 * LFDK - Linux Firmware Debug Kit
 * File: lfdk.c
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


enum {

    PCI_FUNC,
    MEM_SPACE_FUNC,
    IO_SPACE_FUNC,
    CMOS_SPACE_FUNC
};


static void base_screen( void ) {

    tui_clear( 0, 0, 1, 80, WHITE_RED );
    tui_text( 0, 0, WHITE_RED, "Linux Firmware Debug Kit "LFDK_VERSION );
    tui_text( 0, 48, WHITE_RED, "Merck Hung <merckhung@gmail.com>" );

    tui_clear( 1, 0, 22, 80, WHITE_BLUE );

    tui_clear( 23, 0, 1, 80, BLACK_WHITE );
    tui_text( 23, 0, BLACK_WHITE, "(Q)uit (P)CI (M)emory (I)O CM(O)S (W)idth" );

    tui_clear( 24, 0, 1, 80, 0x07 );
}


static void clock( void ) {

    int hour, min, sec, col;

    sys_time( &hour, &min, &sec );
    col = tui_dec2( 23, 71, BLACK_WHITE, hour );
    col = tui_text( 23, col, BLACK_WHITE, ":" );
    col = tui_dec2( 23, col, BLACK_WHITE, min );
    col = tui_text( 23, col, BLACK_WHITE, ":" );
    tui_dec2( 23, col, BLACK_WHITE, sec );
}


int lfdk_run( const char *pciids, int maxbus ) {

    int key, failed, func = PCI_FUNC;
    const char *text, *notice = NULL;

    base_screen();
    tui_flush();

    if( pci_scan( maxbus ) ) {

        return 1;
    }
    pci_names( pciids );

    for( ; ; ) {

        key = con_getkey();
        if( key != HKEY_NONE ) {

            notice = NULL;
        }


        //
        // Major function switch key binding
        //
        switch( key ) {

            case 'q':
            case 'Q':
                return 0;

            case 'p':
            case 'P':
                mem_leave();
                func = PCI_FUNC;
                pci_show_device = 0;
                break;

            case 'm':
            case 'M':
                mem_leave();
                func = MEM_SPACE_FUNC;
                mem_enter();
                break;

            case 'i':
            case 'I':
                mem_leave();
                func = IO_SPACE_FUNC;
                io_enter();
                break;

            case 'o':
            case 'O':
                mem_leave();
                func = CMOS_SPACE_FUNC;
                break;

            case 'w':
            case 'W':
            case HKEY_F7:
                hex_next_width();
                break;

            default:
                goto draw;
        }

        // A value typed for one space must not end up in another
        hex_edit.input = 0;
        key = HKEY_NONE;

draw:
        base_screen();
        clock();

        switch( func ) {

            case MEM_SPACE_FUNC:    failed = mem_screen( key );     break;
            case IO_SPACE_FUNC:     failed = io_screen( key );      break;
            case CMOS_SPACE_FUNC:   failed = cmos_screen( key );    break;
            default:                failed = pci_screen( key );     break;
        }

        if( failed ) {

            return 1;
        }

        // Stays until the next key
        text = hal_notice();
        if( text && !notice ) {

            notice = text;
        }
        if( notice ) {

            tui_text( 21, 0, YELLOW_RED, notice );
        }

        tui_flush();
        sys_idle();
    }
}
