/*
 * DFDK - Denir Firmware Debug Kit
 * File: posix/curses.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir.li@gmail.com>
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
/* Screen, keyboard, files and main() for Linux, FreeBSD and Haiku */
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


const char *hal_error( void ) {

    return platform_error;
}


int posix_fail( void ) {

    platform_error = strerror( errno );
    return 1;
}


static const char *notice;


void posix_notice( const char *text ) {

    if( !notice ) {

        notice = text;
    }
}


const char *hal_notice( void ) {

    const char *text = notice;

    notice = NULL;
    return text;
}


/*
 * Screen and keyboard, through ncurses
 */
static void con_open( void ) {

    // PC attributes have the red and blue bits swapped
    static const short color[ 8 ] = { COLOR_BLACK, COLOR_BLUE, COLOR_GREEN, COLOR_CYAN
                                    , COLOR_RED, COLOR_MAGENTA, COLOR_YELLOW, COLOR_WHITE };
    int i;

#if defined( DFDK_EMBED ) && !defined( __FreeBSD__ )
    posix_find_terminal();
#endif
    // How long to wait for the rest of a key sequence after ESC, in ms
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


void con_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    int pair = ((attr >> 1) & 0x38) | (attr & 0x07);

    attrset( COLOR_PAIR( pair ) | ((attr & 0x08) ? A_BOLD : 0) );
    mvaddnstr( row, col, text, len );
}


void con_present( void ) {

    refresh();
}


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
 */
void sys_time( int *hour, int *min, int *sec ) {

    time_t timer = time( NULL );
    struct tm *now = localtime( &timer );

    *hour = now->tm_hour;
    *min = now->tm_min;
    *sec = now->tm_sec;
}


void sys_idle( void ) {

    usleep( 1000 );
}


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
