/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_table.c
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
 * List of the ACPI tables and SMBIOS structures. Enter shows one in memory.
 * ACPI 表格與 SMBIOS 結構的清單。按 Enter 在記憶體畫面檢視。
 */
#include "hal.h"
#include "dfdk.h"


#define ROWS_PER_PAGE   20
#define MAX_TABLES      512
#define MAX_TABLE_LEN   0x100000
#define TEXT_LEN        38


typedef struct {

    uint64_t    addr;
    uint32_t    len;
    char        name[ 24 ];
    char        text[ TEXT_LEN ];

} Table;

static Table list[ MAX_TABLES ];
static int count, top, bar;


static const struct {

    uint8_t     type;
    const char  *name;

} smbios_types[] = {

    { 0, "BIOS" }, { 1, "System" }, { 2, "Baseboard" }, { 3, "Chassis" }, { 4, "Processor" },
    { 7, "Cache" }, { 8, "Port connector" }, { 9, "System slot" }, { 11, "OEM strings" },
    { 12, "Config options" }, { 13, "BIOS language" }, { 16, "Memory array" }, { 17, "Memory device" },
    { 19, "Array address" }, { 20, "Device address" }, { 22, "Battery" }, { 24, "Security" },
    { 26, "Voltage probe" }, { 27, "Cooling device" }, { 28, "Temp. probe" }, { 32, "System boot" },
    { 34, "Mgmt device" }, { 38, "IPMI device" }, { 39, "Power supply" }, { 41, "Onboard device" },
    { 43, "TPM device" }, { 45, "Firmware" }, { 127, "End of table" }
};


/*
 * Whole pages are read, so that nothing beyond the wanted bytes is touched
 * 以整頁讀取，確保不會碰到所需範圍以外的位元組
 */
static void peek( uint64_t addr, void *to, int len ) {

    static uint8_t page[ HAL_PAGE_SIZE ];
    uint8_t *p = to;
    uint64_t base = ~(uint64_t)0;

    for( ; len > 0 ; len--, addr++ ) {

        if( (addr & ~(uint64_t)(HAL_PAGE_SIZE - 1)) != base ) {

            base = addr & ~(uint64_t)(HAL_PAGE_SIZE - 1);
            hal_mem_read_page( base, page, 1 );
        }
        *p++ = page[ addr - base ];
    }
}


/*
 * A little endian number at a physical address.
 * 某個實體位址上的 little endian 數值。
 */
static uint64_t peek_value( uint64_t addr, int size ) {

    uint8_t buf[ 8 ];

    peek( addr, buf, size );
    return (size == 8) ? ((uint64_t)hal_get( buf + 4, 4 ) << 32) | hal_get( buf, 4 ) : hal_get( buf, size );
}


/*
 * Adds an entry to the list. NULL if it is full.
 * 在清單中加入一個項目。清單已滿時傳回 NULL。
 */
static Table *add( uint64_t addr, uint32_t len, const char *name ) {

    Table *t;

    if( count >= MAX_TABLES ) {

        return NULL;
    }

    t = &list[ count++ ];
    t->addr = addr;
    t->len = len;
    t->text[ 0 ] = 0;
    text_add( t->name, name );
    return t;
}


/* ACPI */

/*
 * Adds an ACPI table with what its header says.
 * 依 ACPI 表格標頭的內容加入清單。
 */
static void add_acpi( uint64_t addr ) {

    char head[ 36 ], sig[ 5 ], *p;
    uint32_t len;
    uint64_t next;
    Table *t;
    int i;

    if( !addr ) {

        return;
    }

    peek( addr, head, sizeof( head ) );
    for( i = 0 ; i < 4 ; i++ ) {

        sig[ i ] = head[ i ];
        if( (sig[ i ] < '0') || (sig[ i ] > '_') ) {

            return;
        }
    }
    sig[ 4 ] = 0;
    len = hal_get( (uint8_t *)head + 4, 4 );

    t = add( addr, len, sig );
    if( !t ) {

        return;
    }

    // FACS has no such header. OEM ID, OEM table ID, revision.
    // FACS 沒有這種標頭。依序為 OEM ID、OEM table ID、版本。
    if( !same_bytes( sig, "FACS", 4 ) ) {

        p = t->text;
        for( i = 10 ; i < 24 ; i++ ) {

            *p++ = ((head[ i ] >= ' ') && (head[ i ] <= '~')) ? head[ i ] : ' ';
            if( i == 15 ) {

                *p++ = ' ';
            }
        }
        p = text_add( p, " rev " );
        text_dec( p, (uint8_t)head[ 8 ] );
    }

    // The fixed table knows two more, with 64-bit addresses if it is long enough
    // FADT 還記錄了另外兩個表格，長度足夠時使用 64 位元位址
    if( same_bytes( sig, "FACP", 4 ) ) {

        next = (len >= 148) ? peek_value( addr + 140, 8 ) : 0;
        add_acpi( next ? next : peek_value( addr + 40, 4 ) );
        next = (len >= 140) ? peek_value( addr + 132, 8 ) : 0;
        add_acpi( next ? next : peek_value( addr + 36, 4 ) );
    }
}


