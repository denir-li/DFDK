/*
 * DFDK - Denir Firmware Debug Kit
 * File: pcitext.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir-li@users.noreply.github.com>
 *
 * Based on lspci of the PCI Utilities,
 * Copyright (c) 1997 - 2026 Martin Mares <mj@ucw.cz>, GNU GPL version 2 or later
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
 * The configuration space of a device as text, as lspci -vvv shows it. The
 * capabilities are decoded by the original code of lspci in pciutils/. This
 * file has the part before them, and the little that the code needs from libc
 * and libpci, as neither exists on all platforms.
 *
 * Nothing is ever written to the device. So sizes of the address ranges and
 * the vital product data are missing.
 *
 * 以 lspci -vvv 的格式，將裝置的組態空間轉成文字。capability 由 pciutils/ 中
 * lspci 的原始程式碼解析；此檔案負責其前面的部分，以及該程式碼所需的少量 libc
 * 與 libpci 功能，因為不是所有平台都具備。
 *
 * 絕不寫入裝置，因此沒有位址範圍的大小與 VPD（vital product data）。
 */
#include "hal.h"
#include "dfdk.h"


/*
 * Output
 * 輸出
 */
static char out[ TEXT_SIZE ];
static uint32_t out_len;


/*
 * Adds to the text. All printf() calls of the lspci code end up here.
 * 附加到輸出文字。lspci 程式碼的所有 printf() 最後都會到這裡。
 */
CHECKED( 1, 2 ) static void print( const char *f, ... ) {

    va_list args;

    va_start( args, f );
    out_len = text_format( out, out_len, TEXT_SIZE, f, args );
    va_end( args );
}


/*
 * Like memset(), with its own name so that it does not clash.
 * 功能同 memset()，另取名稱以免衝突。
 */
static void fill( void *to, int value, size_t len ) {

    unsigned char *p = to;

    while( len-- ) {

        *p++ = value;
    }
}


/*
 * What the code of lspci expects. Its names stay within this file.
 * lspci 程式碼預期存在的項目。這些名稱只在此檔案內有效。
 */
#define printf(...)             print( __VA_ARGS__ )
#define putchar( ch )           print( "%c", ch )
#define puts( text )            print( "%s\n", text )
#define snprintf(...)           print_to( __VA_ARGS__ )
#define sprintf( to, ... )      print_to( to, 64, __VA_ARGS__ )     /* only a few characters / 只有少數幾個字元 */
#define strcpy( to, from )      print_to( to, 64, "%s", from )
#define memset                  fill

typedef uint8_t                 byte;
typedef uint16_t                word;
typedef uint8_t                 u8;
typedef uint16_t                u16;
typedef unsigned int            u32;
typedef unsigned long long      u64;
typedef u64                     pciaddr_t;

#define PCI_U64_FMT_X           "llx"
#define PCI_U64_FMT_U           "llu"
#define PCIADDR_T_FMT           "%08llx"
#define PCIADDR_PORT_FMT        "%04llx"
#define PCI_ADDR_MEM_MASK       (~(pciaddr_t) 0xf)
#define UNUSED                  __attribute__(( unused ))

struct pci_dev {

    int         bus, dev, func;
    int         vendor_id, device_id, device_class;
    int         subsys_vendor_id, subsys_id;
    pciaddr_t   base_addr[ 6 ], size[ 6 ];
    u32         rcd_link_cap;
    u16         rcd_link_status, rcd_link_ctrl;
};

struct device {

    struct pci_dev  *dev;
    const uint8_t   *config;
    unsigned int    len;
};

static const int verbose = 3;

#define _PCI_LIB_H
#include "pciutils/header.h"
#include "pciutils/bitops.h"


/*
 * Whether that part of the configuration space is there. In lspci this reads
 * it, here all is read before.
 *
 * 該段組態空間是否存在。lspci 在此讀取資料，這裡則事先已全部讀入。
 */
static int config_fetch( struct device *d, unsigned int pos, unsigned int len ) {

    return (pos + len) <= d->len;
}


/*
 * One byte of the configuration space, FF beyond what was read.
 * 組態空間中的一個位元組，超出已讀範圍時為 FF。
 */
