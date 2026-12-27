/*
 * DFDK - Denir Firmware Debug Kit
 * File: x86/ecam.c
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
 * PCIe configuration space through ECAM, for platforms using phys_read()
 * 透過 ECAM 存取 PCIe 組態空間，供使用 phys_read() 的平台使用
 */
#include "../hal.h"
#include "x86.h"


static uint64_t ecam_base;          /* address of bus 0, 0 if unknown / 匯流排 0 的位址，未知則為 0 */
static int ecam_first, ecam_last;


/*
 * ACPI: RSDP -> RSDT or XSDT -> MCFG
 * ACPI：RSDP -> RSDT 或 XSDT -> MCFG
 */
static uint8_t read8( uint64_t addr ) {

    return phys_read( addr, 1 );
}


/*
 * Table entries need not be aligned
 * 表格中的項目不一定對齊
 */
static uint64_t read_table( uint64_t addr, int size ) {

    uint64_t value = 0;

    while( size-- > 0 ) {

        value = (value << 8) | read8( addr + size );
    }

    return value;
}


/*
 * Whether a text is at a physical address.
 * 判斷某個實體位址是否為指定的文字。
 */
static int phys_match( uint64_t addr, const char *text ) {

    for( ; *text ; text++, addr++ ) {

        if( read8( addr ) != (uint8_t)*text ) {

            return 0;
        }
    }

    return 1;
}


/*
 * Signature and checksum of the RSDP.
 * 檢查 RSDP 的特徵字串與校驗和。
 */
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


/*
 * Looks for the RSDP on every 16 bytes of a range. 0 if it is not there.
 * 在範圍內每隔 16 位元組尋找 RSDP。找不到時為 0。
 */
static uint64_t search_rsdp( uint64_t from, uint64_t to ) {

    for( ; from < to ; from += 16 ) {

        if( is_rsdp( from ) ) {

            return from;
        }
    }

    return 0;
}


/*
 * Finds the MCFG table and takes the address from it.
 * 找出 MCFG 表格，並由其中取得位址。
 */
void x86_find_ecam( uint64_t rsdp ) {

    uint64_t table, entry, ebda;
    uint32_t len, off;
    int width = 4;

    if( !rsdp ) {

        // The BIOS keeps the segment of its extended data area at 40:0E. The RSDP is in the first
        // 1KB of that area, or in the ROM below 1MB.
        // BIOS 將延伸資料區的節區位址存放在 40:0E。RSDP 位於該區的前 1KB，或 1MB 之下的 ROM。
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

    // The RSDT has 32-bit pointers. Since revision 2 there is the XSDT with 64-bit ones.
    // RSDT 使用 32 位元指標。自版本 2 起另有使用 64 位元指標的 XSDT。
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

    // After the header of 36 bytes comes one pointer for each table
    // 36 位元組的標頭之後，每個表格有一個指標
    for( off = 36 ; (off + width) <= len ; off += width ) {

        entry = read_table( table + off, width );
        if( !phys_match( entry, "MCFG" ) ) {

            continue;
        }

        // First allocation structure of segment 0
        // segment 0 的第一個配置結構
        if( (read_table( entry + 4, 4 ) >= 60) && !read_table( entry + 52, 2 ) ) {

            x86_set_ecam( read_table( entry + 44, 8 ), read8( entry + 54 ), read8( entry + 55 ) );
        }
        return;
    }
}


/*
 * Takes an address that is known already.
 * 直接使用已知的位址。
 */
void x86_set_ecam( uint64_t base, int first, int last ) {

    ecam_base = base;
    ecam_first = first;
    ecam_last = last;
}


/*
 * Whether the extended space is reachable.
 * 是否能存取延伸空間。
 */
int x86_has_ecam( void ) {

    return ecam_base != 0;
}


/*
 * 0 if the register is not reachable
 * 無法存取該暫存器時為 0
 */
uint64_t x86_ecam_addr( int bus, int dev, int fun, int reg ) {

    if( !ecam_base || (bus < ecam_first) || (bus > ecam_last) ) {

        return 0;
    }

    return ecam_base + (((uint32_t)bus << 20) | (dev << 15) | (fun << 12) | reg);
}


/*
 * Reads 256 bytes, size bytes at a time.
 * 讀取 256 位元組，每次存取 size 位元組。
 */
void x86_read_page( uint64_t addr, uint8_t *buf, int size ) {

    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        hal_put( buf + i, phys_read( addr + i, size ), size );
    }
}