/*
 * Follows the pointers from the RSDP to the RSDT or XSDT and to all tables.
 * 從 RSDP 沿著指標找到 RSDT 或 XSDT，再找出所有表格。
 */
static void find_acpi( uint64_t rsdp ) {

    char head[ 36 ];
    uint64_t root = 0;
    uint32_t len, off;
    int width = 4;

    peek( rsdp, head, sizeof( head ) );
    if( !same_bytes( head, "RSD PTR ", 8 ) ) {

        return;
    }

    add( rsdp, (head[ 15 ] >= 2) ? 36 : 20, "RSDP" );

    if( head[ 15 ] >= 2 ) {

        root = peek_value( rsdp + 24, 8 );
        width = 8;
    }
    if( !root ) {

        root = peek_value( rsdp + 16, 4 );
        width = 4;
    }

    peek( root, head, 8 );
    if( !same_bytes( head, (width == 8) ? "XSDT" : "RSDT", 4 ) ) {

        return;
    }

    add_acpi( root );
    len = hal_get( (uint8_t *)head + 4, 4 );
    for( off = 36 ; (len <= 0x10000) && ((off + width) <= len) ; off += width ) {

        add_acpi( peek_value( root + off, width ) );
    }
}


/* SMBIOS */

/*
 * Adds the entry point and all structures of the SMBIOS table.
 * 加入 SMBIOS 進入點與其表格中的所有結構。
 */
static void find_smbios( uint64_t entry ) {

    char head[ 32 ], ch;
    uint64_t addr, end;
    uint32_t max;
    uint8_t type, len;
    Table *t;
    unsigned int i;
    int in_first, n, last;

    peek( entry, head, sizeof( head ) );
    if( same_bytes( head, "_SM3_", 5 ) ) {

        max = hal_get( (uint8_t *)head + 12, 4 );
        addr = peek_value( entry + 16, 8 );
    }
    else if( same_bytes( head, "_SM_", 4 ) ) {

        max = hal_get( (uint8_t *)head + 22, 2 );
        addr = hal_get( (uint8_t *)head + 24, 4 );
    }
    else {

        return;
    }

    add( entry, (uint8_t)head[ (head[ 3 ] == '3') ? 6 : 5 ], "SMBIOS entry point" );

    if( max > MAX_TABLE_LEN ) {

        return;
    }

    for( end = addr + max ; (addr + 4) <= end ; ) {

        peek( addr, head, 4 );
        type = head[ 0 ];
        len = head[ 1 ];
        if( len < 4 ) {

            return;
        }

        t = add( addr, len, "SMBIOS " );
        if( !t ) {

            return;
        }
        text_dec( t->name + 7, type );
        for( i = 0 ; i < (sizeof( smbios_types ) / sizeof( smbios_types[ 0 ] )) ; i++ ) {

            if( smbios_types[ i ].type == type ) {

                text_add( text_add( text_dec( t->name + 7, type ), " " ), smbios_types[ i ].name );
            }
        }

        // The strings follow, the first one is shown. Two zero bytes end them.
        // 其後為字串，只顯示第一個。以兩個 0 位元組結束。
        addr += len;
        in_first = 1;
        last = 1;
        for( n = 0 ; addr < end ; ) {

            peek( addr++, &ch, 1 );
            if( !ch && last ) {

                // Without any string there are two zero bytes too
                // 沒有任何字串時，同樣有兩個 0 位元組
                if( in_first ) {

                    addr++;
                }
                break;
            }
            if( !ch ) {

                in_first = 0;
            }
            else if( in_first && (n < (TEXT_LEN - 1)) ) {

                t->text[ n++ ] = ((ch >= ' ') && (ch <= '~')) ? ch : '.';
                t->text[ n ] = 0;
            }
            last = !ch;
        }

        if( type == 127 ) {

            return;
        }
    }
}


