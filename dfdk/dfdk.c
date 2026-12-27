/*
 * DFDK - Denir Firmware Debug Kit
 * File: dfdk.c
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
 * The main loop. Each round reads one key, lets the current screen handle it
 * and draw itself, and sends the difference to the console. All platforms
 * share this code.
 *
 * 主迴圈。每一輪讀取一個按鍵，交由目前的畫面處理並重繪，再把有變動的部分送到
 * 主控台。所有平台共用這份程式碼。
 */
#include "hal.h"
#include "dfdk.h"


enum {

    PCI_FUNC,
    MEM_SPACE_FUNC,
    IO_SPACE_FUNC,
    CMOS_SPACE_FUNC,
    MSR_FUNC,
    TABLE_FUNC,
    VAR_FUNC,
    SMBUS_FUNC,
    CHIP_FUNC,
    HELP_FUNC
};


/*
 * The background of every screen: title, blue area, menu line.
 * 每個畫面共同的背景：標題列、藍色區域、選單列。
 */
static void base_screen( void ) {

    tui_clear( 0, 0, 1, 80, WHITE_RED );
    tui_text( 0, 0, WHITE_RED, "Denir Firmware Debug Kit "DFDK_VERSION );
    tui_text( 0, 35, WHITE_RED, "Denir Li <denir-li@users.noreply.github.com>" );

    tui_clear( 1, 0, 22, 80, WHITE_BLUE );

    tui_clear( 23, 0, 1, 80, BLACK_WHITE );
    tui_text( 23, 0, BLACK_WHITE, "(Q)uit (P)CI (M)em (I)O CM(O)S MS(R) (T)bl SMB(U)s (V)ar Chi(K) (H)elp" );

    tui_clear( 24, 0, 1, 80, 0x07 );
}


/*
 * The time at the end of the menu line.
 * 選單列尾端的時間。
 */
static void clock( void ) {

    int hour, min, sec, col;

    sys_time( &hour, &min, &sec );
    col = tui_dec2( 23, 71, BLACK_WHITE, hour );
    col = tui_text( 23, col, BLACK_WHITE, ":" );
    col = tui_dec2( 23, col, BLACK_WHITE, min );
    col = tui_text( 23, col, BLACK_WHITE, ":" );
    tui_dec2( 23, col, BLACK_WHITE, sec );
}


/*
 * The help screen, key H.
 * 說明畫面，按 H 顯示。
 */
static void help_screen( void ) {

    static const char *const lines[] = {

        "P   PCI devices. Enter shows one, [ and ] its other pages, L what they mean",
        "M   Memory",
        "I   I/O ports",
        "O   CMOS",
        "R   MSRs. L lists the known ones, [ and ] change the CPU",
        "T   ACPI and SMBIOS tables",
        "U   SMBus and memory modules",
        "V   UEFI variables, read only",
        "K   Chips: Super I/O, any index and data port, Intel watchdog (TCO)",
        "W   Width of an access: 8, 16, 32 bits. Also F7",
        "/   Find a name in a list, or hex bytes or 'text elsewhere",
        "S   Save this to a file. In the lists of devices and variables: all of them",
        "X   Compare with the saved file, or end comparing",
        "N   Next difference",
        "",
        "Hex digits and Enter change a value. Backspace corrects it, Esc drops it.",
        "PgUp and PgDn go to the next device, address or page.",
        "",
        "Q   Quit",
        "",
        "Based on LFDK (Linux Firmware Debug Kit) by Merck Hung"
    };
    unsigned int i;

    for( i = 0 ; i < (sizeof( lines ) / sizeof( lines[ 0 ] )) ; i++ ) {

        tui_text( 2 + i, 2, WHITE_BLUE, lines[ i ] );
    }
}


static const char *message;


/*
 * Shows a message above the status line until the next key.
 * 在狀態列上方顯示訊息，直到按下一個按鍵。
 */
void dfdk_message( const char *text ) {

    message = text;
}


/*
 * What was typed but not confirmed does not stay
 * 已輸入但尚未確認的內容不保留
 */
static void leave( void ) {

    mem_leave();
    msr_leave();
    chip_leave();
}