static byte get_conf_byte( struct device *d, unsigned int pos ) {

    return (pos < d->len) ? d->config[ pos ] : 0xff;
}


/*
 * 16 bits, little endian.
 * 16 位元，little endian。
 */
static word get_conf_word( struct device *d, unsigned int pos ) {

    return get_conf_byte( d, pos ) | (get_conf_byte( d, pos + 1 ) << 8);
}


/*
 * 32 bits, little endian.
 * 32 位元，little endian。
 */
static u32 get_conf_long( struct device *d, unsigned int pos ) {

    return get_conf_word( d, pos ) | ((u32)get_conf_word( d, pos + 2 ) << 16);
}


/*
 * Stands for the VPD code of lspci: the data is behind an address register
 * that would have to be written.
 *
 * 取代 lspci 的 VPD 程式碼：資料必須先寫入位址暫存器才能讀取，因此不顯示。
 */
static void cap_vpd( struct device *d UNUSED ) {

    printf( "Vital Product Data\n\t\tNot shown, reading it would need a write\n" );
}


/*
 * Names. NULL if there is none.
 * 查詢名稱，沒有則為 NULL。
 */
static const char *lookup( char *to, int size, int cls, int a, int b, int c, int d ) {

    char key[ 3 ][ 12 ];

    print_to( key[ 0 ], 12, cls ? "C %02x" : "%04x", a );
    if( b >= 0 ) {

        print_to( key[ 1 ], 12, cls ? "%02x" : "%04x", b );
    }
    if( c >= 0 ) {

        print_to( key[ 2 ], 12, cls ? "%02x" : "%04x %04x", c, d );
    }

    return pciids_name( to, size, key[ 0 ], (b >= 0) ? key[ 1 ] : NULL, (c >= 0) ? key[ 2 ] : NULL ) ? to : NULL;
}


/*
 * "Vendor Device" of the device itself (subven < 0) or of its subsystem
 * 裝置本身（subven < 0）或其子系統的 "廠商 裝置" 名稱
 */
static char *pair_name( char *buf, int size, int ven, int dev, int subven, int subdev ) {

    char name1[ 160 ], name2[ 160 ];
    const char *v, *d;

    if( subven < 0 ) {

        v = lookup( name1, sizeof( name1 ), 0, ven, -1, -1, 0 );
        d = lookup( name2, sizeof( name2 ), 0, ven, dev, -1, 0 );
        subven = ven;
        subdev = dev;
    }
    else {

        v = lookup( name1, sizeof( name1 ), 0, subven, -1, -1, 0 );
        d = lookup( name2, sizeof( name2 ), 0, ven, dev, subven, subdev );
        if( !d && (ven == subven) && (dev == subdev) ) {

            d = lookup( name2, sizeof( name2 ), 0, ven, dev, -1, 0 );
        }
    }

    if( v && d ) {

        print_to( buf, size, "%s %s", v, d );
    }
    else if( v ) {

        print_to( buf, size, "%s Device %04x", v, subdev );
    }
    else {

        print_to( buf, size, "Device %04x:%04x", subven, subdev );
    }
    return buf;
}

/*
 * The only kind of name that the capabilities need
 * capability 只需要這一種名稱
 */
#define pci_lookup_name( acc, buf, size, flags, ven, dev, subven, subdev ) \
    pair_name( buf, size, ven, dev, subven, subdev )


/*
 * Not our code, so it does not follow our warnings
 * 不是我們的程式碼，所以不套用我們的警告標準
 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#include "pciutils/ls-caps-vendor.c"
#include "pciutils/ls-ecaps.c"
#include "pciutils/ls-caps.c"
#pragma GCC diagnostic pop


/*
 * The part before the capabilities, after lspci.c
 * capability 之前的部分，依照 lspci.c
 */

/*
 * The base address registers, cnt of them. A 64-bit one takes two.
 * 顯示 cnt 個基底位址暫存器（BAR）。64 位元的 BAR 佔用兩個。
 */
