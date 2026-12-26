/*
 * DFDD - Denir Firmware Debug Driver
 * File: libmem.c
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
#include <linux/module.h>
#include <linux/version.h>
#include <linux/mm.h>
#include <linux/io.h>
#include <linux/string.h>
#include <asm/io.h>
#include <asm/processor.h>
#include <asm/pgtable.h>

#include "dfdd.h"


/*
 * One mapped piece of physical memory, never crossing a page.
 *
 * System RAM is reached through the kernel's direct mapping. Everything else
 * (MMIO, ROM, ACPI, holes) needs a mapping of its own: being below
 * high_memory does not mean an address is mapped, as the PCI hole sits below
 * the end of RAM on machines with more than about 3GB.
 */
struct dfdd_map {

    void __iomem    *io;    /* ioremap()ed, or NULL             */
    void            *ram;   /* direct mapping / memremap()ed    */
    int             remapped;
};


/*
 * RAM is not always mapped in the direct mapping, and the pages of the kernel's
 * code are read only there. Touching them anyway is an oops, which restarts
 * systems with panic_on_oops, such as RHEL and CentOS.
 */
static int dfdd_check_ram( void *ram, int write ) {

    unsigned int level;
    pte_t *pte = lookup_address( (unsigned long)ram, &level );

    if( !pte || !(pte_val( *pte ) & _PAGE_PRESENT) ) {

        return -EFAULT;
    }

    return (write && !(pte_val( *pte ) & _PAGE_RW)) ? -EACCES : 0;
}


static int dfdd_map( struct dfdd_map *m, unsigned long long addr, unsigned int len, int write ) {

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
        return dfdd_check_ram( m->ram, write );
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


static void dfdd_unmap( struct dfdd_map *m ) {

    if( m->io ) {

        iounmap( m->io );
    }
#if LINUX_VERSION_CODE >= KERNEL_VERSION(4, 3, 0)
    else if( m->remapped ) {

        memunmap( m->ram );
    }
#endif
}


static int dfdd_cross_page( unsigned long long addr, int size ) {

    return ((addr & (PAGE_SIZE - 1)) + size) > PAGE_SIZE;
}


static unsigned int dfdd_map_read( struct dfdd_map *m, unsigned int off, int size ) {

    switch( size ) {

        case 1:     return m->io ? readb( m->io + off ) : *(volatile unsigned char *)(m->ram + off);
        case 2:     return m->io ? readw( m->io + off ) : *(volatile unsigned short *)(m->ram + off);
        default:    return m->io ? readl( m->io + off ) : *(volatile unsigned int *)(m->ram + off);
    }
}


unsigned int dfdd_mem_read( unsigned long long addr, int size ) {

    struct dfdd_map m;
    unsigned int value = 0xffffffff >> (32 - size * 8);

    if( dfdd_cross_page( addr, size ) || dfdd_map( &m, addr, size, 0 ) ) {

        return value;
    }

    value = dfdd_map_read( &m, 0, size );
    dfdd_unmap( &m );
    return value;
}


int dfdd_mem_write( unsigned int value, unsigned long long addr, int size ) {

    struct dfdd_map m;
    int ret;

    if( dfdd_cross_page( addr, size ) ) {

        return -EINVAL;
    }

    ret = dfdd_map( &m, addr, size, 1 );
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

    dfdd_unmap( &m );
    return 0;
}


void dfdd_mem_read_256byte( struct dfdd_mem_t *pmem, int size ) {

    struct dfdd_map m;
    unsigned int done, len, i, value;
    unsigned long long addr;

    memset( pmem->mass_buf, 0xff, DFDD_MASSBUF_SIZE );

    // At most two pieces, split at the page boundary
    for( done = 0 ; done < DFDD_MASSBUF_SIZE ; done += len ) {

        addr = pmem->addr + done;
        len = PAGE_SIZE - (addr & (PAGE_SIZE - 1));
        if( len > DFDD_MASSBUF_SIZE - done ) {

            len = DFDD_MASSBUF_SIZE - done;
        }

        if( dfdd_map( &m, addr, len, 0 ) ) {

            continue;
        }

        for( i = 0 ; i < len ; i += size ) {

            value = dfdd_map_read( &m, i, size );
            memcpy( pmem->mass_buf + done + i, &value, size );
        }

        dfdd_unmap( &m );
    }
}
