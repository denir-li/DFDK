/*
 * DFDK - Denir Firmware Debug Kit
 * File: windows/main.c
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
/*
 * Windows, including Windows PE. dfdd.sys is loaded while this program runs,
 * unless it is loaded already. It is next to the program, or inside it, where
 * the option -p puts it.
 */
#include <windows.h>
#include <winioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../dfdd/windows/dfddw.h"
#include "../hal.h"
#include "../dfdk.h"
#include "../x86/x86.h"


static HANDLE dfdd = INVALID_HANDLE_VALUE;
static SC_HANDLE service;                   /* if this process loaded the driver */
static wchar_t unpacked[ MAX_PATH + 16 ];   /* driver file to be deleted again */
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
 * Files that -p has put into the program, as resources
 */
#define RES_DRIVER      "DFDD"
#define RES_PCIIDS      "PCIIDS"


static const void *packed_file( const char *name, DWORD *len ) {

    HRSRC res = FindResourceA( NULL, name, (LPCSTR)RT_RCDATA );
    HGLOBAL data = res ? LoadResource( NULL, res ) : NULL;

    *len = data ? SizeofResource( NULL, res ) : 0;
    return data ? LockResource( data ) : NULL;
}


/* path becomes that of a file in the directory of this program */
static int beside_program( wchar_t *path, const wchar_t *file ) {

    wchar_t *name;

    if( !GetModuleFileNameW( NULL, path, MAX_PATH ) || !(name = wcsrchr( path, L'\\' )) ) {

        return 1;
    }

    wcscpy( name + 1, file );
    return 0;
}


static void *read_file( const wchar_t *path, DWORD *len ) {

    HANDLE file = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    DWORD size, done;
    void *data = NULL;

    if( file == INVALID_HANDLE_VALUE ) {

        return NULL;
    }

    size = GetFileSize( file, NULL );
    if( (size != INVALID_FILE_SIZE) && size && (data = malloc( size ))
        && (!ReadFile( file, data, size, &done, NULL ) || (done != size)) ) {

        free( data );
        data = NULL;
    }

    CloseHandle( file );
    *len = size;
    return data;
}


/* Whether a PE file has a signature. Not whether it is a good one. */
static int is_signed( const uint8_t *pe, DWORD len ) {

    const IMAGE_DOS_HEADER *dos = (const void *)pe;
    const IMAGE_NT_HEADERS32 *nt;
    const IMAGE_DATA_DIRECTORY *dir;

    if( (len < sizeof( *dos )) || (dos->e_magic != IMAGE_DOS_SIGNATURE)
        || (dos->e_lfanew < 0) || (((uint64_t)dos->e_lfanew + sizeof( IMAGE_NT_HEADERS64 )) > len) ) {

        return 0;
    }

    nt = (const void *)(pe + dos->e_lfanew);
    dir = (nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC)
          ? ((const IMAGE_NT_HEADERS64 *)nt)->OptionalHeader.DataDirectory : nt->OptionalHeader.DataDirectory;
    return dir[ IMAGE_DIRECTORY_ENTRY_SECURITY ].Size != 0;
}