static void show_bases( struct device *d, int cnt ) {

    word cmd = get_conf_word( d, PCI_COMMAND );
    pciaddr_t pos;
    u32 flg;
    int i, reg, type, broken;

    for( i = 0 ; i < cnt ; i++ ) {

        reg = i;
        pos = d->dev->base_addr[ i ];
        flg = get_conf_long( d, PCI_BASE_ADDRESS_0 + 4 * i );
        if( !flg || (flg == 0xffffffff) ) {

            continue;
        }

        if( flg & PCI_BASE_ADDRESS_SPACE_IO ) {

            pos &= PCI_BASE_ADDRESS_IO_MASK;
            printf( "\tRegion %d: I/O ports at ", reg );
            if( pos || (cmd & PCI_COMMAND_IO) ) {

                printf( PCIADDR_PORT_FMT, pos );
            }
            else {

                printf( "<unassigned>" );
            }
            printf( "%s\n", (cmd & PCI_COMMAND_IO) ? "" : " [disabled]" );
            continue;
        }

        type = flg & PCI_BASE_ADDRESS_MEM_TYPE_MASK;
        broken = 0;
        if( type == PCI_BASE_ADDRESS_MEM_TYPE_64 ) {

            // The next register is the upper half
            // 下一個暫存器是位址的高半部
            broken = (i >= (cnt - 1));
            i++;
        }

        printf( "\tRegion %d: Memory at ", reg );
        pos &= PCI_ADDR_MEM_MASK;
        if( broken ) {

            printf( "<broken-64-bit-slot>" );
        }
        else if( pos ) {

            printf( PCIADDR_T_FMT, pos );
        }
        else {

            printf( "<unassigned>" );
        }
        printf( " (%s, %sprefetchable)%s\n",
                (type == PCI_BASE_ADDRESS_MEM_TYPE_32) ? "32-bit" :
                (type == PCI_BASE_ADDRESS_MEM_TYPE_64) ? "64-bit" :
                (type == PCI_BASE_ADDRESS_MEM_TYPE_1M) ? "low-1M" : "type 3",
                (flg & PCI_BASE_ADDRESS_MEM_PREFETCH) ? "" : "non-",
                (cmd & PCI_COMMAND_MEMORY) ? "" : " [disabled]" );
    }
}


/*
 * The expansion ROM, whose register is elsewhere in bridges.
 * 顯示擴充 ROM。橋接器的此暫存器位於不同位置。
 */
static void show_rom( struct device *d, int reg ) {

    u32 rom = get_conf_long( d, reg );

    if( !rom || (rom == 0xffffffff) ) {

        return;
    }

    printf( "\tExpansion ROM at " );
    if( rom & PCI_ROM_ADDRESS_MASK ) {

        printf( "%08x", (u32)(rom & PCI_ROM_ADDRESS_MASK) );
    }
    else {

        printf( "<unassigned>" );
    }
    printf( "%s\n", !(rom & PCI_ROM_ADDRESS_ENABLE) ? " [disabled]"
                  : !(get_conf_word( d, PCI_COMMAND ) & PCI_COMMAND_MEMORY) ? " [disabled by cmd]" : "" );
}


/*
 * A size in the largest unit that needs no fraction.
 * 以不產生小數的最大單位顯示大小。
 */
static void show_size( u64 size ) {

    int i;

    for( i = 0 ; (i < 4) && !(size & 1023) ; i++ ) {

        size >>= 10;
    }
    printf( " [size=%u", (u32)size );
    if( i ) {

        printf( "%c", " KMGT"[ i ] );
    }
    printf( "]" );
}


/*
 * An address window of a bridge. The limit below the base means that it is
 * closed.
 *
 * 顯示橋接器的位址視窗。上限低於基底表示視窗已關閉。
 */
static void show_range( const char *name, u64 base, u64 limit, int bits ) {

    printf( "\t%s behind bridge: %0*llx-%0*llx", name, bits / 4, base, bits / 4, limit );
    if( base <= limit ) {

        show_size( limit - base + 1 );
    }
    else {

        printf( " [disabled]" );
    }
    printf( " [%d-bit]\n", bits );
}


/*
 * How fast the device answers, bits 9 and 10 of the status.
 * 裝置回應的速度，即 Status 的第 9 與第 10 位元。
 */
static const char *devsel( word status ) {

    switch( status & PCI_STATUS_DEVSEL_MASK ) {

        case PCI_STATUS_DEVSEL_SLOW:    return "slow";
        case PCI_STATUS_DEVSEL_MEDIUM:  return "medium";
        case PCI_STATUS_DEVSEL_FAST:    return "fast";
        default:                        return "??";
    }
}


