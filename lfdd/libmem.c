/*
 * LFDD - Linux Firmware Debug Driver
 * File: libmem.c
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
#include <linux/module.h>
#include <linux/version.h>
#include <linux/mm.h>
#include <linux/io.h>
#include <linux/string.h>
#include <asm/io.h>
#include <asm/processor.h>

#include "lfdd.h"


/*
 * One mapped piece of physical memory, never crossing a page.
 *
 * System RAM is reached through the kernel's direct mapping. Everything else
 * (MMIO, ROM, ACPI, holes) needs a mapping of its own: being below
 * high_memory does not mean an address is mapped, as the PCI hole sits below
 * the end of RAM on machines with more than about 3GB.
 */
struct lfdd_map {

    void __iomem    *io;    /* ioremap()ed, or NULL             */
    void            *ram;   /* direct mapping / memremap()ed    */
    int             remapped;
};


static int lfdd_map( struct lfdd_map *m, unsigned long long addr, unsigned int len ) {

    memset( m, 0, sizeof( *m ) );

    if( addr >> boot_cpu_data.x86_phys_bits ) {

        return -EINVAL;
    }

    if( page_is_ram( addr >> PAGE_SHIFT ) ) {

#ifdef CONFIG_HIGHMEM
        if( addr + len > virt_to_phys( high_memory ) ) {

            return -EINVAL;
        }
#endif
        m->ram = phys_to_virt( addr );
        return 0;
    }

    m->io = ioremap( addr, len );
    if( m->io ) {

        return 0;
    }

#if LINUX_VERSION_CODE >= KERNEL_VERSION(4, 3, 0)
    // Firmware tables may already be mapped write-back by the kernel
    m->ram = memremap( addr, len, MEMREMAP_WB );
    m->remapped = 1;
#endif
    return m->ram ? 0 : -ENOMEM;
}


static void lfdd_unmap( struct lfdd_map *m ) {

    if( m->io ) {

        iounmap( m->io );
    }
#if LINUX_VERSION_CODE >= KERNEL_VERSION(4, 3, 0)
    else if( m->remapped ) {

        memunmap( m->ram );
    }
#endif
}


static int lfdd_cross_page( unsigned long long addr, int size ) {

    return ((addr & (PAGE_SIZE - 1)) + size) > PAGE_SIZE;
}


static unsigned int lfdd_map_read( struct lfdd_map *m, unsigned int off, int size ) {

    switch( size ) {

        case 1:     return m->io ? readb( m->io + off ) : *(volatile unsigned char *)(m->ram + off);
        case 2:     return m->io ? readw( m->io + off ) : *(volatile unsigned short *)(m->ram + off);
        default:    return m->io ? readl( m->io + off ) : *(volatile unsigned int *)(m->ram + off);
    }
}


unsigned int lfdd_mem_read( unsigned long long addr, int size ) {

    struct lfdd_map m;
    unsigned int value = 0xffffffff >> (32 - size * 8);

    if( lfdd_cross_page( addr, size ) || lfdd_map( &m, addr, size ) ) {

        return value;
    }

    value = lfdd_map_read( &m, 0, size );
    lfdd_unmap( &m );
    return value;
}


int lfdd_mem_write( unsigned int value, unsigned long long addr, int size ) {

    struct lfdd_map m;
    int ret;

    if( lfdd_cross_page( addr, size ) ) {

        return -EINVAL;
    }

    ret = lfdd_map( &m, addr, size );
    if( ret ) {

        return ret;
    }

    switch( size ) {

        case 1:
            if( m.io )  writeb( value, m.io );
            else        *(volatile unsigned char *)m.ram = value;
            break;
        case 2:
            if( m.io )  writew( value, m.io );
            else        *(volatile unsigned short *)m.ram = value;
            break;
        default:
            if( m.io )  writel( value, m.io );
            else        *(volatile unsigned int *)m.ram = value;
            break;
    }

    lfdd_unmap( &m );
    return 0;
}


void lfdd_mem_read_256byte( struct lfdd_mem_t *pmem, int size ) {

    struct lfdd_map m;
    unsigned int done, len, i, value;
    unsigned long long addr;

    memset( pmem->mass_buf, 0xff, LFDD_MASSBUF_SIZE );

    // At most two pieces, split at the page boundary
    for( done = 0 ; done < LFDD_MASSBUF_SIZE ; done += len ) {

        addr = pmem->addr + done;
        len = PAGE_SIZE - (addr & (PAGE_SIZE - 1));
        if( len > LFDD_MASSBUF_SIZE - done ) {

            len = LFDD_MASSBUF_SIZE - done;
        }

        if( lfdd_map( &m, addr, len ) ) {

            continue;
        }

        for( i = 0 ; i < len ; i += size ) {

            value = lfdd_map_read( &m, i, size );
            memcpy( pmem->mass_buf + done + i, &value, size );
        }

        lfdd_unmap( &m );
    }
}