/* Makes a copy of this program with dfdd.sys and pci.ids inside */
static int pack( const char *out ) {

    wchar_t self[ MAX_PATH + 16 ], path[ MAX_PATH + 16 ];
    void *driver = NULL, *pciids = NULL;
    DWORD driver_len = 0, pciids_len = 0;
    HANDLE update;
    char full[ MAX_PATH ] = "";

    if( !GetModuleFileNameW( NULL, self, MAX_PATH ) || beside_program( path, L"dfdd.sys" )
        || !(driver = read_file( path, &driver_len )) ) {

        fprintf( stderr, "dfdd.sys has to be in the directory of this program\n" );
        return 1;
    }

    if( !is_signed( driver, driver_len ) ) {

        printf( "Warning: dfdd.sys is not signed, and cannot be once it is inside\n" );
    }

    beside_program( path, L"pci.ids" );
    pciids = read_file( path, &pciids_len );

    if( !GetFullPathNameA( out, MAX_PATH, full, NULL )
        || !MultiByteToWideChar( CP_ACP, 0, full, -1, path, MAX_PATH )
        || !CopyFileW( self, path, TRUE ) ) {

        fprintf( stderr, "Cannot create %s: error %lu\n", full, (unsigned long)GetLastError() );
        return 1;
    }

    // A copy from a CD would be read-only
    SetFileAttributesW( path, FILE_ATTRIBUTE_NORMAL );

    update = BeginUpdateResourceW( path, FALSE );
    if( !update
        || !UpdateResourceA( update, (LPCSTR)RT_RCDATA, RES_DRIVER, 0, driver, driver_len )
        || (pciids && !UpdateResourceA( update, (LPCSTR)RT_RCDATA, RES_PCIIDS, 0, pciids, pciids_len ))
        || !EndUpdateResourceW( update, FALSE ) ) {

        fprintf( stderr, "Cannot write to %s: error %lu\n", full, (unsigned long)GetLastError() );
        DeleteFileW( path );
        return 1;
    }

    printf( "Made %s with dfdd.sys%s inside\n", full, pciids ? " and pci.ids" : "" );
    return 0;
}


/*
 * Loading the driver
 */
static int enable_privilege( const char *name ) {

    TOKEN_PRIVILEGES tp;
    HANDLE token;
    DWORD err = ERROR_ACCESS_DENIED;

    if( !OpenProcessToken( GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token ) ) {

        return 1;
    }

    tp.PrivilegeCount = 1;
    tp.Privileges[ 0 ].Attributes = SE_PRIVILEGE_ENABLED;
    if( LookupPrivilegeValueA( NULL, name, &tp.Privileges[ 0 ].Luid )
        && AdjustTokenPrivileges( token, FALSE, &tp, 0, NULL, NULL ) ) {

        // Succeeds even if nothing was enabled
        err = GetLastError();
    }

    CloseHandle( token );
    return err != ERROR_SUCCESS;
}


static HANDLE open_device( void ) {

    return CreateFileA( "\\\\.\\"DFDDW_NAME, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL );
}


