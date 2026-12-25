/*
 * LFDK - Linux Firmware Debug Kit
 * File: linux/hal.c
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
/* Linux: everything but CMOS goes through the lfdd driver */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/io.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "../../lfdd/lfdd.h"
#include "../hal.h"
#include "../posix/posix.h"


const char *platform_device = LFDD_DEFAULT_PATH;
const char *const platform_pciids[] = { "/usr/share/misc/pci.ids", NULL };

static int lfdd = -1;


int platform_open( const char *device ) {

    lfdd = open( device, O_RDWR );
    if( lfdd < 0 ) {

        fprintf( stderr, "Cannot open device %s: %s\n", device, strerror( errno ) );
        return 1;
    }

    // For the CMOS ports
    if( ioperm( 0x70, 2, 1 ) ) {

        fprintf( stderr, "Cannot access CMOS ports: %s\n", strerror( errno ) );
        close( lfdd );
        return 1;
    }

    return 0;
}


void platform_close( void ) {

    close( lfdd );
}


/*
 * Hardware, through the lfdd driver
 */
static int command( unsigned long cmd, void *data ) {

    if( ioctl( lfdd, cmd, data ) ) {

        return posix_fail();
    }

    return 0;
}


unsigned int hal_caps( void ) {

    return HAL_CAP_PCIEXT | HAL_CAP_MEM64;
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