/*
 * The whole program between opening and closing the platform. pciids is the
 * path of the name database, maxbus the highest bus number to scan. Nonzero
 * if the hardware access failed.
 *
 * 平台開啟與關閉之間的整個程式。pciids 為名稱資料庫的路徑，maxbus 為要掃描的
 * 最大匯流排編號。硬體存取失敗時傳回非零。
 */
int dfdk_run( const char *pciids, int maxbus ) {

    int key, failed, func = PCI_FUNC;
    const char *text;

    base_screen();
    tui_flush();

    if( pci_scan( maxbus ) ) {

        return 1;
    }
    pci_names( pciids );

    for( ; ; ) {

        key = con_getkey();
        if( key != HKEY_NONE ) {

            message = NULL;
        }


        //
        // Major function switch key binding
        //
        // 切換主要功能的按鍵
        if( snap_asking() ) {

            // A question is open, so all keys belong to it
            // 正在等待回答問題，所有按鍵都交給它處理
            snap_answer( key );
            key = HKEY_NONE;
        }
        else if( find_asking() ) {

            find_answer( key );
            key = HKEY_NONE;
        }

        switch( key ) {

            case 'q':
            case 'Q':
                return 0;

            case 'p':
            case 'P':
                leave();
                func = PCI_FUNC;
                pci_show_device = 0;
                break;

            case 'm':
            case 'M':
                leave();
                func = MEM_SPACE_FUNC;
                mem_enter();
                break;

            case 'i':
            case 'I':
                leave();
                func = IO_SPACE_FUNC;
                io_enter();
                break;

            case 'o':
            case 'O':
                leave();
                func = CMOS_SPACE_FUNC;
                break;

            case 'r':
            case 'R':
                leave();
                func = MSR_FUNC;
                msr_enter();
                break;

            case 't':
            case 'T':
                leave();
                func = TABLE_FUNC;
                table_enter();

                // Looking for them may have touched what is not readable
                // 尋找表格的過程可能碰到無法讀取的位址，捨棄該訊息
                hal_notice();
                break;

            case 'u':
            case 'U':
                leave();
                func = SMBUS_FUNC;
                smbus_enter();
                break;

            case 'v':
            case 'V':
                leave();
                func = VAR_FUNC;
                var_enter();
                break;

            case 'k':
            case 'K':
                leave();
                func = CHIP_FUNC;
                chip_enter();
                break;

            case 'h':
            case 'H':
                leave();
                func = HELP_FUNC;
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
        // 為某個空間輸入的值，絕不能寫到另一個空間
        hex_edit.input = 0;
        key = HKEY_NONE;

draw:
        base_screen();
        clock();

        // The screen tells below what S, X and / work on
        // 接下來由畫面告知 S、X 與 / 要作用的範圍
        snap_view( SNAP_NONE, 0, 0, 0, 0, 0 );

        switch( func ) {

            case MEM_SPACE_FUNC:    failed = mem_screen( key );     break;
            case IO_SPACE_FUNC:     failed = io_screen( key );      break;
            case CMOS_SPACE_FUNC:   failed = cmos_screen( key );    break;
            case MSR_FUNC:          failed = msr_screen( key );     break;
            case VAR_FUNC:          failed = 0;     var_screen( key );      break;
            case SMBUS_FUNC:        failed = 0;     smbus_screen( key );    break;
            case CHIP_FUNC:         failed = 0;     chip_screen( key );     break;
            case HELP_FUNC:         failed = 0;     help_screen();          break;
            case TABLE_FUNC:
                failed = 0;
                if( table_screen( key ) ) {

                    func = MEM_SPACE_FUNC;
                }
                break;
            default:                failed = pci_screen( key );     break;
        }

        if( failed ) {

            return 1;
        }

        snap_key( key );
        find_key( key );

        // Stays until the next key
        // 保留到下一次按鍵為止
        text = hal_notice();
        if( text && !message ) {

            message = text;
        }
        if( message ) {

            tui_clear( 21, 0, 1, TUI_COLS, WHITE_BLUE );
            tui_text( 21, 0, YELLOW_RED, message );
        }
        find_draw();

        tui_flush();
        sys_idle();
    }
}