/*
 * What only a PCI to PCI bridge has, header type 1.
 * 只有 PCI-to-PCI 橋接器才有的內容（標頭類型 1）。
 */
static void show_bridge( struct device *d ) {

    u32 io_base = get_conf_byte( d, PCI_IO_BASE ), io_limit = get_conf_byte( d, PCI_IO_LIMIT );
    u32 mem_base = get_conf_word( d, PCI_MEMORY_BASE ), mem_limit = get_conf_word( d, PCI_MEMORY_LIMIT );
    u32 pref_base = get_conf_word( d, PCI_PREF_MEMORY_BASE ), pref_limit = get_conf_word( d, PCI_PREF_MEMORY_LIMIT );
    u32 type;
    u64 base, limit;
    word sec = get_conf_word( d, PCI_SEC_STATUS ), brc = get_conf_word( d, PCI_BRIDGE_CONTROL );

    show_bases( d, 2 );
    printf( "\tBus: primary=%02x, secondary=%02x, subordinate=%02x, sec-latency=%d\n",
            get_conf_byte( d, PCI_PRIMARY_BUS ), get_conf_byte( d, PCI_SECONDARY_BUS ),
            get_conf_byte( d, PCI_SUBORDINATE_BUS ), get_conf_byte( d, PCI_SEC_LATENCY_TIMER ) );

    type = io_base & PCI_IO_RANGE_TYPE_MASK;
    if( (type != (io_limit & PCI_IO_RANGE_TYPE_MASK)) || ((type != PCI_IO_RANGE_TYPE_16) && (type != PCI_IO_RANGE_TYPE_32)) ) {

        printf( "\t!!! Unknown I/O range types %x/%x\n", io_base, io_limit );
    }
    else {

        base = (io_base & PCI_IO_RANGE_MASK) << 8;
        limit = (io_limit & PCI_IO_RANGE_MASK) << 8;
        if( type == PCI_IO_RANGE_TYPE_32 ) {

            base |= (u32)get_conf_word( d, PCI_IO_BASE_UPPER16 ) << 16;
            limit |= (u32)get_conf_word( d, PCI_IO_LIMIT_UPPER16 ) << 16;
        }
        show_range( "I/O", base, limit + 0xfff, (type == PCI_IO_RANGE_TYPE_32) ? 32 : 16 );
    }

    type = mem_base & PCI_MEMORY_RANGE_TYPE_MASK;
    if( type || (mem_limit & PCI_MEMORY_RANGE_TYPE_MASK) ) {

        printf( "\t!!! Unknown memory range types %x/%x\n", mem_base, mem_limit );
    }
    else {

        show_range( "Memory", (mem_base & PCI_MEMORY_RANGE_MASK) << 16, ((mem_limit & PCI_MEMORY_RANGE_MASK) << 16) + 0xfffff, 32 );
    }

    type = pref_base & PCI_PREF_RANGE_TYPE_MASK;
    if( (type != (pref_limit & PCI_PREF_RANGE_TYPE_MASK)) || ((type != PCI_PREF_RANGE_TYPE_32) && (type != PCI_PREF_RANGE_TYPE_64)) ) {

        printf( "\t!!! Unknown prefetchable memory range types %x/%x\n", pref_base, pref_limit );
    }
    else {

        base = (pref_base & PCI_PREF_RANGE_MASK) << 16;
        limit = (pref_limit & PCI_PREF_RANGE_MASK) << 16;
        if( type == PCI_PREF_RANGE_TYPE_64 ) {

            base |= (u64)get_conf_long( d, PCI_PREF_BASE_UPPER32 ) << 32;
            limit |= (u64)get_conf_long( d, PCI_PREF_LIMIT_UPPER32 ) << 32;
        }
        show_range( "Prefetchable memory", base, limit + 0xfffff, (type == PCI_PREF_RANGE_TYPE_64) ? 64 : 32 );
    }

    printf( "\tSecondary status: 66MHz%c FastB2B%c ParErr%c DEVSEL=%s >TAbort%c <TAbort%c <MAbort%c <SERR%c <PERR%c\n",
            FLAG( sec, PCI_STATUS_66MHZ ),
            FLAG( sec, PCI_STATUS_FAST_BACK ),
            FLAG( sec, PCI_STATUS_PARITY ),
            devsel( sec ),
            FLAG( sec, PCI_STATUS_SIG_TARGET_ABORT ),
            FLAG( sec, PCI_STATUS_REC_TARGET_ABORT ),
            FLAG( sec, PCI_STATUS_REC_MASTER_ABORT ),
            FLAG( sec, PCI_STATUS_SIG_SYSTEM_ERROR ),
            FLAG( sec, PCI_STATUS_DETECTED_PARITY ) );

    show_rom( d, PCI_ROM_ADDRESS1 );

    printf( "\tBridgeCtl: Parity%c SERR%c NoISA%c VGA%c VGA16%c MAbort%c >Reset%c FastB2B%c\n",
            FLAG( brc, PCI_BRIDGE_CTL_PARITY ),
            FLAG( brc, PCI_BRIDGE_CTL_SERR ),
            FLAG( brc, PCI_BRIDGE_CTL_NO_ISA ),
            FLAG( brc, PCI_BRIDGE_CTL_VGA ),
            FLAG( brc, PCI_BRIDGE_CTL_VGA_16BIT ),
            FLAG( brc, PCI_BRIDGE_CTL_MASTER_ABORT ),
            FLAG( brc, PCI_BRIDGE_CTL_BUS_RESET ),
            FLAG( brc, PCI_BRIDGE_CTL_FAST_BACK ) );
    printf( "\t\tPriDiscTmr%c SecDiscTmr%c DiscTmrStat%c DiscTmrSERREn%c\n",
            FLAG( brc, PCI_BRIDGE_CTL_PRI_DISCARD_TIMER ),
            FLAG( brc, PCI_BRIDGE_CTL_SEC_DISCARD_TIMER ),
            FLAG( brc, PCI_BRIDGE_CTL_DISCARD_TIMER_STATUS ),
            FLAG( brc, PCI_BRIDGE_CTL_DISCARD_TIMER_SERR_EN ) );
}


