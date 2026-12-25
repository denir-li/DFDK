/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/x86.c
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
#include "../hal.h"
#include "x86.h"


#define PCI_ADDR_PORT       0xcf8
#define PCI_DATA_PORT       0xcfc


/*
 * PCI. The first 256 bytes always go through 0xCF8/0xCFC.
 */
static void select( int bus, int dev, int fun, int reg ) {

    x86_outl( 0x80000000u | ((uint32_t)bus << 16) | (dev << 11) | (fun << 8) | (reg & 0xfc), PCI_ADDR_PORT );
}


int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint32_t orig = x86_inl( PCI_ADDR_PORT );

    select( bus, dev, fun, reg );
    *value = x86_inl( PCI_DATA_PORT ) >> ((reg & 2) * 8);
    x86_outl( orig, PCI_ADDR_PORT );

    return 0;
}


int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size ) {

    uint32_t orig;
    uint64_t addr;

    if( reg > 0xff ) {

        addr = x86_ecam_addr( bus, dev, fun, reg );
        if( addr ) {

            phys_write( addr, value, size );
        }
        return 0;
    }

    orig = x86_inl( PCI_ADDR_PORT );
    select( bus, dev, fun, reg );
    x86_out( value, PCI_DATA_PORT + (reg & 3), size );
    x86_outl( orig, PCI_ADDR_PORT );

    return 0;
}


int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    uint32_t orig, value;
    uint64_t addr;
    int i;

    if( page ) {

        addr = x86_ecam_addr( bus, dev, fun, page * HAL_PAGE_SIZE );
        if( addr ) {

            x86_read_page( addr, buf, 4 );
            return 0;
        }

        for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

            buf[ i ] = 0xff;
        }
        return 0;
    }

    orig = x86_inl( PCI_ADDR_PORT );
    for( i = 0 ; i < HAL_PAGE_SIZE ; i += 4 ) {

        select( bus, dev, fun, i );
        value = x86_inl( PCI_DATA_PORT );
        hal_put( buf + i, value, 4 );
    }
    x86_outl( orig, PCI_ADDR_PORT );

    return 0;
}


/*
 * Memory, I/O ports, CMOS
 */
int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    phys_write( addr, value, size );
    return 0;
}


int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    x86_read_page( addr, buf, size );
    return 0;
}


const char *hal_error( void ) {

    return "";
}


const char *hal_notice( void ) {

    return NULL;
}
