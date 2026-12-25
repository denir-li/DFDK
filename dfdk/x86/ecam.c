/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/ecam.c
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
/* PCIe configuration space through ECAM, for platforms using phys_read() */
#include "../hal.h"
#include "x86.h"


static uint64_t ecam_base;          /* address of bus 0, 0 if unknown */
static int ecam_first, ecam_last;


/*
 * ACPI: RSDP -> RSDT or XSDT -> MCFG
 */
static uint8_t read8( uint64_t addr ) {

    return phys_read( addr, 1 );
}


/* Table entries need not be aligned */
static uint64_t read_table( uint64_t addr, int size ) {

    uint64_t value = 0;

    while( size-- > 0 ) {

        value = (value << 8) | read8( addr + size );
    }

    return value;
}


static int phys_match( uint64_t addr, const char *text ) {

    for( ; *text ; text++, addr++ ) {

        if( read8( addr ) != (uint8_t)*text ) {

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

        sum += read8( addr + i );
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

        ebda = read_table( 0x40e, 2 ) << 4;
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

    table = read_table( rsdp + 16, 4 );
    if( (read8( rsdp + 15 ) >= 2) && (entry = read_table( rsdp + 24, 8 )) ) {

        table = entry;
        width = 8;
    }

    if( !phys_match( table, (width == 8) ? "XSDT" : "RSDT" ) ) {

        return;
    }

    len = read_table( table + 4, 4 );
    if( len > 0x10000 ) {

        return;
    }

    for( off = 36 ; (off + width) <= len ; off += width ) {

        entry = read_table( table + off, width );
        if( !phys_match( entry, "MCFG" ) ) {

            continue;
        }

        // First allocation structure of segment 0
        if( (read_table( entry + 4, 4 ) >= 60) && !read_table( entry + 52, 2 ) ) {

            x86_set_ecam( read_table( entry + 44, 8 ), read8( entry + 54 ), read8( entry + 55 ) );
        }
        return;
    }
}


void x86_set_ecam( uint64_t base, int first, int last ) {

    ecam_base = base;
    ecam_first = first;
    ecam_last = last;
}


int x86_has_ecam( void ) {

    return ecam_base != 0;
}


/* 0 if the register is not reachable */
uint64_t x86_ecam_addr( int bus, int dev, int fun, int reg ) {

    if( !ecam_base || (bus < ecam_first) || (bus > ecam_last) ) {

        return 0;
    }

    return ecam_base + (((uint32_t)bus << 20) | (dev << 15) | (fun << 12) | reg);
}


void x86_read_page( uint64_t addr, uint8_t *buf, int size ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        hal_put( buf + i, phys_read( addr + i, size ), size );
    }
}