/*
 * What only a CardBus bridge has, header type 2.
 * 只有 CardBus 橋接器才有的內容（標頭類型 2）。
 */
static void show_cardbus( struct device *d ) {

    word cmd = get_conf_word( d, PCI_COMMAND ), brc = get_conf_word( d, PCI_CB_BRIDGE_CONTROL ), exca;
    u32 base, limit;
    int i;

    show_bases( d, 1 );
    printf( "\tBus: primary=%02x, secondary=%02x, subordinate=%02x, sec-latency=%d\n",
            get_conf_byte( d, PCI_CB_PRIMARY_BUS ), get_conf_byte( d, PCI_CB_CARD_BUS ),
            get_conf_byte( d, PCI_CB_SUBORDINATE_BUS ), get_conf_byte( d, PCI_CB_LATENCY_TIMER ) );

    for( i = 0 ; i < 2 ; i++ ) {

        base = get_conf_long( d, PCI_CB_MEMORY_BASE_0 + 8 * i );
        limit = get_conf_long( d, PCI_CB_MEMORY_LIMIT_0 + 8 * i ) + 0xfff;
        printf( "\tMemory window %d: %08x-%08x%s%s\n", i, base, limit,
                (cmd & PCI_COMMAND_MEMORY) ? "" : " [disabled]",
                (brc & (PCI_CB_BRIDGE_CTL_PREFETCH_MEM0 << i)) ? " (prefetchable)" : "" );
    }

    for( i = 0 ; i < 2 ; i++ ) {

        base = get_conf_long( d, PCI_CB_IO_BASE_0 + 8 * i );
        limit = get_conf_long( d, PCI_CB_IO_LIMIT_0 + 8 * i );
        if( !(base & PCI_IO_RANGE_TYPE_32) ) {

            base &= 0xffff;
            limit &= 0xffff;
        }
        base &= PCI_CB_IO_RANGE_MASK;
        limit = (limit & PCI_CB_IO_RANGE_MASK) + 3;
        printf( "\tI/O window %d: %08x-%08x%s\n", i, base, limit, (cmd & PCI_COMMAND_IO) ? "" : " [disabled]" );
    }

    if( get_conf_word( d, PCI_CB_SEC_STATUS ) & PCI_STATUS_SIG_SYSTEM_ERROR ) {

        printf( "\tSecondary status: SERR\n" );
    }
    printf( "\tBridgeCtl: Parity%c SERR%c ISA%c VGA%c MAbort%c >Reset%c 16bInt%c PostWrite%c\n",
            FLAG( brc, PCI_CB_BRIDGE_CTL_PARITY ),
            FLAG( brc, PCI_CB_BRIDGE_CTL_SERR ),
            FLAG( brc, PCI_CB_BRIDGE_CTL_ISA ),
            FLAG( brc, PCI_CB_BRIDGE_CTL_VGA ),
            FLAG( brc, PCI_CB_BRIDGE_CTL_MASTER_ABORT ),
            FLAG( brc, PCI_CB_BRIDGE_CTL_CB_RESET ),
            FLAG( brc, PCI_CB_BRIDGE_CTL_16BIT_INT ),
            FLAG( brc, PCI_CB_BRIDGE_CTL_POST_WRITES ) );

    exca = get_conf_word( d, PCI_CB_LEGACY_MODE_BASE );
    if( exca ) {

        printf( "\t16-bit legacy interface ports at %04x\n", exca );
    }
}


