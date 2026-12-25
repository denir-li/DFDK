/*
 * DFDK - Denir Firmware Debug Kit
 * File: linux/direct.c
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
 * Linux without the dfdd driver:
 *   /sys/bus/pci/devices/.../config    PCI and PCIe configuration space
 *   /dev/mem                           MMIO, ROM, firmware tables
 *   /proc/kcore                        system RAM, read only
 *   /dev/cpu/.../msr                   MSRs, if the module msr is loaded
 *
 * CONFIG_STRICT_DEVMEM, which distributions enable, keeps /dev/mem away from
 * system RAM. The kernel lockdown mode (Secure Boot) disables /dev/mem and
 * writing to the PCI configuration space.
 */
#define _FILE_OFFSET_BITS 64

#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "../hal.h"
#include "../posix/posix.h"
#include "../x86/x86.h"
#include "direct.h"


/* Where the kernel text mapping starts. Only the direct mapping is of use. */
#define KERNEL_TEXT_MAP     0xffffffff80000000ull


/* System RAM in /proc/kcore */
typedef struct {

    uint64_t    addr;
    uint64_t    size;
    off_t       offset;

} RamRange;

static RamRange *ram;
static int ram_count;
static int mem_fd = -1, kcore_fd = -1;
static size_t page_size;


/*
 * The program headers give the physical address of each range, except on
 * old kernels, where it is always 0.
 */
static void find_ram( void ) {

    Elf64_Ehdr eh;
    Elf64_Phdr ph;
    int i;

    if( (pread( kcore_fd, &eh, sizeof( eh ), 0 ) != sizeof( eh ))
        || memcmp( eh.e_ident, ELFMAG, SELFMAG )
        || (eh.e_ident[ EI_CLASS ] != ELFCLASS64)
        || !(ram = calloc( eh.e_phnum, sizeof( *ram ) )) ) {

        return;
    }

    for( i = 0 ; i < eh.e_phnum ; i++ ) {

        if( pread( kcore_fd, &ph, sizeof( ph ), eh.e_phoff + i * sizeof( ph ) ) != sizeof( ph ) ) {

            return;
        }

        if( (ph.p_type == PT_LOAD) && ph.p_paddr && (ph.p_paddr != ~(Elf64_Addr)0)
            && (ph.p_vaddr < KERNEL_TEXT_MAP) ) {

            ram[ ram_count ].addr = ph.p_paddr;
            ram[ ram_count ].size = ph.p_filesz;
            ram[ ram_count ].offset = ph.p_offset;
            ram_count++;
        }
    }
}


void direct_open( void ) {

    page_size = getpagesize();

    // Either may be denied, which the affected screens then tell.
    // O_SYNC: uncached, as MMIO has to be.
    mem_fd = open( "/dev/mem", O_RDWR | O_SYNC );
    kcore_fd = open( "/proc/kcore", O_RDONLY );
    if( kcore_fd >= 0 ) {

        find_ram();
    }
}


void direct_close( void ) {

    if( mem_fd >= 0 )       close( mem_fd );
    if( kcore_fd >= 0 )     close( kcore_fd );
    free( ram );
}


/*
 * PCI. Devices the kernel does not know read as all ones.
 */
static int open_config( int bus, int dev, int fun, int flags ) {

    char path[ 64 ];

    snprintf( path, sizeof( path ), "/sys/bus/pci/devices/0000:%02x:%02x.%x/config", bus, dev, fun );
    return open( path, flags );
}


static void read_config( int bus, int dev, int fun, int reg, uint8_t *buf, int len ) {

    int fd = open_config( bus, dev, fun, O_RDONLY );

    memset( buf, 0xff, len );
    if( fd >= 0 ) {

        // Short for devices without the extended space
        if( pread( fd, buf, len, reg ) < 0 ) {

            memset( buf, 0xff, len );
        }
        close( fd );
    }
}


int direct_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint8_t buf[ 2 ];

    read_config( bus, dev, fun, reg, buf, 2 );
    *value = buf[ 0 ] | (buf[ 1 ] << 8);
    return 0;
}