static void explain( DWORD err ) {

    fprintf( stderr, "Cannot load dfdd.sys: error %lu\n", (unsigned long)err );
    switch( err ) {

        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            fprintf( stderr, "It has to be in the directory of this program, on a local disk,\n"
                             "or inside it, see option -p.\n" );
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
    int tries;

    if( dfdd != INVALID_HANDLE_VALUE ) {

        CloseHandle( dfdd );
        dfdd = INVALID_HANDLE_VALUE;
    }

    if( service ) {

        ControlService( service, SERVICE_CONTROL_STOP, &status );
        DeleteService( service );
        CloseServiceHandle( service );
        service = NULL;
    }

    // Not possible before the driver has gone
    for( tries = 0 ; unpacked[ 0 ] && (tries < 20) ; tries++ ) {

        if( DeleteFileW( unpacked ) ) {

            unpacked[ 0 ] = 0;
            break;
        }
        Sleep( 50 );
    }
}


/*
 * Where the driver is. The one inside goes to the drivers directory of
 * Windows, as only administrators can exchange it there before it is loaded.
 */
static DWORD find_driver( wchar_t *path ) {

    HANDLE file;
    const void *data;
    DWORD len, done, err = 0;

    if( !beside_program( path, L"dfdd.sys" ) && (GetFileAttributesW( path ) != INVALID_FILE_ATTRIBUTES) ) {

        return 0;
    }

    data = packed_file( RES_DRIVER, &len );
    if( !data ) {

        return ERROR_FILE_NOT_FOUND;
    }

    if( !GetSystemDirectoryW( path, MAX_PATH - 20 ) ) {

        return GetLastError();
    }
    wcscat( path, L"\\drivers\\dfdd.sys" );

    file = CreateFileW( path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    if( file == INVALID_HANDLE_VALUE ) {

        return GetLastError();
    }
    wcscpy( unpacked, path );

    if( !WriteFile( file, data, len, &done, NULL ) || (done != len) ) {

        err = ERROR_WRITE_FAULT;
    }
    CloseHandle( file );
    return err;
}


static int load_driver( void ) {

    wchar_t path[ MAX_PATH + 16 ];
    SC_HANDLE scm;
    DWORD err = find_driver( path );

    if( err ) {

        explain( err );
        driver_close();
        return 1;
    }

    scm = OpenSCManager( NULL, NULL, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE );
    if( scm ) {

        service = CreateServiceW( scm, L""DFDDW_NAME, L"Denir Firmware Debug Driver", SERVICE_ALL_ACCESS
                                , SERVICE_KERNEL_DRIVER, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL
                                , path, NULL, NULL, NULL, NULL, NULL );
        if( !service && (GetLastError() == ERROR_SERVICE_EXISTS) ) {

            // Left over from a run that did not end properly
            service = OpenServiceW( scm, L""DFDDW_NAME, SERVICE_ALL_ACCESS );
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

    struct dfddw_req_t req = { .space = DFDDW_VERSION_CHECK, .size = 1, .width = 1 };
    DWORD len;

    if( enable_privilege( "SeLoadDriverPrivilege" ) ) {

        fprintf( stderr, "Cannot access the hardware: must be run as administrator\n" );
        return 1;
    }

    dfdd = open_device();
    if( dfdd == INVALID_HANDLE_VALUE ) {

        if( load_driver() ) {

            return 1;
        }

        dfdd = open_device();
        if( dfdd == INVALID_HANDLE_VALUE ) {

            fprintf( stderr, "Cannot open the driver: error %lu\n", (unsigned long)GetLastError() );
            driver_close();
            return 1;
        }
    }

    if( !DeviceIoControl( dfdd, DFDDW_IOCTL, &req, sizeof( req ), &req, sizeof( req ), &len, NULL )
        || (req.addr != DFDDW_VERSION) ) {

        fprintf( stderr, "The loaded dfdd driver is from another version. Remove it with \"sc stop dfdd\".\n" );
        driver_close();
        return 1;
    }

    return 0;
}


/*
 * Hardware, through the driver. done returns how many bytes were accessed.
 */
static int transfer( int space, int write, uint64_t addr, uint8_t *data, unsigned int size, int width, unsigned int *done ) {

    struct dfddw_req_t req = { .space = space, .write = write, .addr = addr, .size = size, .width = width };
    DWORD len;

    memset( req.data, 0xff, sizeof( req.data ) );
    if( write ) {

        memcpy( req.data, data, size );
    }

    if( !DeviceIoControl( dfdd, DFDDW_IOCTL, &req, sizeof( req ), &req, sizeof( req ), &len, NULL ) ) {

        error = "The driver refused a request";
        return 1;
    }

    if( !write ) {

        memcpy( data, req.data, size );
    }
    *done = req.size;
    return 0;
}


static int transfer_value( int space, uint64_t addr, uint32_t value, int size, unsigned int *done ) {

    uint8_t data[ 4 ];

    hal_put( data, value, size );
    return transfer( space, 1, addr, data, size, size, done );
}


uint32_t phys_read( uint64_t addr, int size ) {

    uint8_t data[ 4 ];
    unsigned int done;

    transfer( DFDDW_MEM, 0, addr, data, size, size, &done );
    return hal_get( data, size );
}


void phys_write( uint64_t addr, uint32_t value, int size ) {

    unsigned int done;

    transfer_value( DFDDW_MEM, addr, value, size, &done );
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

    return HAL_CAP_MEM64 | HAL_CAP_MSR | HAL_CAP_VARS | (x86_has_ecam() ? HAL_CAP_PCIEXT : 0);
}


static int pci_transfer( int write, int bus, int dev, int fun, int reg, uint8_t *data, unsigned int size, int width, unsigned int *done ) {

    uint64_t addr = ((uint32_t)bus << 20) | (dev << 15) | (fun << 12) | reg;

    if( reg > 0xff ) {

        addr = x86_ecam_addr( bus, dev, fun, reg );
        if( !addr ) {

            memset( data, 0xff, size );
            *done = 0;
            return 0;
        }
        return transfer( DFDDW_MEM, write, addr, data, size, width, done );
    }

    return transfer( DFDDW_PCI, write, addr, data, size, width, done );
}


int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint8_t data[ 2 ];
    unsigned int done;

    if( pci_transfer( 0, bus, dev, fun, reg, data, 2, 2, &done ) ) {

        return 1;
    }

    // Nothing for a bus, two bytes of all ones for a device that does not exist
    *value = (done == 2) ? data[ 0 ] | (data[ 1 ] << 8) : 0xffff;
    return 0;
}


int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    uint8_t data[ 4 ];
    unsigned int done;

    hal_put( data, value, size );
    if( pci_transfer( 1, bus, dev, fun, reg, data, size, size, &done ) ) {

        return 1;
    }

    if( !done ) {

        set_notice( "Not written: Windows does not reach this register" );
    }
    return 0;
}


int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    unsigned int done;

    if( pci_transfer( 0, bus, dev, fun, page * HAL_PAGE_SIZE, buf, HAL_PAGE_SIZE, 4, &done ) ) {

        return 1;
    }

    if( done < HAL_PAGE_SIZE ) {

        set_notice( "Not readable: Windows does not reach these registers" );
    }
    return 0;
}


int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    unsigned int done;

    if( transfer_value( DFDDW_MEM, addr, value, size, &done ) ) {

        return 1;
    }

    if( !done ) {

        set_notice( "Not written: Windows does not map this address" );
    }
    return 0;
}


