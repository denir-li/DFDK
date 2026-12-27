/*
 * DFDK - Denir Firmware Debug Kit
 * File: posix/curses.c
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
 * Screen, keyboard, files and main() for Linux, FreeBSD and Haiku
 * Linux、FreeBSD 與 Haiku 的螢幕、鍵盤、檔案與 main()
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <curses.h>

#include "../hal.h"
#include "../dfdk.h"
#include "posix.h"


const char *platform_error = "";


/*
 * Why the program had to end.
 * 程式必須結束的原因。
 */
const char *hal_error( void ) {

    return platform_error;
}


/*
 * Sets the error from errno. Returns 1, so that it can end a failing
 * function.
 *
 * 依 errno 設定錯誤訊息。傳回 1，方便失敗的函式直接使用。
 */
int posix_fail( void ) {

    platform_error = strerror( errno );
    return 1;
}


static const char *notice;


/*
 * Keeps the first notice until hal_notice() asks for it.
 * 保留第一則通知，直到 hal_notice() 取用。
 */
void posix_notice( const char *text ) {

    if( !notice ) {

        notice = text;
    }
}


/*
 * Why something was refused, once. See hal.h.
 * 某項存取被拒絕的原因，只傳回一次。請見 hal.h。
 */
const char *hal_notice( void ) {

    const char *text = notice;

    notice = NULL;
    return text;
}


/*
 * Screen and keyboard, through ncurses
 * 螢幕與鍵盤，透過 ncurses
 */

/*
 * Starts ncurses, with a color pair for every attribute.
 * 啟動 ncurses，並為每種屬性建立顏色配對。
 */
static void con_open( void ) {

    // PC attributes have the red and blue bits swapped
    // PC 屬性的紅色與藍色位元順序相反
    static const short color[ 8 ] = { COLOR_BLACK, COLOR_BLUE, COLOR_GREEN, COLOR_CYAN
                                    , COLOR_RED, COLOR_MAGENTA, COLOR_YELLOW, COLOR_WHITE };
    int i;

#if defined( DFDK_EMBED ) && !defined( __FreeBSD__ )
    posix_find_terminal();
#endif
    // How long to wait for the rest of a key sequence after ESC, in ms
    // 收到 ESC 後，等待按鍵序列其餘部分的時間（毫秒）
    set_escdelay( 50 );
    initscr();
    start_color();
    cbreak();
    noecho();
    nodelay( stdscr, 1 );
    keypad( stdscr, 1 );
    curs_set( 0 );

    for( i = 1 ; i < 64 ; i++ ) {

        init_pair( i, color[ i & 7 ], color[ i >> 3 ] );
    }
}


/*
 * Shows a piece of text with one attribute.
 * 以單一屬性顯示一段文字。
 */
void con_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    int pair = ((attr >> 1) & 0x38) | (attr & 0x07);

    attrset( COLOR_PAIR( pair ) | ((attr & 0x08) ? A_BOLD : 0) );
    mvaddnstr( row, col, text, len );
}


/*
 * All changes of this frame have been drawn.
 * 本次畫面的變動已全部繪製完成。
 */
void con_present( void ) {

    refresh();
}


/*
 * The next key, or HKEY_NONE. Never waits.
 * 下一個按鍵，沒有則為 HKEY_NONE。絕不等待。
 */
int con_getkey( void ) {

    int key = getch();

    switch( key ) {

        case ERR:           return HKEY_NONE;
        case '\r':
        case KEY_ENTER:     return HKEY_ENTER;
        case KEY_UP:        return HKEY_UP;
        case KEY_DOWN:      return HKEY_DOWN;
        case KEY_LEFT:      return HKEY_LEFT;
        case KEY_RIGHT:     return HKEY_RIGHT;
        case KEY_PPAGE:     return HKEY_PGUP;
        case KEY_NPAGE:     return HKEY_PGDN;
        case KEY_F( 7 ):    return HKEY_F7;
        case 0x7f:
        case KEY_BACKSPACE: return HKEY_BACKSPACE;
    }

    return (key < 0x100) ? key : HKEY_NONE;
}


/*
 * System
 * 系統
 */

/*
 * Local time of day.
 * 目前的本地時間。
 */
