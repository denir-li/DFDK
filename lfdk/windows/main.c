/*
 * LFDK - Linux Firmware Debug Kit
 * File: windows/main.c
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
/*
 * Windows, including Windows PE. lfdd.sys next to this program is loaded
 * while it runs, unless it is loaded already.
 */
#include <windows.h>
#include <winioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../lfdd/windows/lfddw.h"
#include "../hal.h"
#include "../lfdk.h"
#include "../x86/x86.h"


static HANDLE lfdd = INVALID_HANDLE_VALUE;
static SC_HANDLE service;                   /* if this process loaded the driver */
static const char *error = "";
static const char *notice;


const char *hal_error( void ) {

    return error;
}


const char *hal_notice( void ) {

    const char *text = notice;

    notice = NULL;
    return text;
}


/* The first one of a screen update is shown */
static void set_notice( const char *text ) {

    if( !notice ) {

        notice = text;
    }
}


/*
 * Loading the driver
 */
static int enable_privilege( void ) {

    TOKEN_PRIVILEGES tp;
    HANDLE token;
    DWORD err = ERROR_ACCESS_DENIED;

    if( !OpenProcessToken( GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token ) ) {

        return 1;
    }

    tp.PrivilegeCount = 1;
    tp.Privileges[ 0 ].Attributes = SE_PRIVILEGE_ENABLED;
    if( LookupPrivilegeValue( NULL, SE_LOAD_DRIVER_NAME, &tp.Privileges[ 0 ].Luid )
        && AdjustTokenPrivileges( token, FALSE, &tp, 0, NULL, NULL ) ) {

        // Succeeds even if nothing was enabled
        err = GetLastError();
    }

    CloseHandle( token );
    return err != ERROR_SUCCESS;
}


static HANDLE open_device( void ) {

    return CreateFileA( "\\\\.\\"LFDDW_NAME, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL );
}


static void explain( DWORD err ) {

    fprintf( stderr, "Cannot load lfdd.sys: error %lu\n", (unsigned long)err );
    switch( err ) {

        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            fprintf( stderr, "It has to be in the directory of this program, on a local disk.\n" );
            break;

        case ERROR_INVALID_IMAGE_HASH:
            fprintf( stderr, "Windows does not accept its signature. Sign it with sign.ps1, switch Secure Boot\n"
                             "off in the firmware setup, run \"bcdedit /set testsigning on\" and restart.\n" );
            break;

        case ERROR_DRIVER_BLOCKED:
            fprintf( stderr, "It is blocked by a policy of this computer.\n" );
            break;

        case ERROR_BAD_EXE_FORMAT:
            fprintf( stderr, "It is not made for this version of Windows (32 or 64 bits).\n" );
            break;
    }
}


static void driver_close( void ) {

    SERVICE_STATUS status;

    if( lfdd != INVALID_HANDLE_VALUE ) {

        CloseHandle( lfdd );
        lfdd = INVALID_HANDLE_VALUE;
    }

    if( service ) {

        ControlService( service, SERVICE_CONTROL_STOP, &status );
        DeleteService( service );
        CloseServiceHandle( service );
        service = NULL;
    }
}


static int load_driver( void ) {

    wchar_t path[ MAX_PATH + 16 ];
    wchar_t *name;
    SC_HANDLE scm;
    DWORD err = 0;

    if( !GetModuleFileNameW( NULL, path, MAX_PATH ) || !(name = wcsrchr( path, L'\\' )) ) {

        fprintf( stderr, "Cannot find the directory of this program\n" );
        return 1;
    }
    wcscpy( name + 1, L"lfdd.sys" );

    if( GetFileAttributesW( path ) == INVALID_FILE_ATTRIBUTES ) {

        explain( ERROR_FILE_NOT_FOUND );
        return 1;
    }

    scm = OpenSCManager( NULL, NULL, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE );
    if( scm ) {

        service = CreateServiceW( scm, L""LFDDW_NAME, L"Linux Firmware Debug Driver", SERVICE_ALL_ACCESS
                                , SERVICE_KERNEL_DRIVER, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL
                                , path, NULL, NULL, NULL, NULL, NULL );
        if( !service && (GetLastError() == ERROR_SERVICE_EXISTS) ) {

            // Left over from a run that did not end properly
            service = OpenServiceW( scm, L""LFDDW_NAME, SERVICE_ALL_ACCESS );
            if( service ) {

                ChangeServiceConfigW( service, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE
                                    , path, NULL, NULL, NULL, NULL, NULL, NULL );
            }
        }
    }

    if( !service || (!StartService( service, 0, NULL ) && (GetLastError() != ERROR_SERVICE_ALREADY_RUNNING)) ) {

        err = GetLastError();
    }

    if( scm ) {

        CloseServiceHandle( scm );
    }

    if( err ) {

        explain( err );
        driver_close();
    }

    return err != 0;
}