int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    unsigned int done;

    if( transfer( DFDDW_MEM, 0, addr, buf, HAL_PAGE_SIZE, size, &done ) ) {

        return 1;
    }

    if( done < HAL_PAGE_SIZE ) {

        set_notice( "Not readable: Windows does not map this address" );
    }
    return 0;
}


int hal_io_write( uint16_t port, uint32_t value, int size ) {

    unsigned int done;

    return transfer_value( DFDDW_IO, port, value, size, &done );
}


int hal_io_read( uint16_t port, uint32_t *value, int size ) {

    unsigned int done;
    uint8_t buf[ 4 ] = { 0xff, 0xff, 0xff, 0xff };
    int failed = transfer( DFDDW_IO, 0, port, buf, size, size, &done );

    *value = hal_get( buf, size );
    return failed;
}


int hal_io_read_page( uint16_t port, uint8_t *buf, int size ) {

    unsigned int done;

    return transfer( DFDDW_IO, 0, port, buf, HAL_PAGE_SIZE, size, &done );
}


int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    unsigned int done;

    return transfer( DFDDW_CMOS, 1, idx, &value, 1, 1, &done );
}


int hal_cmos_read_page( uint8_t *buf ) {

    unsigned int done;

    return transfer( DFDDW_CMOS, 0, 0, buf, HAL_PAGE_SIZE, 1, &done );
}


/*
 * MSRs. The upper half of the address is the CPU.
 */
int hal_cpu_count( void ) {

    SYSTEM_INFO info;

    GetSystemInfo( &info );
    return info.dwNumberOfProcessors;
}


static int msr( int write, int cpu, uint32_t idx, uint64_t *value ) {

    unsigned int done = 0;

    return transfer( DFDDW_MSR, write, ((uint64_t)cpu << 32) | idx, (uint8_t *)value, 8, 1, &done ) || (done != 8);
}


int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    return msr( 0, cpu, idx, value );
}


int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    return msr( 1, cpu, idx, &value );
}


/*
 * UEFI variables. Windows only lists them through its native interface.
 */
typedef struct {

    ULONG   next;               /* offset of the next entry, 0 for the last */
    GUID    guid;
    WCHAR   name[ 1 ];

} VarEntry;

typedef LONG (NTAPI *Enumerate_t)( ULONG, PVOID, PULONG );
typedef DWORD (WINAPI *GetVariableEx_t)( LPCWSTR, LPCWSTR, PVOID, DWORD, PDWORD );