int direct_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    int fd = open_config( bus, dev, fun, O_RDWR );

    // Little endian, and the kernel writes aligned values in one go
    if( (fd < 0) || (pwrite( fd, &value, size, reg ) != size) ) {

        posix_notice( (errno == EPERM) ? "Not written: "POSIX_DENIED : "Not written: no such register" );
    }

    if( fd >= 0 ) {

        close( fd );
    }
    return 0;
}


int direct_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    read_config( bus, dev, fun, page * HAL_PAGE_SIZE, buf, HAL_PAGE_SIZE );
    return 0;
}


/*
 * Physical memory. Mapped for each access: the kernel takes a mapping back
 * when a driver claims the range, and using it then would be a SIGBUS.
 */
static volatile uint8_t *map( uint64_t addr, int prot, void **base ) {

    if( mem_fd < 0 ) {

        errno = EPERM;
        return NULL;
    }

    if( (off_t)addr < 0 ) {

        errno = EINVAL;
        return NULL;
    }

    *base = mmap( NULL, page_size, prot, MAP_SHARED, mem_fd, (off_t)(addr & ~(uint64_t)(page_size - 1)) );
    if( *base == MAP_FAILED ) {

        return NULL;
    }

    return (volatile uint8_t *)*base + (addr & (page_size - 1));
}


static const RamRange *find_range( uint64_t addr ) {

    int i;

    for( i = 0 ; i < ram_count ; i++ ) {

        if( (addr >= ram[ i ].addr) && ((addr - ram[ i ].addr) < ram[ i ].size) ) {

            return &ram[ i ];
        }
    }

    return NULL;
}


int direct_mem_write( uint64_t addr, uint32_t value, int size ) {

    void *base;
    volatile uint8_t *p = map( addr, PROT_READ | PROT_WRITE, &base );

    if( p ) {

        x86_poke( p, value, size );
        munmap( base, page_size );
    }
    else if( (mem_fd >= 0) && find_range( addr ) ) {

        posix_notice( "Not written: system RAM needs the dfdd driver" );
    }
    else {

        posix_notice( (errno == EPERM) ? "Not written: "POSIX_DENIED : "Not written: address cannot be mapped" );
    }

    return 0;
}


/* A piece within one page */
static void read_piece( uint64_t addr, uint8_t *buf, int len, int size ) {

    const RamRange *r = find_range( addr );
    volatile uint8_t *p;
    void *base;
    int i;

    if( r && (pread( kcore_fd, buf, len, r->offset + (off_t)(addr - r->addr) ) == len) ) {

        return;
    }

    memset( buf, 0xff, len );

    p = map( addr, PROT_READ, &base );
    if( !p ) {

        posix_notice( (errno == EPERM) ? "Not readable: "POSIX_DENIED : "Not readable: address cannot be mapped" );
        return;
    }

    for( i = 0 ; i < len ; i += size ) {

        hal_put( buf + i, x86_peek( p + i, size ), size );
    }
    munmap( base, page_size );
}


int direct_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    int done, len;

    // At most two pieces, split at the page boundary
    for( done = 0 ; done < HAL_PAGE_SIZE ; done += len ) {

        len = page_size - ((addr + done) & (page_size - 1));
        if( len > (HAL_PAGE_SIZE - done) ) {

            len = HAL_PAGE_SIZE - done;
        }

        read_piece( addr + done, buf + done, len, size );
    }

    return 0;
}


/*
 * MSRs
 */
int direct_msr( int write, int cpu, uint32_t idx, uint64_t *value ) {

    char path[ 32 ];
    ssize_t len;
    int fd;

    snprintf( path, sizeof( path ), "/dev/cpu/%d/msr", cpu );
    fd = open( path, write ? O_WRONLY : O_RDONLY );
    if( fd < 0 ) {

        posix_notice( (errno == ENOENT) ? "MSRs need the kernel module msr (modprobe msr) or dfdd"
                                        : "Not accessible: "POSIX_DENIED );
        return 1;
    }

    len = write ? pwrite( fd, value, 8, idx ) : pread( fd, value, 8, idx );
    if( (len != 8) && (errno == EPERM) ) {

        posix_notice( "Not written: "POSIX_DENIED );
    }
    close( fd );
    return len != 8;
}