/*
 * Command, status, latency and interrupt, which all types have. normal:
 * header type 0.
 *
 * 所有類型共有的 Command、Status、Latency 與中斷。normal 表示標頭類型 0。
 */
static void show_common( struct device *d, int normal ) {

    word cmd = get_conf_word( d, PCI_COMMAND ), status = get_conf_word( d, PCI_STATUS );
    int min_gnt = normal ? get_conf_byte( d, PCI_MIN_GNT ) : 0;
    int max_lat = normal ? get_conf_byte( d, PCI_MAX_LAT ) : 0;
    int line = get_conf_byte( d, PCI_CACHE_LINE_SIZE );
    int pin = get_conf_byte( d, PCI_INTERRUPT_PIN ), irq = get_conf_byte( d, PCI_INTERRUPT_LINE );

    printf( "\tControl: I/O%c Mem%c BusMaster%c SpecCycle%c MemWINV%c VGASnoop%c ParErr%c Stepping%c SERR%c FastB2B%c DisINTx%c\n",
            FLAG( cmd, PCI_COMMAND_IO ),
            FLAG( cmd, PCI_COMMAND_MEMORY ),
            FLAG( cmd, PCI_COMMAND_MASTER ),
            FLAG( cmd, PCI_COMMAND_SPECIAL ),
            FLAG( cmd, PCI_COMMAND_INVALIDATE ),
            FLAG( cmd, PCI_COMMAND_VGA_PALETTE ),
            FLAG( cmd, PCI_COMMAND_PARITY ),
            FLAG( cmd, PCI_COMMAND_WAIT ),
            FLAG( cmd, PCI_COMMAND_SERR ),
            FLAG( cmd, PCI_COMMAND_FAST_BACK ),
            FLAG( cmd, PCI_COMMAND_DISABLE_INTx ) );
    printf( "\tStatus: Cap%c 66MHz%c UDF%c FastB2B%c ParErr%c DEVSEL=%s >TAbort%c <TAbort%c <MAbort%c >SERR%c <PERR%c INTx%c\n",
            FLAG( status, PCI_STATUS_CAP_LIST ),
            FLAG( status, PCI_STATUS_66MHZ ),
            FLAG( status, PCI_STATUS_UDF ),
            FLAG( status, PCI_STATUS_FAST_BACK ),
            FLAG( status, PCI_STATUS_PARITY ),
            devsel( status ),
            FLAG( status, PCI_STATUS_SIG_TARGET_ABORT ),
            FLAG( status, PCI_STATUS_REC_TARGET_ABORT ),
            FLAG( status, PCI_STATUS_REC_MASTER_ABORT ),
            FLAG( status, PCI_STATUS_SIG_SYSTEM_ERROR ),
            FLAG( status, PCI_STATUS_DETECTED_PARITY ),
            FLAG( status, PCI_STATUS_INTx ) );

    if( cmd & PCI_COMMAND_MASTER ) {

        printf( "\tLatency: %d", get_conf_byte( d, PCI_LATENCY_TIMER ) );
        if( min_gnt || max_lat ) {

            printf( " (" );
            if( min_gnt ) {

                printf( "%dns min", min_gnt * 250 );
            }
            if( min_gnt && max_lat ) {

                printf( ", " );
            }
            if( max_lat ) {

                printf( "%dns max", max_lat * 250 );
            }
            printf( ")" );
        }
        if( line ) {

            printf( ", Cache Line Size: %d bytes", line * 4 );
        }
        printf( "\n" );
    }

    if( cmd & PCI_COMMAND_DISABLE_INTx ) {

        irq = 0;
    }
    if( pin || irq ) {

        printf( "\tInterrupts: " );
        if( (pin >= 1) && (pin <= 4) ) {

            printf( "pin %c", 'A' + pin - 1 );
        }
        else if( pin ) {

            printf( "pin #%d", pin );
        }
        else {

            printf( "unknown pin" );
        }
        if( cmd & PCI_COMMAND_DISABLE_INTx ) {

            printf( " disabled" );
        }
        else if( irq ) {

            printf( " routed to IRQ %d", irq );
        }
        printf( "\n" );
    }
}


