/*
 * DFDK - Denir Firmware Debug Kit
 * File: linux/hal.c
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
 * Linux: through the dfdd driver if it is loaded, else through what the
 * kernel offers to root (direct.c). Ports are accessed directly if the kernel
 * grants it, which it does not in lockdown mode (Secure Boot).
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/io.h>
#include <sys/ioctl.h>
#include <sys/uio.h>
#include <unistd.h>

#include "../../dfdd/dfdd.h"
#include "../hal.h"
#include "../posix/posix.h"
#include "../x86/x86.h"
#include "direct.h"


#define CMOS_ADDR_PORT      0x70
#define CMOS_DATA_PORT      0x71


const char *platform_device = DFDD_DEFAULT_PATH;
const char *const platform_pciids[] = { "/usr/share/misc/pci.ids", NULL };

static int dfdd = -1;       /* -1: not used */
static int ports;           /* this process may access I/O ports */


int platform_open( const char *device ) {

    if( strcmp( device, "none" ) ) {

        dfdd = open( device, O_RDWR );

        // The driver is optional, unless asked for with -d
        if( (dfdd < 0) && ((device != platform_device) || ((errno != ENOENT) && (errno != ENXIO))) ) {

            fprintf( stderr, "Cannot open device %s: %s\n", device, strerror( errno ) );
            return 1;
        }
    }

    ports = !iopl( 3 );
    if( dfdd < 0 ) {

        if( !ports && geteuid() ) {

            fprintf( stderr, "Cannot access the hardware: must be run as root\n" );
            return 1;
        }
        direct_open();
    }

    return 0;
}


void platform_close( void ) {

    if( dfdd >= 0 ) {

        close( dfdd );
    }
    else {

        direct_close();
    }
}


/*
 * PCI and memory
 */
static int command( unsigned long cmd, void *data ) {

    if( ioctl( dfdd, cmd, data ) ) {

        return posix_fail();
    }

    return 0;
}


/* The commands for 1, 2 and 4 bytes follow each other */
static unsigned long sized( unsigned long cmd, int size ) {

    return cmd + (size >> 1);
}


unsigned int hal_caps( void ) {

    return HAL_CAP_PCIEXT | HAL_CAP_MEM64 | HAL_CAP_MSR | HAL_CAP_VARS;
}


int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    struct dfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = reg };

    if( dfdd < 0 ) {

        return direct_pci_read16( bus, dev, fun, reg, value );
    }

    if( command( DFDD_PCIE_READ_WORD, &d ) ) {

        return 1;
    }

    *value = d.buf;
    return 0;
}


int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    struct dfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = reg, .buf = value };

    if( dfdd < 0 ) {

        return direct_pci_write( bus, dev, fun, reg, value, size );
    }

    return command( sized( DFDD_PCIE_WRITE_BYTE, size ), &d );
}


int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    struct dfdd_pcie_t d = { .bus = bus, .dev = dev, .fun = fun, .reg = page * HAL_PAGE_SIZE };

    if( dfdd < 0 ) {

        return direct_pci_read_page( bus, dev, fun, page, buf );
    }

    if( command( DFDD_PCIE_READ_256BYTE, &d ) ) {

        return 1;
    }

    memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
    return 0;
}


int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    struct dfdd_mem_t d = { .addr = addr, .buf = value };

    if( dfdd < 0 ) {

        return direct_mem_write( addr, value, size );
    }

    // An address that cannot be mapped reads as FF
    if( command( sized( DFDD_MEM_WRITE_BYTE, size ), &d ) ) {

        switch( errno ) {

            case EACCES:
                posix_notice( "Not written: the kernel keeps this page read only" );
                return 0;

            case EFAULT:
            case EINVAL:
            case ENOMEM:
                posix_notice( "Not written: this address cannot be mapped" );
                return 0;
        }
        return 1;
    }

    return 0;
}


int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    struct dfdd_mem_t d = { .addr = addr, .buf = size };

    if( dfdd < 0 ) {

        return direct_mem_read_page( addr, buf, size );
    }

    if( command( DFDD_MEM_READ_256BYTE, &d ) ) {

        return 1;
    }

    memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
    return 0;
}


/*
 * I/O ports and CMOS
 */
int hal_io_write( uint16_t port, uint32_t value, int size ) {

    struct dfdd_io_t d = { .addr = port, .buf = value };

    if( dfdd >= 0 ) {

        return command( sized( DFDD_IO_WRITE_BYTE, size ), &d );
    }

    if( ports ) {

        x86_out( value, port, size );
    }
    else {

        posix_notice( "Not written: "POSIX_DENIED );
    }
    return 0;
}


int hal_io_read( uint16_t port, uint32_t *value, int size ) {

    struct dfdd_io_t d = { .addr = port, .buf = 0xffffffffu >> (32 - size * 8) };
    int failed = 0;

    if( ports ) {

        *value = x86_in( port, size );
        return 0;
    }

    if( dfdd >= 0 ) {

        failed = command( sized( DFDD_IO_READ_BYTE, size ), &d );
    }
    else {

        posix_notice( "Not readable: "POSIX_DENIED );
    }
    *value = d.buf;
    return failed;
}


int hal_io_read_page( uint16_t port, uint8_t *buf, int size ) {

    struct dfdd_io_t d = { .addr = port, .buf = size };
    int i;

    if( dfdd >= 0 ) {

        if( command( DFDD_IO_READ_256BYTE, &d ) ) {

            return 1;
        }

        memcpy( buf, d.mass_buf, HAL_PAGE_SIZE );
        return 0;
    }

    if( !ports ) {

        posix_notice( "Not readable: "POSIX_DENIED );
    }

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        hal_put( buf + i, ports ? x86_in( port + i, size ) : 0xffffffff, size );
    }
    return 0;
}