int hal_var_next( HalVar *v, int first ) {

    static char *all;
    static VarEntry *entry;
    Enumerate_t enumerate;
    ULONG size = 0;
    int i;

    if( first ) {

        free( all );
        all = NULL;
        entry = NULL;
        enable_privilege( "SeSystemEnvironmentPrivilege" );

        // 1: only names
        enumerate = (Enumerate_t)(void *)GetProcAddress( GetModuleHandleA( "ntdll.dll" )
                                                       , "NtEnumerateSystemEnvironmentValuesEx" );
        if( enumerate ) {

            enumerate( 1, NULL, &size );
        }
        if( !size || !(all = malloc( size )) || (enumerate( 1, all, &size ) < 0) ) {

            return 1;
        }
        entry = (VarEntry *)all;
    }

    if( !entry ) {

        return 1;
    }

    memcpy( v->guid, &entry->guid, 16 );
    for( i = 0 ; entry->name[ i ] && (i < (HAL_VAR_NAME - 1)) ; i++ ) {

        v->name[ i ] = entry->name[ i ];
    }
    v->name[ i ] = 0;

    entry = entry->next ? (VarEntry *)((char *)entry + entry->next) : NULL;
    return 0;
}


long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max ) {

    HMODULE dll = GetModuleHandleA( "kernel32.dll" );
    GetVariableEx_t get = (GetVariableEx_t)(void *)GetProcAddress( dll, "GetFirmwareEnvironmentVariableExW" );
    GUID guid;
    wchar_t text[ 48 ];
    DWORD len, flags = 0;

    memcpy( &guid, v->guid, 16 );
    _snwprintf( text, 48, L"{%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}"
              , (unsigned long)guid.Data1, guid.Data2, guid.Data3, guid.Data4[ 0 ], guid.Data4[ 1 ], guid.Data4[ 2 ]
              , guid.Data4[ 3 ], guid.Data4[ 4 ], guid.Data4[ 5 ], guid.Data4[ 6 ], guid.Data4[ 7 ] );

    // Windows 7 does not tell the attributes
    len = get ? get( (LPCWSTR)v->name, text, buf, max, &flags )
              : GetFirmwareEnvironmentVariableW( (LPCWSTR)v->name, text, buf, max );
    *attr = flags;
    return len ? (long)len : -1;
}


/* Windows gives the contents of the tables, but not where they are */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    (void)rsdp;
    (void)smbios;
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
            case VK_BACK:       return HKEY_BACKSPACE;
            case VK_ESCAPE:     return HKEY_ESC;
            case VK_F7:         return HKEY_F7;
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
    DWORD res_len;
    FILE *f = fopen( path, "rb" );

    if( !f ) {

        // Only pci.ids is ever asked for
        text = (char *)packed_file( RES_PCIIDS, &res_len );
        *len = res_len;
        return text;
    }

    if( !fseek( f, 0, SEEK_END ) && ((size = ftell( f )) > 0)
        && !fseek( f, 0, SEEK_SET ) && (text = malloc( size )) ) {

        *len = fread( text, 1, size, f );
    }

    fclose( f );
    return text;
}

/* In the current directory */
int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len ) {

    FILE *f = fopen( path, off ? "ab" : "wb" );
    int failed;

    if( !f ) {

        return 1;
    }

    failed = fwrite( buf, 1, len, f ) != len;
    return fclose( f ) || failed;
}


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
    int i, failed, maxbus = DFDK_MAX_PCIBUS - 1;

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
            if( (maxbus >= 0) && (maxbus < DFDK_MAX_PCIBUS) ) {

                continue;
            }
        }

        if( !strcmp( argv[ i ], "-p" ) && ((i + 1) < argc) ) {

            return pack( argv[ i + 1 ] );
        }

        printf( DFDK_VERTEXT"\n"DFDK_COPYRIGHT );
        printf( "Usage: "DFDK_PROGNAME" [-h] [-n pci.ids] [-b 255] [-p single.exe]\n"
                "\t-p\tMake a copy of this program with dfdd.sys and pci.ids inside\n" );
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

    failed = dfdk_run( pciname, maxbus );

    con_close();
    driver_close();

    if( failed ) {

        fprintf( stderr, "Cannot execute command: %s\n", hal_error() );
        return 1;
    }

    printf( DFDK_VERTEXT"\n"DFDK_COPYRIGHT );
    return 0;
}