/*
 * The first line with the names, and the subsystem.
 * 含有名稱的第一行，以及子系統。
 */
static void show_header( struct device *d ) {

    struct pci_dev *p = d->dev;
    char name[ 340 ];
    const char *text;
    int base = p->device_class >> 8, sub = p->device_class & 0xff;
    int prog = get_conf_byte( d, PCI_CLASS_PROG ), rev = get_conf_byte( d, PCI_REVISION_ID );

    printf( "%02x:%02x.%d ", p->bus, p->dev, p->func );
    if( lookup( name, sizeof( name ), 1, base, sub, -1, 0 ) ) {

        printf( "%s", name );
    }
    else if( lookup( name, sizeof( name ), 1, base, -1, -1, 0 ) ) {

        printf( "%s [%04x]", name, p->device_class );
    }
    else {

        printf( "Class %04x", p->device_class );
    }
    printf( ": %s", pair_name( name, sizeof( name ), p->vendor_id, p->device_id, -1, 0 ) );

    if( rev ) {

        printf( " (rev %02x)", rev );
    }

    text = lookup( name, sizeof( name ), 1, base, sub, prog, 0 );
    if( !text && (p->device_class == 0x0101) && !(prog & 0x70) ) {

        print_to( name, sizeof( name ), "%s%s%s%s%s", (prog & 0x80) ? " Master" : "", (prog & 0x08) ? " SecP" : "",
                  (prog & 0x04) ? " SecO" : "", (prog & 0x02) ? " PriP" : "", (prog & 0x01) ? " PriO" : "" );
        text = name[ 0 ] ? name + 1 : name;
    }
    if( prog || text ) {

        printf( " (prog-if %02x", prog );
        if( text ) {

            printf( " [%s]", text );
        }
        printf( ")" );
    }
    printf( "\n" );

    if( p->subsys_vendor_id && (p->subsys_vendor_id != 0xffff) ) {

        printf( "\tSubsystem: %s\n", pair_name( name, sizeof( name ), p->vendor_id, p->device_id
                                               , p->subsys_vendor_id, p->subsys_id ) );
    }
}


/*
 * What libpci finds out about a device
 * 取得 libpci 會提供的裝置資訊
 */
