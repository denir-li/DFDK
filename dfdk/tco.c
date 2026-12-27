/*
 * DFDK - Denir Firmware Debug Kit
 * File: tco.c
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir-li@users.noreply.github.com>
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
 * The TCO watchdog of Intel chipsets, explained as text. Where its registers
 * are is known from the Linux drivers lpc_ich, i2c-i801 and iTCO_wdt. No code
 * of them is used. Nothing is written.
 *
 * 以文字說明 Intel 晶片組的 TCO 看門狗。暫存器位置參考 Linux 驅動程式 lpc_ich
 * 、i2c-i801 與 iTCO_wdt，但未使用其任何程式碼。不寫入任何內容。
 */
#include "hal.h"
#include "dfdk.h"


/*
 * Registers, from the I/O base
 * 暫存器，相對於 I/O 基底位址
 */
#define TCO_RLD         0x00
#define TCO_TMR_OLD     0x01
#define TCO1_STS        0x04
#define TCO2_STS        0x06
#define TCO1_CNT        0x08
#define TCO2_CNT        0x0a
#define TCO_TMR         0x12
#define ACPI_TCO        0x60        /* from the ACPI base, before the 100 series / 相對於 ACPI 基底位址，用於 100 系列之前 */
#define ACPI_SMI_EN     0x30


/*
 * Generations
 * 各世代
 */
enum { NONE, ICH, ICH6, ATOM, SERIES_100, SERIES_300 };

typedef struct {

    int         kind;
    int         bus, dev, fun;
    uint16_t    id;
    uint16_t    base;
    uint32_t    acpi;               /* I/O base of the ACPI registers, or 0 / ACPI 暫存器的 I/O 基底位址，或 0 */
    int         on;                 /* the chipset decodes the registers / 晶片組是否解碼這些暫存器 */

} Watchdog;

static char out[ 4096 ];
static uint32_t len;


/*
 * Adds to the text.
 * 附加到文字。
 */
CHECKED( 1, 2 ) static void say( const char *f, ... ) {

    va_list args;

    va_start( args, f );
    len = text_format( out, len, sizeof( out ), f, args );
    va_end( args );
}


/*
 * Reads an I/O register with one access of its real size.
 * 以暫存器的實際寬度，單次存取讀取 I/O 暫存器。
 */
static unsigned int in( unsigned int port, int size ) {

    uint32_t value = 0xffffffff;

    hal_io_read( port, &value, size );
    return value;
}


/*
 * Reads 32 bits of an MMIO register.
 * 讀取 MMIO 暫存器的 32 位元。
 */
static uint32_t memory( uint64_t addr ) {

    uint8_t page[ HAL_PAGE_SIZE ];

    if( hal_mem_read_page( addr & ~(uint64_t)(HAL_PAGE_SIZE - 1), page, 4 ) ) {

        return 0xffffffff;
    }
    return hal_get( page + (addr & (HAL_PAGE_SIZE - 1)), 4 );
}


/*
 * Whether a device ID is in a list.
 * 判斷裝置 ID 是否在清單中。
 */
static int is_one_of( uint16_t id, const uint16_t *list, int n ) {

    while( n-- ) {

        if( list[ n ] == id ) {

            return 1;
        }
    }
    return 0;
}


/*
 * Finds the device that has the watchdog, and from it the generation and the
 * addresses. cfg gets its configuration space.
 *
 * 找出具備看門狗的裝置，並由此判斷世代與位址。cfg 會填入該裝置的組態空間。
 */