/*
 * On a PC with BIOS they are found by their signature
 * 在 BIOS 電腦上，以特徵字串尋找
 */
static void search( uint64_t *rsdp, uint64_t *smbios ) {

    uint64_t addr, ebda = peek_value( 0x40e, 2 ) << 4;
    uint8_t page[ HAL_PAGE_SIZE ];
    int i;

    if( (ebda < 0x80000) || (ebda >= 0xa0000) ) {

        ebda = 0x9fc00;
    }

    for( addr = ebda ; addr < 0x100000 ; addr += HAL_PAGE_SIZE ) {

        // Then nothing but the BIOS itself
        // 只剩 BIOS 本身可以搜尋
        if( addr == (ebda + 0x400) ) {

            addr = 0xe0000;
        }

        hal_mem_read_page( addr, page, 1 );
        for( i = 0 ; i < HAL_PAGE_SIZE ; i += 16 ) {

            if( !*rsdp && same_bytes( (char *)page + i, "RSD PTR ", 8 ) ) {

                *rsdp = addr + i;
            }
            if( (addr >= 0xf0000) && (same_bytes( (char *)page + i, "_SM3_", 5 )
                || (!*smbios && same_bytes( (char *)page + i, "_SM_", 4 ))) ) {

                *smbios = addr + i;
            }
        }
    }
}


/*
 * Called when the screen is chosen: makes the list again.
 * 選擇此畫面時呼叫：重新建立清單。
 */
void table_enter( void ) {

    uint64_t rsdp = 0, smbios = 0;

    count = top = bar = 0;

    hal_firmware( &rsdp, &smbios );
    if( !rsdp || !smbios ) {

        search( &rsdp, &smbios );
    }
    if( rsdp ) {

        find_acpi( rsdp );
    }
    if( smbios ) {

        find_smbios( smbios );
    }
}


/*
 * Address of an ACPI table, 0 if there is none
 * 某個 ACPI 表格的位址，沒有則為 0
 */
uint64_t table_address( const char *name ) {

    int i;

    table_enter();
    for( i = 0 ; i < count ; i++ ) {

        if( same_bytes( list[ i ].name, name, 5 ) ) {

            return list[ i ].addr;
        }
    }
    return 0;
}


/*
 * Finds an entry by its name or text.
 * 依名稱或文字搜尋項目。
 */
int table_find( void ) {

    int i, at;

    for( i = 1 ; i <= count ; i++ ) {

        at = (top + bar + i) % count;
        if( find_in( list[ at ].name ) || find_in( list[ at ].text ) ) {

            list_goto( at, count, ROWS_PER_PAGE, &top, &bar );
            return 1;
        }
    }

    return 0;
}


/*
 * Returns nonzero if an entry was chosen, which is then on the memory screen
 * 選取項目時傳回非零，記憶體畫面已切換到該位址
 */
int table_screen( int key ) {

    const Table *t;
    int i, attr;

    if( !count ) {

        tui_text( 10, 20, WHITE_BLUE, "No ACPI or SMBIOS tables found" );
        return 0;
    }

    if( key == HKEY_ENTER ) {

        mem_goto( list[ top + bar ].addr );
        return 1;
    }
    list_move( key, count, ROWS_PER_PAGE, &top, &bar );

    tui_text( 1, 0, BLACK_GREEN, "Name                      Address           Length    Information                 " );
    for( i = 0 ; (i < ROWS_PER_PAGE) && ((top + i) < count) ; i++ ) {

        t = &list[ top + i ];
        attr = (i == bar) ? BLACK_YELLOW : WHITE_BLUE;
        tui_text( 2 + i, 0, attr, t->name );
        tui_hex( 2 + i, 26, attr, t->addr, 16 );
        tui_hex( 2 + i, 44, attr, t->len, 8 );
        tui_textn( 2 + i, 54, attr, t->text, 26 );
    }

    tui_text( 22, 0, WHITE_BLUE, "Type: Tables    Enter shows it in memory" );
    snap_view( SNAP_TABLES, 0, 0, 0, 0, 0 );
    return 0;
}