static int driver_open( void ) {

    struct lfddw_req_t req = { .space = LFDDW_VERSION_CHECK, .size = 1 };
    DWORD len;

    if( enable_privilege() ) {

        fprintf( stderr, "Cannot access the hardware: must be run as administrator\n" );
        return 1;
    }

    lfdd = open_device();
    if( lfdd == INVALID_HANDLE_VALUE ) {

        if( load_driver() ) {

            return 1;
        }

        lfdd = open_device();
        if( lfdd == INVALID_HANDLE_VALUE ) {

            fprintf( stderr, "Cannot open the driver: error %lu\n", (unsigned long)GetLastError() );
            driver_close();
            return 1;
        }
    }

    if( !DeviceIoControl( lfdd, LFDDW_IOCTL, &req, sizeof( req ), &req, sizeof( req ), &len, NULL )
        || (req.addr != LFDDW_VERSION) ) {

        fprintf( stderr, "The loaded lfdd driver is from another version. Remove it with \"sc stop lfdd\".\n" );
        driver_close();
        return 1;
    }

    return 0;
}


/*
 * Hardware, through the driver. done returns how many bytes were accessed.
 */
static int transfer( int space, int write, uint64_t addr, uint8_t *data, unsigned int size, unsigned int *done ) {

    struct lfddw_req_t req = { .space = space, .write = write, .addr = addr, .size = size };
    DWORD len;

    memset( req.data, 0xff, sizeof( req.data ) );
    if( write ) {

        memcpy( req.data, data, size );
    }

    if( !DeviceIoControl( lfdd, LFDDW_IOCTL, &req, sizeof( req ), &req, sizeof( req ), &len, NULL ) ) {

        error = "The driver refused a request";
        return 1;
    }

    if( !write ) {

        memcpy( data, req.data, size );
    }
    *done = req.size;
    return 0;
}


uint8_t phys_read8( uint64_t addr ) {

    uint8_t value = 0xff;
    unsigned int done;

    transfer( LFDDW_MEM, 0, addr, &value, 1, &done );
    return value;
}


void phys_write8( uint64_t addr, uint8_t value ) {

    unsigned int done;

    transfer( LFDDW_MEM, 1, addr, &value, 1, &done );
}


/* The PCIe extended space is only used through ECAM. MCFG tells where it is. */
static void find_ecam( void ) {

    static uint8_t table[ 4096 ];
    uint64_t base;
    UINT len = GetSystemFirmwareTable( 0x41435049 /* ACPI */, 0x4746434d /* MCFG */, table, sizeof( table ) );

    // First allocation structure, of segment 0
    if( (len >= 60) && (len <= sizeof( table )) && !table[ 52 ] && !table[ 53 ] ) {

        memcpy( &base, table + 44, sizeof( base ) );
        x86_set_ecam( base, table[ 54 ], table[ 55 ] );
    }
    else {

        x86_find_ecam( 0 );
    }
}


unsigned int hal_caps( void ) {

    return HAL_CAP_MEM64 | (x86_has_ecam() ? HAL_CAP_PCIEXT : 0);
}


static int pci_transfer( int write, int bus, int dev, int fun, int reg, uint8_t *data, unsigned int size, unsigned int *done ) {

    uint64_t addr = ((uint32_t)bus << 20) | (dev << 15) | (fun << 12) | reg;

    if( reg > 0xff ) {

        addr = x86_ecam_addr( bus, dev, fun, reg );
        if( !addr ) {

            memset( data, 0xff, size );
            *done = 0;
            return 0;
        }
        return transfer( LFDDW_MEM, write, addr, data, size, done );
    }

    return transfer( LFDDW_PCI, write, addr, data, size, done );
}


