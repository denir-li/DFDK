/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/x86.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir-li@users.noreply.github.com>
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
 * The parts of the HAL that are the same on DOS, UEFI and without an OS.
 * HAL 中，DOS、UEFI 與無作業系統環境共用的部分。
 */
#include "../hal.h"
#include "x86.h"


#define PCI_ADDR_PORT       0xcf8
#define PCI_DATA_PORT       0xcfc


/*
 * PCI. The first 256 bytes always go through 0xCF8/0xCFC.
 * PCI。前 256 位元組一律透過 0xCF8/0xCFC 存取。
 */
static void select( int bus, int dev, int fun, int reg ) {

    x86_outl( 0x80000000u | ((uint32_t)bus << 16) | (dev << 11) | (fun << 8) | (reg & 0xfc), PCI_ADDR_PORT );
}


/*
 * Reads 16 bits of the configuration space.
 * 讀取組態空間的 16 位元。
 */
int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value ) {

    uint32_t orig = x86_inl( PCI_ADDR_PORT );

    select( bus, dev, fun, reg );
    *value = x86_inl( PCI_DATA_PORT ) >> ((reg & 2) * 8);
    x86_outl( orig, PCI_ADDR_PORT );

    return 0;
}


/*
 * Writes one value to the configuration space, and no other bytes.
 * 將一個值寫入組態空間，不影響其他位元組。
 */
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


/*
 * Reads one of the 16 pages of 256 bytes.
 * 讀取 16 頁中的一頁，每頁 256 位元組。
 */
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
 * 記憶體、I/O port、CMOS
 */

/*
 * Writes one value to physical memory with one access.
 * 以單次存取將一個值寫入實體記憶體。
 */
int hal_mem_write( uint64_t addr, uint32_t value, int size ) {

    phys_write( addr, value, size );
    return 0;
}


/*
 * Reads 256 bytes of physical memory, size bytes at a time.
 * 讀取 256 位元組的實體記憶體，每次存取 size 位元組。
 */
int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size ) {

    x86_read_page( addr, buf, size );
    return 0;
}


/*
 * Why the program had to end.
 * 程式必須結束的原因。
 */
const char *hal_error( void ) {

    return "";
}


/*
 * Why something was refused, once. See hal.h.
 * 某項存取被拒絕的原因，只傳回一次。請見 hal.h。
 */
const char *hal_notice( void ) {

    return NULL;
}
