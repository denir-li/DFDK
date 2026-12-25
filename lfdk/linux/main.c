/*
 * LFDK - Linux Firmware Debug Kit
 * File: linux/main.c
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
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/io.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <ncurses.h>

#include "../../lfdd/lfdd.h"
#include "../hal.h"
#include "../lfdk.h"


#define DEFAULT_PCINAME     "/usr/share/misc/pci.ids"
#define CMOS_ADDR_PORT      0x70
#define CMOS_DATA_PORT      0x71


static int lfdd = -1;
static const char *error = "";


/*
 * Hardware, through the lfdd driver
 */
static int command( unsigned long cmd, void *data ) {

    if( ioctl( lfdd, cmd, data ) ) {

        error = strerror( errno );
        return 1;
    }

    return 0;
}


unsigned int hal_caps( void ) {

    return HAL_CAP_PCIEXT | HAL_CAP_MEM64;
}


const char *hal_error( void ) {

    return error;
}


int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    struct lfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = reg };

    if( command( LFDD_PCIE_READ_WORD, &d ) ) {

        return 1;
    }

    *value = d.buf;
    return 0;
}


int hal_pci_write8( int bus, int dev, int fun, int reg, uint8_t value ) {

    struct lfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = reg, .buf = value };

    return command( LFDD_PCIE_WRITE_BYTE, &d );
}


int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    struct lfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = page * HAL_PAGE_SIZE };

    if( command( LFDD_PCIE_READ_256BYTE, &d ) ) {

        return 1;
    }

    memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
    return 0;
}


int hal_mem_write8( uint64_t addr, uint8_t value ) {

    struct lfdd_mem_t d = { .addr = addr, .buf = value };

    // An address that cannot be mapped reads as FF and ignores writes
    if( command( LFDD_MEM_WRITE_BYTE, &d ) ) {

        return (errno != EINVAL) && (errno != ENOMEM);
    }

    return 0;
}


int hal_mem_read_page( uint64_t addr, uint8_t *buf ) {

    struct lfdd_mem_t d = { .addr = addr };

    if( command( LFDD_MEM_READ_256BYTE, &d ) ) {

        return 1;
    }

    memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
    return 0;
}


int hal_io_write8( uint16_t port, uint8_t value ) {

    struct lfdd_io_t d = { .addr = port, .buf = value };

    return command( LFDD_IO_WRITE_BYTE, &d );
}


int hal_io_read_page( uint16_t port, uint8_t *buf ) {

    struct lfdd_io_t d = { .addr = port };

    if( command( LFDD_IO_READ_256BYTE, &d ) ) {

        return 1;
    }

    memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
    return 0;
}


int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    outb( idx, CMOS_ADDR_PORT );
    outb( value, CMOS_DATA_PORT );
    return 0;
}


int hal_cmos_read_page( uint8_t *buf ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        outb( i, CMOS_ADDR_PORT );
        buf[ i ] = inb( CMOS_DATA_PORT );
    }

    // Bit 7 of the index masks NMI, do not leave it set
    outb( 0x0d, CMOS_ADDR_PORT );
    inb( CMOS_DATA_PORT );
    return 0;
}


/*
 * Screen and keyboard, through ncurses
 */
static void con_open( void ) {

    // PC attributes have the red and blue bits swapped
    static const short color[ 8 ] = { COLOR_BLACK, COLOR_BLUE, COLOR_GREEN, COLOR_CYAN
                                    , COLOR_RED, COLOR_MAGENTA, COLOR_YELLOW, COLOR_WHITE };
    int i;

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


static void usage( void ) {

    fprintf( stderr, "\n"LFDK_VERTEXT"\n"LFDK_COPYRIGHT );
    fprintf( stderr, "Usage: "LFDK_PROGNAME" [-h] [-d /dev/lfdd] [-n ./pci.ids] [-b 255]\n" );
    fprintf( stderr, "\t-n\tFilename of PCI Name Database, default is "DEFAULT_PCINAME"\n" );
    fprintf( stderr, "\t-d\tDevice name of Linux Firmware Debug Driver, default is "LFDD_DEFAULT_PATH"\n" );
    fprintf( stderr, "\t-b\tMaximum PCI Bus number to scan, default is 255\n" );
    fprintf( stderr, "\t-h\tprint this message.\n\n" );
}


int main( int argc, char **argv ) {

    const char *device = LFDD_DEFAULT_PATH;
    const char *pciname = DEFAULT_PCINAME;
    int c, failed, maxbus = LFDK_MAX_PCIBUS - 1;

    while( (c = getopt( argc, argv, "b:n:d:h" )) != -1 ) {

        switch( c ) {

            case 'd':
                device = optarg;
                break;

            case 'n':
                pciname = optarg;
                break;

            case 'b':
                maxbus = atoi( optarg );
                if( (maxbus < 0) || (maxbus >= LFDK_MAX_PCIBUS) ) {

                    fprintf( stderr, "Maximum PCI Bus value must be less than %d\n", LFDK_MAX_PCIBUS );
                    return 1;
                }
                break;

            default:
                usage();
                return 1;
        }
    }

    lfdd = open( device, O_RDWR );
    if( lfdd < 0 ) {

        fprintf( stderr, "Cannot open device %s: %s\n", device, strerror( errno ) );
        return 1;
    }

    if( ioperm( CMOS_ADDR_PORT, 2, 1 ) ) {

        fprintf( stderr, "Cannot access CMOS ports: %s\n", strerror( errno ) );
        close( lfdd );
        return 1;
    }

    con_open();
    failed = lfdk_run( pciname, maxbus );
    endwin();
    close( lfdd );

    if( failed ) {

        fprintf( stderr, "Cannot execute command: %s\n\n", hal_error() );
        return 1;
    }

    usage();
    return 0;
}
