/*
 * DFDK - Denir Firmware Debug Kit
 * File: uefi/main.c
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
/* UEFI x64 application, built with MinGW-w64 and the gnu-efi headers */
#include <efi.h>

#include "../hal.h"
#include "../dfdk.h"
#include "../x86/x86.h"


#define CLOCK_FRAMES    100         /* GetTime() is slow on some firmware */


static EFI_HANDLE image;
static EFI_SYSTEM_TABLE *st;


/* GCC generates calls to these */
void *memset( void *to, int value, size_t len ) {

    volatile unsigned char *p = to;

    while( len-- ) *p++ = value;
    return to;
}

void *memcpy( void *to, const void *from, size_t len ) {

    volatile unsigned char *p = to;
    const unsigned char *q = from;

    while( len-- ) *p++ = *q++;
    return to;
}


/*
 * Physical memory. UEFI maps it one to one, but not necessarily all of it,
 * and an access to a missing page would hang the machine. So look the page
 * up first. Returns 0: not mapped, 1: read only, 2: writable.
 */
static int lookup( uint64_t addr ) {

    static uint64_t last_page = 1;
    static int last_result;
    uint64_t cr0, cr3, cr4, entry, *table;
    int level, shift, writable = 1;

    if( (addr & ~0xfffull) == last_page ) {

        return last_result;
    }

    __asm__ __volatile__( "mov %%cr0, %0" : "=r"( cr0 ) );
    __asm__ __volatile__( "mov %%cr3, %0" : "=r"( cr3 ) );
    __asm__ __volatile__( "mov %%cr4, %0" : "=r"( cr4 ) );

    level = (cr4 & (1 << 12)) ? 5 : 4;
    last_page = addr & ~0xfffull;
    last_result = 0;

    // Only the lower half is an identity mapping
    if( addr >> (level * 9 + 11) ) {

        return 0;
    }

    table = (uint64_t *)(cr3 & 0x000ffffffffff000ull);
    for( ; level > 0 ; level-- ) {

        shift = level * 9 + 3;
        entry = table[ (addr >> shift) & 0x1ff ];

        if( !(entry & 0x01) ) {

            return 0;
        }
        if( !(entry & 0x02) ) {

            writable = 0;
        }
        if( (entry & 0x80) && (level < 4) ) {

            break;
        }
        table = (uint64_t *)(entry & 0x000ffffffffff000ull);
    }

    // Without write protection the CPU ignores read only pages
    last_result = (writable || !(cr0 & (1 << 16))) ? 2 : 1;
    return last_result;
}


uint32_t phys_read( uint64_t addr, int size ) {

    return lookup( addr ) ? x86_peek( (void *)addr, size ) : 0xffffffff;
}


void phys_write( uint64_t addr, uint32_t value, int size ) {

    if( lookup( addr ) == 2 ) {

        x86_poke( (void *)addr, value, size );
    }
}


unsigned int hal_caps( void ) {

    return HAL_CAP_MEM64 | HAL_CAP_MSR | HAL_CAP_VARS | (x86_has_ecam() ? HAL_CAP_PCIEXT : 0);
}


/*
 * Screen and keyboard
 */
void con_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    CHAR16 wide[ TUI_COLS + 1 ];
    int i;

    // The unused last line would scroll the screen
    if( row == (TUI_ROWS - 1) ) {

        return;
    }

    for( i = 0 ; i < len ; i++ ) {

        wide[ i ] = text[ i ];
    }
    wide[ i ] = 0;

    st->ConOut->SetAttribute( st->ConOut, attr );
    st->ConOut->SetCursorPosition( st->ConOut, col, row );
    st->ConOut->OutputString( st->ConOut, wide );
}


void con_present( void ) {

}


int con_getkey( void ) {

    EFI_INPUT_KEY key;

    if( EFI_ERROR( st->ConIn->ReadKeyStroke( st->ConIn, &key ) ) ) {

        return HKEY_NONE;
    }

    switch( key.ScanCode ) {

        case 0x01:  return HKEY_UP;
        case 0x02:  return HKEY_DOWN;
        case 0x03:  return HKEY_RIGHT;
        case 0x04:  return HKEY_LEFT;
        case 0x09:  return HKEY_PGUP;
        case 0x0a:  return HKEY_PGDN;
        case 0x11:  return HKEY_F7;
        case 0x17:  return HKEY_ESC;
    }

    if( key.UnicodeChar == '\r' ) {

        return HKEY_ENTER;
    }

    return (key.UnicodeChar < 0x80) ? key.UnicodeChar : HKEY_NONE;
}


/*
 * System
 */
void sys_time( int *hour, int *min, int *sec ) {

    static EFI_TIME now;
    static int frame = 0;

    if( !(frame++ % CLOCK_FRAMES) ) {

        st->RuntimeServices->GetTime( &now, NULL );
    }

    *hour = now.Hour;
    *min = now.Minute;
    *sec = now.Second;
}


void sys_idle( void ) {

    st->BootServices->Stall( 1000 );
}


/* path is relative to the root of the volume the program was started from */
static EFI_FILE_HANDLE open_file( const char *path, UINT64 mode ) {

    static EFI_GUID image_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    static EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_LOADED_IMAGE *loaded;
    EFI_FILE_IO_INTERFACE *fs;
    EFI_FILE_HANDLE root, file;
    CHAR16 name[ 64 ];
    int i;

    for( i = 0 ; path[ i ] && (i < 63) ; i++ ) {

        name[ i ] = path[ i ];
    }
    name[ i ] = 0;

    if( EFI_ERROR( bs->HandleProtocol( image, &image_guid, (void **)&loaded ) )
        || EFI_ERROR( bs->HandleProtocol( loaded->DeviceHandle, &fs_guid, (void **)&fs ) )
        || EFI_ERROR( fs->OpenVolume( fs, &root ) ) ) {

        return NULL;
    }

    if( EFI_ERROR( root->Open( root, &file, name, mode, 0 ) ) ) {

        file = NULL;
    }

    root->Close( root );
    return file;
}