static uint8_t cmos_read8( uint8_t idx ) {

    struct dfdd_io_t d = { .addr = CMOS_DATA_PORT, .buf = 0xff };

    if( ports ) {

        x86_outb( idx, CMOS_ADDR_PORT );
        return x86_inb( CMOS_DATA_PORT );
    }

    hal_io_write( CMOS_ADDR_PORT, idx, 1 );
    command( DFDD_IO_READ_BYTE, &d );
    return d.buf;
}


int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    if( !ports && (dfdd < 0) ) {

        posix_notice( "Not written: "POSIX_DENIED );
        return 0;
    }

    if( ports ) {

        x86_outb( idx, CMOS_ADDR_PORT );
        x86_outb( value, CMOS_DATA_PORT );
        return 0;
    }

    return hal_io_write( CMOS_ADDR_PORT, idx, 1 ) || hal_io_write( CMOS_DATA_PORT, value, 1 );
}


int hal_cmos_read_page( uint8_t *buf ) {

    int i;

    if( !ports && (dfdd < 0) ) {

        posix_notice( "Not readable: "POSIX_DENIED );
        memset( buf, 0xff, HAL_PAGE_SIZE );
        return 0;
    }

    // The timer interrupt may use the index register too
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = cmos_read8( i );
    }

    // Bit 7 of the index masks NMI, do not leave it set
    cmos_read8( 0x0d );
    return 0;
}


/*
 * MSRs
 */
int hal_cpu_count( void ) {

    return sysconf( _SC_NPROCESSORS_CONF );
}


static int msr( int write, int cpu, uint32_t idx, uint64_t *value ) {

    struct dfdd_msr_t d = { .cpu = cpu, .idx = idx, .value = *value };

    if( dfdd >= 0 ) {

        if( !ioctl( dfdd, write ? DFDD_MSR_WRITE : DFDD_MSR_READ, &d ) ) {

            *value = d.value;
            return 0;
        }
        if( errno != EINVAL ) {

            return 1;
        }
        // An older driver, which has no MSRs
    }

    return direct_msr( write, cpu, idx, value );
}


int hal_msr_read( int cpu, uint32_t idx, uint64_t *value ) {

    *value = 0;
    return msr( 0, cpu, idx, value );
}


int hal_msr_write( int cpu, uint32_t idx, uint64_t value ) {

    return msr( 1, cpu, idx, &value );
}


/* Only on UEFI systems, one NAME=address in each line */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    char line[ 80 ];
    FILE *f = fopen( "/sys/firmware/efi/systab", "r" );

    if( !f ) {

        return;
    }

    while( fgets( line, sizeof( line ), f ) ) {

        if( !strncmp( line, "ACPI20=", 7 ) || (!*rsdp && !strncmp( line, "ACPI=", 5 )) ) {

            *rsdp = strtoull( strchr( line, '=' ) + 1, NULL, 0 );
        }
        if( !strncmp( line, "SMBIOS3=", 8 ) || (!*smbios && !strncmp( line, "SMBIOS=", 7 )) ) {

            *smbios = strtoull( strchr( line, '=' ) + 1, NULL, 0 );
        }
    }

    fclose( f );
}


/*
 * UEFI variables, one file each: name-guid. It starts with the attributes.
 */
#define EFIVARS     "/sys/firmware/efi/efivars"

static const uint8_t guid_order[ 16 ] = { 3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15 };


int hal_var_next( HalVar *v, int first ) {

    static DIR *dir;
    struct dirent *entry;
    const char *text;
    unsigned int byte;
    int i, len;

    if( first ) {

        if( dir ) {

            closedir( dir );
        }
        dir = opendir( EFIVARS );
    }

    while( dir && (entry = readdir( dir )) ) {

        // 36 characters of GUID and a hyphen
        len = strlen( entry->d_name ) - 37;
        if( (len <= 0) || (len >= HAL_VAR_NAME) || (entry->d_name[ len ] != '-') ) {

            continue;
        }

        for( i = 0 ; i < len ; i++ ) {

            v->name[ i ] = (unsigned char)entry->d_name[ i ];
        }
        v->name[ i ] = 0;

        text = entry->d_name + len + 1;
        for( i = 0 ; i < 16 ; i++ ) {

            text += (*text == '-');
            if( sscanf( text, "%2x", &byte ) != 1 ) {

                break;
            }
            v->guid[ guid_order[ i ] ] = byte;
            text += 2;
        }
        if( i == 16 ) {

            return 0;
        }
    }

    if( dir ) {

        closedir( dir );
        dir = NULL;
    }
    return 1;
}


long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max ) {

    char path[ sizeof( EFIVARS ) + HAL_VAR_NAME + 40 ];
    struct iovec parts[ 2 ] = { { attr, 4 }, { buf, max } };
    char *p = path + sprintf( path, "%s/", EFIVARS );
    ssize_t len;
    int i, fd;

    *attr = 0;
    for( i = 0 ; v->name[ i ] ; i++ ) {

        *p++ = v->name[ i ];
    }
    for( i = 0 ; i < 16 ; i++ ) {

        p += sprintf( p, ((i == 0) || (i == 4) || (i == 6) || (i == 8) || (i == 10)) ? "-%02x" : "%02x"
                    , v->guid[ guid_order[ i ] ] );
    }

    fd = open( path, O_RDONLY );
    if( fd < 0 ) {

        return -1;
    }

    // One call, as the file does not support reading at an offset everywhere
    len = readv( fd, parts, 2 );
    close( fd );
    return (len >= 4) ? len - 4 : -1;
}