void sys_time( int *hour, int *min, int *sec ) {

    time_t timer = time( NULL );
    struct tm *now = localtime( &timer );

    *hour = now->tm_hour;
    *min = now->tm_min;
    *sec = now->tm_sec;
}


/*
 * Short pause between two frames, so that the CPU is not kept busy.
 * 兩次畫面之間的短暫停頓，避免 CPU 持續忙碌。
 */
void sys_idle( void ) {

    usleep( 1000 );
}


/*
 * Loads a whole file into memory, NULL if that fails.
 * 將整個檔案讀入記憶體，失敗時為 NULL。
 */
char *sys_load_file( const char *path, size_t *len ) {

    struct stat st;
    char *text = NULL;
    FILE *f = fopen( path, "rb" );

    if( !f ) {

        return NULL;
    }

    if( !fstat( fileno( f ), &st ) && (st.st_size > 0) && (text = malloc( st.st_size )) ) {

        *len = fread( text, 1, st.st_size, f );
    }

    fclose( f );
    return text;
}


/*
 * In the current directory. This runs as root, so it does not follow a link
 * that somebody may have put there.
 *
 * 位於目前目錄。程式以 root 執行，因此不跟隨他人可能放置的符號連結。
 */
int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len ) {

    int fd = open( path, O_WRONLY | O_NOFOLLOW | (off ? O_APPEND : O_CREAT | O_TRUNC), 0644 );
    int failed;

    if( fd < 0 ) {

        return 1;
    }

    failed = write( fd, buf, len ) != (ssize_t)len;
    return close( fd ) || failed;
}


/*
 * Reads a part of a file, see hal.h.
 * 讀取檔案的一部分，請見 hal.h。
 */
long sys_read_file( const char *path, uint32_t off, void *buf, size_t len ) {

    int fd = open( path, O_RDONLY );
    long done;

    if( fd < 0 ) {

        return -1;
    }

    done = pread( fd, buf, len, off );
    close( fd );
    return done;
}


/*
 * The text for -h.
 * -h 顯示的說明。
 */
static void usage( void ) {

    fprintf( stderr, "\n"DFDK_VERTEXT"\n"DFDK_COPYRIGHT );
    fprintf( stderr, "Usage: "DFDK_PROGNAME" [-h]%s [-n ./pci.ids] [-b 255]\n"
            , platform_device ? " [-d device]" : "" );
    fprintf( stderr, "\t-n\tFilename of PCI Name Database, default is %s\n", platform_pciids[ 0 ] );
    if( platform_device ) {

        fprintf( stderr, "\t-d\tDevice name of Denir Firmware Debug Driver, default is %s if present,\n"
                         "\t\tnone to go without it\n", platform_device );
    }
    fprintf( stderr, "\t-b\tMaximum PCI Bus number to scan, default is 255\n" );
    fprintf( stderr, "\t-h\tprint this message.\n\n" );
}


/*
 * Reads the options, opens the platform and runs the program.
 * 讀取命令列選項、開啟平台並執行程式。
 */
int main( int argc, char **argv ) {

    const char *device = platform_device;
    const char *pciname = NULL;
    int i, c, failed, maxbus = DFDK_MAX_PCIBUS - 1;

    while( (c = getopt( argc, argv, "b:n:d:h" )) != -1 ) {

        switch( c ) {

            case 'd':
                if( platform_device ) {

                    device = optarg;
                    break;
                }
                usage();
                return 1;

            case 'n':
                pciname = optarg;
                break;

            case 'b':
                maxbus = atoi( optarg );
                if( (maxbus < 0) || (maxbus >= DFDK_MAX_PCIBUS) ) {

                    fprintf( stderr, "Maximum PCI Bus value must be less than %d\n", DFDK_MAX_PCIBUS );
                    return 1;
                }
                break;

            default:
                usage();
                return 1;
        }
    }

    for( i = 0 ; !pciname && platform_pciids[ i ] ; i++ ) {

        if( !access( platform_pciids[ i ], R_OK ) ) {

            pciname = platform_pciids[ i ];
        }
    }

    if( platform_open( device ) ) {

        return 1;
    }

    con_open();
    failed = dfdk_run( pciname ? pciname : "pci.ids", maxbus );
    endwin();
    platform_close();

    if( failed ) {

        fprintf( stderr, "Cannot execute command: %s\n\n", hal_error() );
        return 1;
    }

    usage();
    return 0;
}