int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint8_t data[ 2 ];
    unsigned int done;

    if( pci_transfer( 0, bus, dev, fun, reg, data, 2, &done ) ) {

        return 1;
    }

    // Nothing for a bus, two bytes of all ones for a device that does not exist
    *value = (done == 2) ? data[ 0 ] | (data[ 1 ] << 8) : 0xffff;
    return 0;
}


int hal_pci_write8( int bus, int dev, int fun, int reg, uint8_t value ) {

    unsigned int done;

    if( pci_transfer( 1, bus, dev, fun, reg, &value, 1, &done ) ) {

        return 1;
    }

    if( !done ) {

        set_notice( "Not written: Windows does not reach this register" );
    }
    return 0;
}


int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    unsigned int done;

    if( pci_transfer( 0, bus, dev, fun, page * HAL_PAGE_SIZE, buf, HAL_PAGE_SIZE, &done ) ) {

        return 1;
    }

    if( done < HAL_PAGE_SIZE ) {

        set_notice( "Not readable: Windows does not reach these registers" );
    }
    return 0;
}


int hal_mem_write8( uint64_t addr, uint8_t value ) {

    unsigned int done;

    if( transfer( LFDDW_MEM, 1, addr, &value, 1, &done ) ) {

        return 1;
    }

    if( !done ) {

        set_notice( "Not written: Windows does not map this address" );
    }
    return 0;
}


int hal_mem_read_page( uint64_t addr, uint8_t *buf ) {

    unsigned int done;

    if( transfer( LFDDW_MEM, 0, addr, buf, HAL_PAGE_SIZE, &done ) ) {

        return 1;
    }

    if( done < HAL_PAGE_SIZE ) {

        set_notice( "Not readable: Windows does not map this address" );
    }
    return 0;
}


int hal_io_write8( uint16_t port, uint8_t value ) {

    unsigned int done;

    return transfer( LFDDW_IO, 1, port, &value, 1, &done );
}


int hal_io_read_page( uint16_t port, uint8_t *buf ) {

    unsigned int done;

    return transfer( LFDDW_IO, 0, port, buf, HAL_PAGE_SIZE, &done );
}


int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    unsigned int done;

    return transfer( LFDDW_CMOS, 1, idx, &value, 1, &done );
}


int hal_cmos_read_page( uint8_t *buf ) {

    unsigned int done;

    return transfer( LFDDW_CMOS, 0, 0, buf, HAL_PAGE_SIZE, &done );
}


/*
 * Screen and keyboard: a console screen buffer of its own. The attributes of
 * the console are those of PC text mode.
 */
static HANDLE con_in, con_out;
static DWORD con_mode;


static int con_open( void ) {

    COORD size = { TUI_COLS, TUI_ROWS };
    SMALL_RECT window = { 0, 0, TUI_COLS - 1, TUI_ROWS - 1 };
    CONSOLE_CURSOR_INFO cursor = { 1, FALSE };

    con_in = GetStdHandle( STD_INPUT_HANDLE );
    con_out = CreateConsoleScreenBuffer( GENERIC_READ | GENERIC_WRITE, 0, NULL, CONSOLE_TEXTMODE_BUFFER, NULL );
    if( (con_out == INVALID_HANDLE_VALUE) || !GetConsoleMode( con_in, &con_mode ) ) {

        return 1;
    }

    // The buffer cannot be smaller than the window, nor the other way round
    SetConsoleScreenBufferSize( con_out, size );
    SetConsoleWindowInfo( con_out, TRUE, &window );
    SetConsoleScreenBufferSize( con_out, size );

    SetConsoleCursorInfo( con_out, &cursor );
    SetConsoleMode( con_in, 0 );
    return !SetConsoleActiveScreenBuffer( con_out );
}


static void con_close( void ) {

    SetConsoleMode( con_in, con_mode );
    SetConsoleActiveScreenBuffer( GetStdHandle( STD_OUTPUT_HANDLE ) );
    CloseHandle( con_out );
}