static void find( Watchdog *w, uint8_t *cfg ) {

    // The TCO registers of the first two are in other places. All others that are
    // newer have NO_REBOOT among the TCO registers.
    // 前兩組清單的 TCO 暫存器位於其他位置。其餘較新的晶片組，NO_REBOOT 就在 TCO 暫存器中。
    static const uint16_t ich[] = { 0x2410, 0x2420, 0x2440, 0x244c, 0x2450, 0x2480, 0x248c, 0x24c0, 0x24cc, 0x24d0, 0x25a1 };
    static const uint16_t atom[] = { 0x0f1c, 0x1f38, 0x1f39, 0x1f3a, 0x1f3b, 0x229c };
    static const uint16_t series_100[] = { 0x19df, 0x9d23, 0xa123, 0xa1a3, 0xa223, 0xa2a3, 0xa3a3 };
    SnapRegion r;
    uint16_t vendor, class_code, id;
    int i;

    w->kind = NONE;
    w->acpi = 0;
    for( i = 0 ; pci_region( i, &r ) ; i++ ) {

        if( hal_pci_read16( r.bus, r.dev, r.fun, 0x00, &vendor ) || (vendor != 0x8086)
            || hal_pci_read16( r.bus, r.dev, r.fun, 0x0a, &class_code )
            || hal_pci_read16( r.bus, r.dev, r.fun, 0x02, &id ) ) {

            continue;
        }

        // Since the 100 series it belongs to the SMBus controller, which became function 4
        // 自 100 系列起，它屬於 SMBus 控制器，而該控制器改為功能 4
        if( (class_code == 0x0c05) && (r.fun == 4) ) {

            hal_pci_read_page( r.bus, r.dev, r.fun, 0, cfg );
            w->kind = is_one_of( id, series_100, sizeof( series_100 ) / sizeof( series_100[ 0 ] ) ) ? SERIES_100 : SERIES_300;
            w->base = hal_get( cfg + 0x50, 2 ) & 0xffe0;
            w->on = cfg[ 0x55 ] & 0x01;
        }
        else if( (class_code == 0x0601) && (r.dev == 0x1f) && !r.fun && (w->kind == NONE) ) {

            hal_pci_read_page( r.bus, r.dev, r.fun, 0, cfg );
            w->kind = is_one_of( id, ich, sizeof( ich ) / sizeof( ich[ 0 ] ) ) ? ICH
                    : is_one_of( id, atom, sizeof( atom ) / sizeof( atom[ 0 ] ) ) ? ATOM : ICH6;
            w->acpi = hal_get( cfg + 0x40, 2 ) & 0xff80;
            w->base = w->acpi + ACPI_TCO;

            // The enable bit moved: bit 4 of 44h in the first ones, then bit 7. ATOM: bit 1 of 40h.
            // 致能位元的位置不同：早期為 44h 的第 4 位元，之後為第 7 位元。ATOM 則為 40h
            // 的第 1 位元。
            w->on = w->acpi && ((w->kind == ICH) ? cfg[ 0x44 ] & 0x90 : (w->kind == ATOM) ? cfg[ 0x40 ] & 0x02
                                                                                        : cfg[ 0x44 ] & 0x80);
        }
        else {

            continue;
        }

        w->bus = r.bus;
        w->dev = r.dev;
        w->fun = r.fun;
        w->id = id;
        if( w->kind >= SERIES_100 ) {

            return;
        }
    }
}


/*
 * 1: set, 0: not, -1: cannot be seen. where tells which register it is.
 * 1：已設定，0：未設定，-1：無法得知。where 說明所在的暫存器。
 */
