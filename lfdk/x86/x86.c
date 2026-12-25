/*
 * LFDK - Linux Firmware Debug Kit
 * File: x86/x86.c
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
#include "../hal.h"
#include "x86.h"


#define PCI_ADDR_PORT       0xcf8
#define PCI_DATA_PORT       0xcfc
#define CMOS_ADDR_PORT      0x70
#define CMOS_DATA_PORT      0x71


static uint64_t ecam_base;          /* address of bus 0, 0 if unknown */
static int ecam_first, ecam_last;


/*
 * ACPI: RSDP -> RSDT or XSDT -> MCFG
 */
static uint64_t phys_read( uint64_t addr, int size ) {

    uint64_t value = 0;

    while( size-- > 0 ) {

        value = (value << 8) | phys_read8( addr + size );
    }

    return value;
}


static int phys_match( uint64_t addr, const char *text ) {

    for( ; *text ; text++, addr++ ) {

        if( phys_read8( addr ) != (uint8_t)*text ) {

            return 0;
        }
    }

    return 1;
}


static int is_rsdp( uint64_t addr ) {

    uint8_t sum = 0;
    int i;

    if( !phys_match( addr, "RSD PTR " ) ) {

        return 0;
    }

    for( i = 0 ; i < 20 ; i++ ) {

        sum += phys_read8( addr + i );
    }

    return !sum;
}


static uint64_t search_rsdp( uint64_t from, uint64_t to ) {

    for( ; from < to ; from += 16 ) {

        if( is_rsdp( from ) ) {

            return from;
        }
    }

    return 0;
}


void x86_find_ecam( uint64_t rsdp ) {

    uint64_t table, entry, ebda;
    uint32_t len, off;
    int width = 4;

    if( !rsdp ) {

        ebda = phys_read( 0x40e, 2 ) << 4;
        if( (ebda >= 0x80000) && (ebda < 0xa0000) ) {

            rsdp = search_rsdp( ebda, ebda + 0x400 );
        }
        if( !rsdp ) {

            rsdp = search_rsdp( 0xe0000, 0x100000 );
        }
    }

    if( !rsdp || !is_rsdp( rsdp ) ) {

        return;
    }

    table = phys_read( rsdp + 16, 4 );
    if( (phys_read8( rsdp + 15 ) >= 2) && (entry = phys_read( rsdp + 24, 8 )) ) {

        table = entry;
        width = 8;
    }

    if( !phys_match( table, (width == 8) ? "XSDT" : "RSDT" ) ) {

        return;
    }

    len = phys_read( table + 4, 4 );
    if( len > 0x10000 ) {

        return;
    }

    for( off = 36 ; (off + width) <= len ; off += width ) {

        entry = phys_read( table + off, width );
        if( !phys_match( entry, "MCFG" ) ) {

            continue;
        }

        // First allocation structure of segment 0
        if( (phys_read( entry + 4, 4 ) >= 60) && !phys_read( entry + 52, 2 ) ) {

            ecam_base = phys_read( entry + 44, 8 );
            ecam_first = phys_read8( entry + 54 );
            ecam_last = phys_read8( entry + 55 );
        }
        return;
    }
}


int x86_has_ecam( void ) {

    return ecam_base != 0;
}


/* 0 if the register is not reachable */
static uint64_t ecam_addr( int bus, int dev, int fun, int reg ) {

    if( !ecam_base || (bus < ecam_first) || (bus > ecam_last) ) {

        return 0;
    }

    return ecam_base + (((uint32_t)bus << 20) | (dev << 15) | (fun << 12) | reg);
}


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


int hal_pci_write8( int bus, int dev, int fun, int reg, uint8_t value ) {

    uint32_t orig;
    uint64_t addr;

    if( reg > 0xff ) {

        addr = ecam_addr( bus, dev, fun, reg );
        if( addr ) {

            phys_write8( addr, value );
        }
        return 0;
    }

    orig = x86_inl( PCI_ADDR_PORT );
    select( bus, dev, fun, reg );
    x86_outb( value, PCI_DATA_PORT + (reg & 3) );
    x86_outl( orig, PCI_ADDR_PORT );

    return 0;
}


int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf ) {

    uint32_t orig, value;
    uint64_t addr;
    int i, j;

    if( page ) {

        addr = ecam_addr( bus, dev, fun, page * HAL_PAGE_SIZE );
        for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

            buf[ i ] = addr ? phys_read8( addr + i ) : 0xff;
        }
        return 0;
    }

    orig = x86_inl( PCI_ADDR_PORT );
    for( i = 0 ; i < HAL_PAGE_SIZE ; i += 4 ) {

        select( bus, dev, fun, i );
        value = x86_inl( PCI_DATA_PORT );
        for( j = 0 ; j < 4 ; j++ ) {

            buf[ i + j ] = value >> (j * 8);
        }
    }
    x86_outl( orig, PCI_ADDR_PORT );

    return 0;
}


/*
 * Memory, I/O ports, CMOS
 */
int hal_mem_write8( uint64_t addr, uint8_t value ) {

    phys_write8( addr, value );
    return 0;
}


int hal_mem_read_page( uint64_t addr, uint8_t *buf ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = phys_read8( addr + i );
    }

    return 0;
}


int hal_io_write8( uint16_t port, uint8_t value ) {

    x86_outb( value, port );
    return 0;
}


int hal_io_read_page( uint16_t port, uint8_t *buf ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = x86_inb( port + i );
    }

    return 0;
}


int hal_cmos_write8( uint8_t idx, uint8_t value ) {

    x86_outb( idx, CMOS_ADDR_PORT );
    x86_outb( value, CMOS_DATA_PORT );
    return 0;
}


int hal_cmos_read_page( uint8_t *buf ) {

    int i;

    // The timer interrupt may use the index register too
    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        x86_outb( i, CMOS_ADDR_PORT );
        buf[ i ] = x86_inb( CMOS_DATA_PORT );
    }

    // Bit 7 of the index masks NMI, do not leave it set
    x86_outb( 0x0d, CMOS_ADDR_PORT );
    x86_inb( CMOS_DATA_PORT );
    return 0;
}


const char *hal_error( void ) {

    return "";
}
