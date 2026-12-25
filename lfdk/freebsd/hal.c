/*
 * LFDK - Linux Firmware Debug Kit
 * File: freebsd/hal.c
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
 * FreeBSD: no driver of our own is needed.
 *   /dev/pci   PCI and PCIe configuration space
 *   /dev/io    opening it gives this process I/O privilege
 *   /dev/mem   physical memory, mapped one page at a time
 * All three need root and kern.securelevel <= 0.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/pciio.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../hal.h"
#include "../posix/posix.h"
#include "../x86/x86.h"


const char *platform_device = NULL;
const char *const platform_pciids[] = {

    "/usr/local/share/pciids/pci.ids",      /* pciids package  */
    "/usr/share/misc/pci_vendors",          /* base system     */
    NULL
};

static int pci_fd = -1, io_fd = -1, mem_fd = -1;
static volatile uint8_t *page;              /* the mapped page */
static uint64_t page_addr;
static size_t page_size;


static int open_device( const char *path ) {

    int fd = open( path, O_RDWR );

    if( fd < 0 ) {

        fprintf( stderr, "Cannot open %s: %s\n", path, strerror( errno ) );
    }

    return fd;
}


int platform_open( const char *device ) {

    (void)device;
    page_size = getpagesize();

    if( ((pci_fd = open_device( "/dev/pci" )) < 0)
        || ((io_fd = open_device( "/dev/io" )) < 0)
        || ((mem_fd = open_device( "/dev/mem" )) < 0) ) {

        platform_close();
        return 1;
    }

    return 0;
}


void platform_close( void ) {

    if( page ) {

        munmap( (void *)page, page_size );
        page = NULL;
    }
    if( pci_fd >= 0 )   close( pci_fd );
    if( io_fd >= 0 )    close( io_fd );
    if( mem_fd >= 0 )   close( mem_fd );
}


unsigned int hal_caps( void ) {

    return HAL_CAP_PCIEXT | HAL_CAP_MEM64;
}


/*
 * PCI. ENODEV means there is no such device, which reads as all ones.
 */
static int pci_access( unsigned long cmd, int bus, int dev, int fun, int reg, int width, uint32_t *value ) {

    struct pci_io io;

    memset( &io, 0, sizeof( io ) );
    io.pi_sel.pc_bus = bus;
    io.pi_sel.pc_dev = dev;
    io.pi_sel.pc_func = fun;
    io.pi_reg = reg;
    io.pi_width = width;
    io.pi_data = *value;

    if( ioctl( pci_fd, cmd, &io ) ) {

        *value = 0xffffffff;
        return (errno == ENODEV) ? 0 : posix_fail();
    }

    *value = io.pi_data;
    return 0;
}


int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint32_t data = 0;
    int failed = pci_access( PCIOCREAD, bus, dev, fun, reg, 2, &data );

    *value = data;
    return failed;
}


int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    uint32_t data = value;

    return pci_access( PCIOCWRITE, bus, dev, fun, reg, size, &data );
}


int hal_pci_read_page( int bus, int dev, int fun, int num, uint8_t *buf ) {

    uint32_t data;
    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += 4 ) {

        data = 0;
        if( pci_access( PCIOCREAD, bus, dev, fun, num * HAL_PAGE_SIZE + i, 4, &data ) ) {

            return 1;
        }

        hal_put( buf + i, data, 4 );
    }

    return 0;
}


/*
 * Physical memory
 */
static volatile uint8_t *map( uint64_t addr ) {

    uint64_t base = addr & ~(uint64_t)(page_size - 1);
    void *p;

    if( !page || (base != page_addr) ) {

        if( page ) {

            munmap( (void *)page, page_size );
            page = NULL;
        }

        // Fails above the highest physical address of the CPU
        p = mmap( NULL, page_size, PROT_READ | PROT_WRITE, MAP_SHARED, mem_fd, (off_t)base );
        if( p == MAP_FAILED ) {

            return NULL;
        }

        page = p;
        page_addr = base;
    }

    return page + (addr - base);
}


int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    volatile uint8_t *p = map( addr );

    if( p ) {

        x86_poke( p, value, size );
    }

    return 0;
}


int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    volatile uint8_t *p;
    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        p = map( addr + i );
        hal_put( buf + i, p ? x86_peek( p, size ) : 0xffffffff, size );
    }

    return 0;
}