void con_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    CHAR_INFO cells[ TUI_COLS ];
    COORD size = { len, 1 }, from = { 0, 0 };
    SMALL_RECT to = { col, row, col + len - 1, row };
    int i;

    for( i = 0 ; i < len ; i++ ) {

        cells[ i ].Attributes = attr;
        cells[ i ].Char.UnicodeChar = (unsigned char)text[ i ];
    }

    WriteConsoleOutputW( con_out, cells, size, from, &to );
}


void con_present( void ) {

}


int con_getkey( void ) {

    INPUT_RECORD in;
    DWORD count;

    while( GetNumberOfConsoleInputEvents( con_in, &count ) && count && ReadConsoleInputW( con_in, &in, 1, &count ) ) {

        if( (in.EventType != KEY_EVENT) || !in.Event.KeyEvent.bKeyDown ) {

            continue;
        }

        switch( in.Event.KeyEvent.wVirtualKeyCode ) {

            case VK_UP:         return HKEY_UP;
            case VK_DOWN:       return HKEY_DOWN;
            case VK_LEFT:       return HKEY_LEFT;
            case VK_RIGHT:      return HKEY_RIGHT;
            case VK_PRIOR:      return HKEY_PGUP;
            case VK_NEXT:       return HKEY_PGDN;
            case VK_RETURN:     return HKEY_ENTER;
        }

        if( (in.Event.KeyEvent.uChar.UnicodeChar >= ' ') && (in.Event.KeyEvent.uChar.UnicodeChar <= '~') ) {

            return in.Event.KeyEvent.uChar.UnicodeChar;
        }
    }

    return HKEY_NONE;
}


/*
 * System
 */
void sys_time( int *hour, int *min, int *sec ) {

    SYSTEMTIME now;

    GetLocalTime( &now );
    *hour = now.wHour;
    *min = now.wMinute;
    *sec = now.wSecond;
}


void sys_idle( void ) {

    Sleep( 1 );
}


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


/* The window is being closed */
static BOOL WINAPI on_close( DWORD event ) {

    if( event == CTRL_CLOSE_EVENT ) {

        driver_close();
    }
    return FALSE;
}


/* By default a sleep takes up to 16ms. winmm.dll may be missing. */
static void fast_timer( void ) {

    typedef UINT (WINAPI *Begin_t)( UINT );
    HMODULE dll = LoadLibraryA( "winmm.dll" );
    Begin_t begin = dll ? (Begin_t)(void *)GetProcAddress( dll, "timeBeginPeriod" ) : NULL;

    if( begin ) {

        begin( 1 );
    }
}


int main( int argc, char **argv ) {

    char pciname[ MAX_PATH + 16 ] = "";
    char *slash;
    int i, failed, maxbus = LFDK_MAX_PCIBUS - 1;

    // pci.ids is expected next to the program
    if( GetModuleFileNameA( NULL, pciname, MAX_PATH ) && (slash = strrchr( pciname, '\\' )) ) {

        slash[ 1 ] = 0;
    }
    strcat( pciname, "pci.ids" );

    for( i = 1 ; i < argc ; i++ ) {

        if( !strcmp( argv[ i ], "-n" ) && ((i + 1) < argc) ) {

            snprintf( pciname, sizeof( pciname ), "%s", argv[ ++i ] );
            continue;
        }
        if( !strcmp( argv[ i ], "-b" ) && ((i + 1) < argc) ) {

            maxbus = atoi( argv[ ++i ] );
            if( (maxbus >= 0) && (maxbus < LFDK_MAX_PCIBUS) ) {

                continue;
            }
        }

        printf( LFDK_VERTEXT"\n"LFDK_COPYRIGHT );
        printf( "Usage: "LFDK_PROGNAME" [-h] [-n pci.ids] [-b 255]\n" );
        return 1;
    }

    if( driver_open() ) {

        return 1;
    }

    if( con_open() ) {

        fprintf( stderr, "This program needs a console window\n" );
        driver_close();
        return 1;
    }

    find_ecam();
    fast_timer();
    SetConsoleCtrlHandler( on_close, TRUE );

    failed = lfdk_run( pciname, maxbus );

    con_close();
    driver_close();

    if( failed ) {

        fprintf( stderr, "Cannot execute command: %s\n", hal_error() );
        return 1;
    }

    printf( LFDK_VERTEXT"\n"LFDK_COPYRIGHT );
    return 0;
}
