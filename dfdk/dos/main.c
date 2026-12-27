/*
 * DFDK - Denir Firmware Debug Kit
 * File: dos/main.c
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
 * DOS with a 32-bit DPMI host, built with DJGPP
 * 具備 32 位元 DPMI host 的 DOS，以 DJGPP 編譯
 */
#include <bios.h>
#include <conio.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/farptr.h>
#include <sys/movedata.h>
#include <sys/segments.h>
#include <unistd.h>

#include "../hal.h"
#include "../dfdk.h"
#include "../x86/x86.h"


#define TEXT_VRAM       0xb8000
#define MAP_SIZE        4096


/*
 * Physical memory. The first megabyte is reachable at any time, the rest is
 * mapped by the DPMI host. One page stays mapped until another is needed.
 *
 * 實體記憶體。前 1MB 隨時可以存取，其餘由 DPMI host 對應。會保留一個已對應的分
 * 頁，直到需要另一個為止。
 */
static int map_selector;
static uint32_t map_page = 0xffffffff;


/*
 * Lets the DPMI host map the page of an address, if it is not the one that is
 * mapped already. Nonzero if it refuses.
 *
 * 要求 DPMI host 對應某位址所在的分頁（若尚未對應）。被拒絕時傳回非零。
 */
static int map( uint32_t addr ) {

    static __dpmi_meminfo info;
    static int mapped = 0;

    addr &= ~(uint32_t)(MAP_SIZE - 1);
    if( addr == map_page ) {

        return 0;
    }

    if( mapped ) {

        __dpmi_free_physical_address_mapping( &info );
        mapped = 0;
    }
    map_page = 0xffffffff;

    info.address = addr;
    info.size = MAP_SIZE;
    if( __dpmi_physical_address_mapping( &info ) ) {

        return 1;
    }
    mapped = 1;

    if( __dpmi_set_segment_base_address( map_selector, info.address ) ) {

        return 1;
    }

    map_page = addr;
    return 0;
}


/*
 * Selector and offset of an address. Returns nonzero if it is not reachable.
 * 取得位址的 selector 與 offset。無法存取時傳回非零。
 */
static int locate( uint64_t addr, int *selector, uint32_t *offset ) {

    if( addr < 0x100000 ) {

        *selector = _dos_ds;
        *offset = addr;
        return 0;
    }

    *selector = map_selector;
    *offset = addr & (MAP_SIZE - 1);
    return (addr >> 32) || map( addr );
}


/*
 * Reads one value of physical memory, see x86.h.
 * 讀取實體記憶體的一個值，請見 x86.h。
 */
uint32_t phys_read( uint64_t addr, int size ) {

    int selector;
    uint32_t offset;

    if( locate( addr, &selector, &offset ) ) {

        return 0xffffffff;
    }

    switch( size ) {

        case 1:     return _farpeekb( selector, offset );
        case 2:     return _farpeekw( selector, offset );
        default:    return _farpeekl( selector, offset );
    }
}


/*
 * Writes one value to physical memory, see x86.h.
 * 將一個值寫入實體記憶體，請見 x86.h。
 */
void phys_write( uint64_t addr, uint32_t value, int size ) {

    int selector;
    uint32_t offset;

    if( locate( addr, &selector, &offset ) ) {

        return;
    }

    switch( size ) {

        case 1:     _farpokeb( selector, offset, value );   break;
        case 2:     _farpokew( selector, offset, value );   break;
        default:    _farpokel( selector, offset, value );   break;
    }
}


/*
 * Which of the optional abilities this platform has.
 * 此平台具備哪些選用能力。
 */
unsigned int hal_caps( void ) {

    return x86_has_ecam() ? HAL_CAP_PCIEXT : 0;
}


/*
 * Screen and keyboard
 * 螢幕與鍵盤
 */

/*
 * Shows a piece of text with one attribute.
 * 以單一屬性顯示一段文字。
 */
void con_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    unsigned short cells[ TUI_COLS ];
    int i;

    for( i = 0 ; i < len ; i++ ) {

        cells[ i ] = (attr << 8) | (unsigned char)text[ i ];
    }

    dosmemput( cells, len * 2, TEXT_VRAM + (row * TUI_COLS + col) * 2 );
}


/*
 * All changes of this frame have been drawn.
 * 本次畫面的變動已全部繪製完成。
 */
void con_present( void ) {

}


/*
 * The next key, or HKEY_NONE. Never waits.
 * 下一個按鍵，沒有則為 HKEY_NONE。絕不等待。
 */