static void fill_info( struct device *d, int type ) {

    struct pci_dev *p = d->dev;
    int i, pos, tries, bars = (type == PCI_HEADER_TYPE_NORMAL) ? 6 : (type == PCI_HEADER_TYPE_BRIDGE) ? 2 : 1;
    u32 low;

    for( i = 0 ; i < bars ; i++ ) {

        low = get_conf_long( d, PCI_BASE_ADDRESS_0 + 4 * i );
        if( !low || (low == 0xffffffff) ) {

            continue;
        }
        p->base_addr[ i ] = low;
        if( (low & (PCI_BASE_ADDRESS_SPACE | PCI_BASE_ADDRESS_MEM_TYPE_MASK)) == PCI_BASE_ADDRESS_MEM_TYPE_64 ) {

            if( i >= (bars - 1) ) {

                p->base_addr[ i ] = 0;
                break;
            }
            p->base_addr[ i ] |= (u64)get_conf_long( d, PCI_BASE_ADDRESS_0 + 4 * i + 4 ) << 32;
            i++;
        }
    }

    pos = 0;
    if( type == PCI_HEADER_TYPE_NORMAL ) {

        pos = PCI_SUBSYSTEM_VENDOR_ID;
    }
    else if( type == PCI_HEADER_TYPE_CARDBUS ) {

        pos = PCI_CB_SUBSYSTEM_VENDOR_ID;
    }
    else if( (type == PCI_HEADER_TYPE_BRIDGE) && (get_conf_word( d, PCI_STATUS ) & PCI_STATUS_CAP_LIST) ) {

        // Bounded, the list may be broken
        // 限制次數，因為鏈結可能損壞
        pos = get_conf_byte( d, PCI_CAPABILITY_LIST ) & ~3;
        for( tries = 0 ; (pos >= 0x40) && (get_conf_byte( d, pos ) != PCI_CAP_ID_SSVID) ; tries++ ) {

            pos = (tries < 48) ? get_conf_byte( d, pos + PCI_CAP_LIST_NEXT ) & ~3 : 0;
        }
        pos = (pos >= 0x40) ? pos + PCI_SSVID_VENDOR : 0;
    }

    if( pos ) {

        p->subsys_vendor_id = get_conf_word( d, pos );
        p->subsys_id = get_conf_word( d, pos + 2 );
    }
}


/*
 * config has 256 or 4096 bytes. The result ends with 0 and stays until the
 * next call.
 *
 * config 為 256 或 4096 位元組。結果以 0 結尾，並保留到下次呼叫為止。
 */
const char *pci_text( int bus, int dev, int fun, const uint8_t *config, int len ) {

    struct pci_dev p;
    struct device d = { &p, config, len };
    int type, bist;

    fill( &p, 0, sizeof( p ) );
    p.bus = bus;
    p.dev = dev;
    p.func = fun;
    p.vendor_id = get_conf_word( &d, PCI_VENDOR_ID );
    p.device_id = get_conf_word( &d, PCI_DEVICE_ID );
    p.device_class = get_conf_word( &d, PCI_CLASS_DEVICE );
    type = get_conf_byte( &d, PCI_HEADER_TYPE ) & 0x7f;
    fill_info( &d, type );

    out_len = 0;
    show_header( &d );

    // Nothing after the first 16 bytes is known then
    // 此時前 16 位元組之後的內容都無從得知
    if( type > PCI_HEADER_TYPE_CARDBUS ) {

        printf( "\t!!! Unknown header type %02x\n", type );
        out[ out_len ] = 0;
        return out;
    }

    if( (type == PCI_HEADER_TYPE_NORMAL) ? (p.device_class == PCI_CLASS_BRIDGE_PCI)
                                         : ((p.device_class >> 8) != PCI_BASE_CLASS_BRIDGE) ) {

        printf( "\t!!! Invalid class %04x for header type %02x\n", p.device_class, type );
    }

    show_common( &d, type == PCI_HEADER_TYPE_NORMAL );

    bist = get_conf_byte( &d, PCI_BIST );
    if( bist & PCI_BIST_CAPABLE ) {

        if( bist & PCI_BIST_START ) {

            printf( "\tBIST is running\n" );
        }
        else {

            printf( "\tBIST result: %02x\n", bist & PCI_BIST_CODE_MASK );
        }
    }

    switch( type ) {

        case PCI_HEADER_TYPE_NORMAL:
            show_bases( &d, 6 );
            show_rom( &d, PCI_ROM_ADDRESS );
            break;

        case PCI_HEADER_TYPE_BRIDGE:
            show_bridge( &d );
            break;

        default:
            show_cardbus( &d );
    }
    show_caps( &d, (type == PCI_HEADER_TYPE_CARDBUS) ? PCI_CB_CAPABILITY_LIST : PCI_CAPABILITY_LIST );

    out[ out_len ] = 0;
    return out;
}