static int no_reboot( const Watchdog *w, const uint8_t *cfg, unsigned int cnt, char *where, int size ) {

    uint32_t base, value;
    int bit;

    switch( w->kind ) {

        case ICH:
            print_to( where, size, "bit 1 of D4h in PCI %02x:%02x.%d", w->bus, w->dev, w->fun );
            return (cfg[ 0xd4 ] >> 1) & 1;

        case ICH6:
            base = hal_get( cfg + 0xf0, 4 );
            if( !(base & 1) ) {

                print_to( where, size, "RCBA is switched off" );
                return -1;
            }
            // Root complex base address, and the register GCS in it
            // Root complex 基底位址，以及其中的 GCS 暫存器
            base = (base & 0xffffc000) + 0x3410;
            bit = 5;
            break;

        case ATOM:
            base = (hal_get( cfg + 0x44, 4 ) & 0xfffffe00) + 0x08;
            bit = 4;
            break;

        case SERIES_300:
            print_to( where, size, "bit 0 of TCO1_CNT" );
            return cnt & 1;

        default:
            print_to( where, size, "behind the P2SB bridge, which the firmware hides" );
            return -1;
    }

    value = memory( base );
    print_to( where, size, "bit %d of memory %08x", bit, (unsigned int)base );
    if( value == 0xffffffff ) {

        return -1;
    }
    return (value >> bit) & 1;
}


#define FLAG( value, bit )  (((value) >> (bit)) & 1 ? '+' : '-')


/*
 * Makes the whole text from the current values.
 * 依目前的數值產生整份文字。
 */