int con_getkey( void ) {

    int key;

    if( !bioskey( 0x11 ) ) {

        return HKEY_NONE;
    }

    key = bioskey( 0x10 );
    switch( key >> 8 ) {

        case 0x48:  return HKEY_UP;
        case 0x50:  return HKEY_DOWN;
        case 0x4b:  return HKEY_LEFT;
        case 0x4d:  return HKEY_RIGHT;
        case 0x49:  return HKEY_PGUP;
        case 0x51:  return HKEY_PGDN;
        case 0x41:  return HKEY_F7;
    }

    key &= 0xff;
    return (key == '\r') ? HKEY_ENTER : key;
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

    struct time now;

    gettime( &now );
    *hour = now.ti_hour;
    *min = now.ti_min;
    *sec = now.ti_sec;
}


/*
 * Short pause between two frames, so that the CPU is not kept busy.
 * 兩次畫面之間的短暫停頓，避免 CPU 持續忙碌。
 */
void sys_idle( void ) {

    delay( 1 );
}


/*
 * Loads a whole file into memory, NULL if that fails.
 * 將整個檔案讀入記憶體，失敗時為 NULL。
 */
char *sys_load_file( const char *path, size_t *len ) {

    char *text = NULL;
    long size;
    FILE *f = fopen( path, "rb" );

    if( !f ) {

        return NULL;
    }

    if( !fseek( f, 0, SEEK_END ) && ((size = ftell( f )) > 0)
        && !fseek( f, 0, SEEK_SET ) && (text = malloc( size )) ) {

        *len = fread( text, 1, size, f );
    }

    fclose( f );
    return text;
}

/*
 * In the current directory
 * 在目前目錄中
 */

/*
 * Writes the next part of a file, see hal.h.
 * 寫入檔案的下一部分，請見 hal.h。
 */
int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len ) {

    FILE *f = fopen( path, off ? "ab" : "wb" );
    int failed;

    if( !f ) {

        return 1;
    }

    failed = fwrite( buf, 1, len, f ) != len;
    return fclose( f ) || failed;
}


/*
 * Reads a part of a file, see hal.h.
 * 讀取檔案的一部分，請見 hal.h。
 */
long sys_read_file( const char *path, uint32_t off, void *buf, size_t len ) {

    FILE *f = fopen( path, "rb" );
    long done = 0;

    if( !f ) {

        return -1;
    }

    if( !fseek( f, off, SEEK_SET ) ) {

        done = fread( buf, 1, len, f );
    }

    fclose( f );
    return done;
}


/*
 * Where the ACPI and SMBIOS tables begin, as far as the system tells.
 * 系統所提供的 ACPI 與 SMBIOS 表格起始位址。
 */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    (void)rsdp;
    (void)smbios;
}


/*
 * Reads the options, opens the platform and runs the program.
 * 讀取命令列選項、開啟平台並執行程式。
 */
int main( int argc, char **argv ) {

    static char pciname[ 260 ];
    char *slash;
    int c, maxbus = DFDK_MAX_PCIBUS - 1;

    // pci.ids is expected next to the program
    // 預期 pci.ids 與程式位於同一目錄
    slash = strrchr( argv[ 0 ], '/' );
    snprintf( pciname, sizeof( pciname ), "%.*spci.ids", slash ? (int)(slash - argv[ 0 ] + 1) : 0, argv[ 0 ] );

    while( (c = getopt( argc, argv, "b:n:h" )) != -1 ) {

        switch( c ) {

            case 'n':
                snprintf( pciname, sizeof( pciname ), "%s", optarg );
                break;

            case 'b':
                maxbus = atoi( optarg );
                if( (maxbus >= 0) && (maxbus < DFDK_MAX_PCIBUS) ) {

                    break;
                }
                /* 接續執行下一個 case */
                /* fall through */

            default:
                printf( DFDK_VERTEXT"\n"DFDK_COPYRIGHT );
                printf( "Usage: "DFDK_PROGNAME" [-h] [-n pci.ids] [-b 255]\n" );
                return 1;
        }
    }

    map_selector = __dpmi_allocate_ldt_descriptors( 1 );
    if( (map_selector == -1) || __dpmi_set_segment_limit( map_selector, MAP_SIZE - 1 ) ) {

        printf( "No DPMI selector available\n" );
        return 1;
    }

    x86_find_ecam( 0 );

    textmode( C80 );
    _setcursortype( _NOCURSOR );

    dfdk_run( pciname, maxbus );

    textmode( C80 );
    _setcursortype( _NORMALCURSOR );
    printf( DFDK_VERTEXT"\n"DFDK_COPYRIGHT );

    return 0;
}