char *sys_load_file( const char *path, size_t *len ) {

    static EFI_GUID info_guid = EFI_FILE_INFO_ID;
    static union { EFI_FILE_INFO info; char space[ 1024 ]; } u;
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_FILE_HANDLE file = open_file( path, EFI_FILE_MODE_READ );
    UINTN size = sizeof( u );
    void *text = NULL;

    if( !file ) {

        return NULL;
    }

    if( !EFI_ERROR( file->GetInfo( file, &info_guid, &size, &u ) ) ) {

        size = u.info.FileSize;
        if( !EFI_ERROR( bs->AllocatePool( EfiLoaderData, size, &text ) ) ) {

            if( EFI_ERROR( file->Read( file, &size, text ) ) ) {

                bs->FreePool( text );
                text = NULL;
            }
            *len = size;
        }
    }

    file->Close( file );
    return text;
}


int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len ) {

    EFI_FILE_HANDLE file;
    UINTN size = len;
    int failed;

    // Opening does not make an existing file shorter
    if( !off && (file = open_file( path, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE )) ) {

        file->Delete( file );
    }

    file = open_file( path, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE );
    if( !file ) {

        return 1;
    }

    failed = EFI_ERROR( file->SetPosition( file, off ) )
             || EFI_ERROR( file->Write( file, &size, (void *)buf ) ) || (size != len);
    return EFI_ERROR( file->Close( file ) ) || failed;
}


long sys_read_file( const char *path, uint32_t off, void *buf, size_t len ) {

    EFI_FILE_HANDLE file = open_file( path, EFI_FILE_MODE_READ );
    UINTN size = len;

    if( !file ) {

        return -1;
    }

    // Beyond the end is an error on some firmware
    if( EFI_ERROR( file->SetPosition( file, off ) ) || EFI_ERROR( file->Read( file, &size, buf ) ) ) {

        size = 0;
    }

    file->Close( file );
    return size;
}


/* Address of a table that the firmware announces, or 0 */
static uint64_t find_table( const EFI_GUID *guid ) {

    const uint32_t *want = (const uint32_t *)guid, *have;
    UINTN i;

    for( i = 0 ; i < st->NumberOfTableEntries ; i++ ) {

        have = (const uint32_t *)&st->ConfigurationTable[ i ].VendorGuid;
        if( (have[ 0 ] == want[ 0 ]) && (have[ 1 ] == want[ 1 ])
            && (have[ 2 ] == want[ 2 ]) && (have[ 3 ] == want[ 3 ]) ) {

            return (uint64_t)st->ConfigurationTable[ i ].VendorTable;
        }
    }

    return 0;
}


void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    static const EFI_GUID acpi20 = { 0x8868e871, 0xe4f1, 0x11d3, { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } };
    static const EFI_GUID smbios2 = { 0xeb9d2d31, 0x2d88, 0x11d3, { 0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } };
    static const EFI_GUID smbios3 = { 0xf2fd1544, 0x9794, 0x4a2c, { 0x99, 0x2e, 0xe5, 0xbb, 0xcf, 0x20, 0xe3, 0x94 } };

    *rsdp = find_table( &acpi20 );
    *smbios = find_table( &smbios3 );
    if( !*smbios ) {

        *smbios = find_table( &smbios2 );
    }
}


/*
 * Variables
 */
int hal_var_next( HalVar *v, int first ) {

    EFI_GUID guid;
    UINTN size;
    int i;

    if( first ) {

        for( i = 0 ; i < HAL_VAR_NAME ; i++ ) {

            v->name[ i ] = 0;
        }
    }

    size = sizeof( v->name );
    memcpy( &guid, v->guid, sizeof( guid ) );
    if( EFI_ERROR( st->RuntimeServices->GetNextVariableName( &size, (CHAR16 *)v->name, &guid ) ) ) {

        return 1;
    }

    memcpy( v->guid, &guid, sizeof( guid ) );
    return 0;
}


long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max ) {

    EFI_GUID guid;
    UINTN size = max;

    *attr = 0;
    memcpy( &guid, v->guid, sizeof( guid ) );
    if( EFI_ERROR( st->RuntimeServices->GetVariable( (CHAR16 *)v->name, &guid, attr, &size, buf ) ) ) {

        return -1;
    }

    return size;
}


EFI_STATUS EFIAPI efi_main( EFI_HANDLE handle, EFI_SYSTEM_TABLE *table ) {

    uint64_t rsdp, smbios;
    INTN mode;

    image = handle;
    st = table;
    mode = st->ConOut->Mode->Mode;

    // Started as a boot option there is a 5 minute watchdog
    st->BootServices->SetWatchdogTimer( 0, 0, 0, NULL );

    hal_firmware( &rsdp, &smbios );
    if( rsdp ) {

        x86_find_ecam( rsdp );
    }

    // Mode 0 is always 80x25
    st->ConOut->SetMode( st->ConOut, 0 );
    st->ConOut->EnableCursor( st->ConOut, FALSE );

    dfdk_run( "\\pci.ids", DFDK_MAX_PCIBUS - 1 );

    st->ConOut->SetAttribute( st->ConOut, 0x07 );
    st->ConOut->SetMode( st->ConOut, mode );
    st->ConOut->EnableCursor( st->ConOut, TRUE );

    return EFI_SUCCESS;
}