static void explain( void ) {

    static const char *const kinds[] = { "", "ICH to ICH5", "ICH6 to 9 series", "Atom SoC", "100/200 series or Denverton", "300 series or newer" };
    uint8_t cfg[ HAL_PAGE_SIZE ];
    char where[ 64 ];
    Watchdog w;
    unsigned int rld, start, sts1, sts2, cnt1, cnt2, smi, ticks, tenths, start_tenths;
    static uint32_t from_fadt;
    static int looked;
    uint64_t fadt;
    int never;

    len = 0;
    out[ 0 ] = 0;
    find( &w, cfg );
    if( w.kind == NONE ) {

        say( "TCO watchdog\n\tNo Intel chipset with one was found\n" );
        return;
    }

    say( "TCO watchdog: PCI %02x:%02x.%d, 8086:%04x, %s\n", w.bus, w.dev, w.fun, w.id, kinds[ w.kind ] );
    if( !w.on || !w.base ) {

        say( "\tThe chipset does not decode the registers, the firmware has not switched them on\n" );
        return;
    }
    say( "\tAddress: I/O %04x-%04x\n", w.base, w.base + 0x1f );

    sts1 = in( w.base + TCO1_STS, 2 );
    sts2 = in( w.base + TCO2_STS, 2 );
    cnt1 = in( w.base + TCO1_CNT, 2 );
    cnt2 = in( w.base + TCO2_CNT, 2 );
    // All ones: nobody answers at this address, or the system refuses the access
    // 全為 1：該位址沒有裝置回應，或系統拒絕存取
    if( (sts1 & cnt1 & 0xffff) == 0xffff ) {

        say( "\tThey cannot be read\n" );
        return;
    }

    // The first ones have a timer of 6 bits, all later ones 10 bits
    // 最早的晶片組計時器為 6 位元，之後皆為 10 位元
    if( w.kind == ICH ) {

        rld = in( w.base + TCO_RLD, 1 ) & 0x3f;
        start = in( w.base + TCO_TMR_OLD, 1 ) & 0x3f;
    }
    else {

        rld = in( w.base + TCO_RLD, 2 ) & 0x3ff;
        start = in( w.base + TCO_TMR, 2 ) & 0x3ff;
    }

    // One tick is 0.6 seconds, but one second in the Atoms
    // 一個 tick 為 0.6 秒，Atom 則為 1 秒
    ticks = (w.kind == ATOM) ? 10 : 6;
    tenths = rld * ticks;
    start_tenths = start * ticks;
    never = no_reboot( &w, cfg, cnt1, where, sizeof( where ) );

    say( "\tWhat it does now\n" );
    say( "\t\tTimer: %s\n", (cnt1 & 0x0800) ? "halted" : "RUNNING" );
    say( "\t\tLeft: %u.%u s, starts from %u.%u s\n", tenths / 10, tenths % 10, start_tenths / 10, start_tenths % 10 );
    say( "\t\tAt the first zero: status bit TIMEOUT, and an SMI if enabled\n" );
    say( "\t\tAt the second zero: %s\n", (never > 0) ? "nothing, as NO_REBOOT is set"
                                         : never ? "restart, unless NO_REBOOT is set" : "the computer RESTARTS" );
    say( "\t\tNO_REBOOT: %s (%s)\n", (never > 0) ? "set" : never ? "unknown" : "not set", where );
    if( sts2 & 0x02 ) {

        say( "\t\tIt has run out twice since the status was cleared\n" );
    }

    say( "\tRegisters\n" );
    say( "\t\tTCO_RLD  [%04x]: %03x, now\n", w.base + TCO_RLD, rld );
    say( "\t\tTCO_TMR  [%04x]: %03x, at the start\n", w.base + ((w.kind == ICH) ? TCO_TMR_OLD : TCO_TMR), start );
    say( "\t\tTCO1_STS [%04x]: %04x\n\t\t\tNMI2SMI%c SwTcoSmi%c TcoInt%c TIMEOUT%c NewCentury%c BiosWr%c DmiSci%c DmiSmi%c DmiSerr%c\n",
         w.base + TCO1_STS, sts1, FLAG( sts1, 0 ), FLAG( sts1, 1 ), FLAG( sts1, 2 ), FLAG( sts1, 3 ), FLAG( sts1, 7 ),
         FLAG( sts1, 8 ), FLAG( sts1, 9 ), FLAG( sts1, 10 ), FLAG( sts1, 12 ) );
    say( "\t\tTCO2_STS [%04x]: %04x\n\t\t\tIntruder%c SECOND_TIMEOUT%c BootFailed%c SmLinkSmi%c\n",
         w.base + TCO2_STS, sts2, FLAG( sts2, 0 ), FLAG( sts2, 1 ), FLAG( sts2, 2 ), FLAG( sts2, 4 ) );
    say( "\t\tTCO1_CNT [%04x]: %04x\n\t\t\tNmi2SmiEn%c TIMER_HALT%c Lock%c", w.base + TCO1_CNT, cnt1,
         FLAG( cnt1, 9 ), FLAG( cnt1, 11 ), FLAG( cnt1, 12 ) );
    if( w.kind == SERIES_300 ) {

        say( " NoReboot%c", FLAG( cnt1, 0 ) );
    }
    say( "\n\t\tTCO2_CNT [%04x]: %04x\n", w.base + TCO2_CNT, cnt2 );

    // The newer ones keep the ACPI base in a device that is often hidden, but the FADT tells it
    // 較新的晶片組把 ACPI 基底位址放在經常被隱藏的裝置中，但 FADT 也有記錄
    if( !w.acpi ) {

        // It does not change, and looking for it takes a while
        // 此值不會改變，而且搜尋需要一些時間
        if( !looked ) {

            fadt = table_address( "FACP" );
            from_fadt = fadt ? memory( fadt + 56 ) : 0;
            looked = 1;
        }
        w.acpi = from_fadt;
    }
    if( w.acpi && (w.acpi < 0xff80) ) {

        smi = in( w.acpi + ACPI_SMI_EN, 4 );
        say( "\t\tSMI_EN   [%04x]: %08x\n\t\t\tGlobalSmi%c TcoSmi%c\n", (unsigned int)w.acpi + ACPI_SMI_EN, smi,
             FLAG( smi, 0 ), FLAG( smi, 13 ) );
    }

    say( "\tTo change them use (I)/O with these addresses. Writing to TCO_RLD starts the time again,\n"
         "\twriting a 1 clears a status bit.\n" );
}


/*
 * One frame. The text is made again every second.
 * 繪製一次畫面。文字每秒重新產生。
 */
void tco_screen( int key ) {

    if( text_due() ) {

        explain();
        text_set( out );
    }
    text_other( key, "/ Find    S Save    Esc: list", "TCO.TXT" );
}
