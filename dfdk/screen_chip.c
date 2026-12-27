/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_chip.c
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
 * Chips behind an index and a data port: Super I/O chips, and any other pair.
 * How to open and to tell them is known from superiotool of coreboot and the
 * Linux drivers nct6775, f71882fg and it87. No code of them is used.
 *
 * 透過 index/data port 存取的晶片：Super I/O，以及其他任意一組。晶片的開啟與辨
 * 識方式參考 coreboot 的 superiotool，以及 Linux 驅動程式 nct6775、f71882fg、
 * it87，但未使用其任何程式碼。
 */
#include "hal.h"
#include "dfdk.h"


#define REG_LDN         0x07
#define REG_ID          0x20
#define REG_VENDOR      0x23        /* Fintek only / 僅 Fintek 具備 */
#define REG_ACTIVE      0x30
#define REG_BASE        0x60
#define REG_IRQ         0x70

/*
 * The CMOS: bit 7 of the index port switches NMIs off, and it cannot be read back
 * CMOS：index port 的第 7 位元會關閉 NMI，而且無法讀回
 */
#define CMOS_INDEX      0x70
#define CMOS_IDLE       0x0d

/*
 * This as an index is the key that closes many chips, so it is left out
 * 以此值作為索引，會關閉許多晶片的設定模式，因此略過
 */
#define CLOSING         0xaa


enum { PORT_2E, PORT_4E, ANY_PAIR, TCO, ENTRIES };

enum { NOTHING, NUVOTON, ITE, ITE_EC, FINTEK, SMSC, ASPEED, NSC, OTHER };

/*
 * What has to be written to the index port first
 * 必須先寫入 index port 的解鎖碼
 */
enum { OPEN_ALREADY, KEY_87, KEY_ITE, KEY_55, KEY_A5 };


typedef struct {

    uint8_t     family;
    uint16_t    id, mask;
    const char  *name;

} Chip;

static const Chip chips[] = {

    { NUVOTON, 0xb350, 0xfff0, "Nuvoton NCT5571D / W83667HG-B" },
    { NUVOTON, 0xb470, 0xfff0, "Nuvoton NCT6775F / NCT5572D" },
    { NUVOTON, 0xc330, 0xfff0, "Nuvoton NCT6776F/D" },
    { NUVOTON, 0xc450, 0xfff8, "Nuvoton NCT6102D / NCT6106D" },
    { NUVOTON, 0xc560, 0xfff8, "Nuvoton NCT6779D" },
    { NUVOTON, 0xc730, 0xfff0, "Nuvoton NCT6685D / NCT6686D" },
    { NUVOTON, 0xc800, 0xfff8, "Nuvoton NCT6791D" },
    { NUVOTON, 0xc910, 0xfff8, "Nuvoton NCT6792D" },
    { NUVOTON, 0xd120, 0xfff8, "Nuvoton NCT6793D / NCT5539D" },
    { NUVOTON, 0xd283, 0xffff, "Nuvoton NCT6126D" },
    { NUVOTON, 0xd284, 0xffff, "Nuvoton NCT6126D" },
    { NUVOTON, 0xd280, 0xfff8, "Nuvoton NCT6116D" },
    { NUVOTON, 0xd290, 0xfff8, "Nuvoton NCT5525D" },
    { NUVOTON, 0xd2a0, 0xfff8, "Nuvoton NCT6122D" },
    { NUVOTON, 0xd2b0, 0xfff8, "Nuvoton NCT5525D" },
    { NUVOTON, 0xd350, 0xfff8, "Nuvoton NCT6795D" },
    { NUVOTON, 0xd420, 0xfff8, "Nuvoton NCT6796D" },
    { NUVOTON, 0xd428, 0xfff8, "Nuvoton NCT6798D" },
    { NUVOTON, 0xd450, 0xfff8, "Nuvoton NCT6797D" },
    { NUVOTON, 0xd590, 0xfff0, "Nuvoton NCT6687D" },
    { NUVOTON, 0xd800, 0xfff8, "Nuvoton NCT6799D" },
    { NUVOTON, 0x5200, 0xff00, "Winbond W83627HF" },
    { NUVOTON, 0x6010, 0xfff0, "Winbond W83697HF" },
    { NUVOTON, 0x6800, 0xff00, "Winbond W83697SF/UF" },
    { NUVOTON, 0x8280, 0xfff0, "Winbond W83627THF" },
    { NUVOTON, 0x8800, 0xff00, "Winbond W83627EHF" },
    { NUVOTON, 0xa020, 0xfff0, "Winbond W83627DHG" },
    { NUVOTON, 0xa230, 0xfff0, "Winbond W83627UHG" },
    { NUVOTON, 0xa510, 0xfff0, "Winbond W83667HG" },
    { NUVOTON, 0xb070, 0xfff0, "Winbond W83627DHG-P / W83527HG" },
    { FINTEK, 0x0507, 0xffff, "Fintek F71858FG" },
    { FINTEK, 0x0541, 0xffff, "Fintek F71882FG" },
    { FINTEK, 0x0601, 0xffff, "Fintek F71862FG" },
    { FINTEK, 0x0704, 0xffff, "Fintek F81865F" },
    { FINTEK, 0x0723, 0xffff, "Fintek F71889FG" },
    { FINTEK, 0x0814, 0xffff, "Fintek F71869F/E" },
    { FINTEK, 0x0901, 0xffff, "Fintek F71808E" },
    { FINTEK, 0x0903, 0xffff, "Fintek F71858AD" },
    { FINTEK, 0x0909, 0xffff, "Fintek F71889ED" },
    { FINTEK, 0x1001, 0xffff, "Fintek F71808A" },
    { FINTEK, 0x1005, 0xffff, "Fintek F71889A" },
    { FINTEK, 0x1007, 0xffff, "Fintek F71869A" },
    { FINTEK, 0x1010, 0xffff, "Fintek F81866" },
    { FINTEK, 0x1106, 0xffff, "Fintek F71868A" },
    { FINTEK, 0x1210, 0xffff, "Fintek F81768D" },
    { FINTEK, 0x1502, 0xffff, "Fintek F81804 / F81966" },
    { FINTEK, 0x1806, 0xffff, "Fintek F81968" },
    { SMSC, 0x7c00, 0xff00, "SMSC SCH3112" },
    { SMSC, 0x7d00, 0xff00, "SMSC SCH3114" },
    { SMSC, 0x7f00, 0xff00, "SMSC SCH3116" },
    { SMSC, 0x8600, 0xff00, "SMSC SCH5127" },
    { SMSC, 0x8900, 0xff00, "SMSC SCH5027" },
    { SMSC, 0xc400, 0xff00, "SMSC SCH5545" },
    { NSC, 0xe100, 0xff00, "NSC PC87360" },
    { NSC, 0xe900, 0xff00, "NSC PC87366" },
    { NSC, 0xea00, 0xff00, "NSC PC8739x" },
    { NSC, 0xee00, 0xff00, "NSC PC8741x" },
    { NSC, 0xf200, 0xff00, "NSC PC87427" },
    { NSC, 0xfc00, 0xff00, "Nuvoton NPCE78x / WPCM450" },
};


/*
 * Usual meaning of the logical devices. The data sheet knows better.
 * logical device 的一般用途。實際仍以規格書為準。
 */
typedef struct {

    uint8_t     family, ldn;
    const char  *name;

} Device;

static const Device devices[] = {

    { NUVOTON, 0x00, "Floppy" }, { NUVOTON, 0x01, "Parallel port" }, { NUVOTON, 0x02, "UART A" },
    { NUVOTON, 0x03, "UART B" }, { NUVOTON, 0x05, "Keyboard" }, { NUVOTON, 0x06, "Infrared" },
    { NUVOTON, 0x07, "GPIO" }, { NUVOTON, 0x08, "Watchdog, GPIO" }, { NUVOTON, 0x09, "GPIO" },
    { NUVOTON, 0x0a, "ACPI" }, { NUVOTON, 0x0b, "HW monitor" }, { NUVOTON, 0x0e, "IR wake-up" },
    { NUVOTON, 0x0f, "GPIO output" }, { NUVOTON, 0x14, "Port 80 UART" }, { NUVOTON, 0x16, "Deep sleep" },
    { ITE, 0x00, "Floppy" }, { ITE, 0x01, "COM1" }, { ITE, 0x02, "COM2" }, { ITE, 0x03, "Parallel port" },
    { ITE, 0x04, "HW monitor" }, { ITE, 0x05, "Keyboard" }, { ITE, 0x06, "Mouse" }, { ITE, 0x07, "GPIO, watchdog" },
    { ITE_EC, 0x01, "UART1" }, { ITE_EC, 0x02, "UART2" }, { ITE_EC, 0x04, "Wake-up" }, { ITE_EC, 0x05, "Mouse" },
    { ITE_EC, 0x06, "Keyboard" }, { ITE_EC, 0x0f, "Shared memory" }, { ITE_EC, 0x10, "BRAM / RTC" },
    { ITE_EC, 0x11, "Power chan. 1" }, { ITE_EC, 0x12, "Power chan. 2" }, { ITE_EC, 0x17, "Power chan. 3" },
    { FINTEK, 0x04, "HW monitor" }, { FINTEK, 0x05, "Keyboard" }, { FINTEK, 0x06, "GPIO" },
    { FINTEK, 0x07, "Watchdog / VID" }, { FINTEK, 0x0a, "PME, ACPI" }, { FINTEK, 0x10, "UART1" },
    { FINTEK, 0x11, "UART2" }, { FINTEK, 0x12, "UART3" }, { FINTEK, 0x13, "UART4" }, { FINTEK, 0x14, "UART5" },
    { FINTEK, 0x15, "UART6" },
    { SMSC, 0x00, "Floppy" }, { SMSC, 0x03, "Parallel port" }, { SMSC, 0x04, "COM1" }, { SMSC, 0x05, "COM2" },
    { SMSC, 0x07, "Keyboard" }, { SMSC, 0x0a, "Runtime regs" }, { SMSC, 0x0b, "COM3" }, { SMSC, 0x0c, "COM4" },
    { ASPEED, 0x02, "SUART1" }, { ASPEED, 0x03, "SUART2" }, { ASPEED, 0x04, "Wake-up" }, { ASPEED, 0x05, "Keyboard" },
    { ASPEED, 0x07, "GPIO" }, { ASPEED, 0x0b, "SUART3" }, { ASPEED, 0x0c, "SUART4" }, { ASPEED, 0x0d, "iLPC2AHB" },
    { ASPEED, 0x0e, "Mailbox" },
};


static int bar;
static enum { LIST, PAIR, SUPERIO, WATCHDOG } showing;
static int port_input;              /* see hex_address() / 請見 hex_address() */
static uint64_t any_port = 0x295;

/*
 * What is shown
 * 目前顯示的內容
 */
static uint16_t port;
static int family, key, ldn;
static uint16_t chip_id;
static char title[ 80 ];
static int stale;


/*
 * Access. Failures are not told apart from a chip that is not there.
 * 存取。無法區分是存取失敗，還是晶片不存在。
 */
static uint8_t read_reg( int reg ) {

    uint8_t value = 0xff;

    hal_io_write( port, reg, 1 );
    hal_io_read8( port + 1, &value );
    return value;
}


/*
 * Writes one register: its number to the index port, the value to the data
 * port.
 *
 * 寫入一個暫存器：編號寫入 index port，數值寫入 data port。
 */
static void write_reg( int reg, uint8_t value ) {

    hal_io_write( port, reg, 1 );
    hal_io_write( port + 1, value, 1 );
}


/*
 * Writes a key, after which the chip lets its registers be accessed.
 * 寫入解鎖碼，之後晶片才允許存取其暫存器。
 */
static void open_chip( int with ) {

    static const uint8_t keys[][ 4 ] = {

        [ KEY_87 ] = { 0x87, 0x87 }, [ KEY_ITE ] = { 0x87, 0x01, 0x55, 0x55 },
        [ KEY_55 ] = { 0x55, 0x55 }, [ KEY_A5 ] = { 0xa5, 0xa5 }
    };
    int i, n = (with == OPEN_ALREADY) ? 0 : (with == KEY_ITE) ? 4 : 2;

    for( i = 0 ; i < n ; i++ ) {

        // ITE chips tell the two addresses apart by the last byte
        // ITE 晶片以最後一個位元組區分兩個位址
        hal_io_write( port, ((i == 3) && (port != 0x2e)) ? 0xaa : keys[ with ][ i ], 1 );
    }
}


/*
 * Closes the chip again. ITE has a register bit for it, the others a key. One
 * that was open before stays open.
 *
 * 重新關閉晶片的設定模式。ITE 使用暫存器位元，其他廠牌使用特定數值。原本就開
 * 啟的則維持開啟。
 */
static void close_chip( int with ) {

    if( with == OPEN_ALREADY ) {

        return;
    }
    if( (family == ITE) || (family == ITE_EC) ) {

        write_reg( 0x02, 0x02 );
        return;
    }
    hal_io_write( port, CLOSING, 1 );
}


/*
 * The number at 20h and 21h, or 0
 * 20h 與 21h 的識別碼，沒有則為 0
 */
static uint16_t read_id( void ) {

    uint8_t high = read_reg( REG_ID ), low = read_reg( REG_ID + 1 );

    return ((high == 0xff) || (high == 0x00)) ? 0 : (high << 8) | low;
}


/*
 * The ITE family of a number: Super I/O, embedded controller, or none.
 * 依識別碼判斷 ITE 晶片類型：Super I/O、嵌入式控制器，或都不是。
 */
static int is_ite( uint16_t id ) {

    switch( id >> 8 ) {

        case 0x86:
        case 0x87:  return ITE;
        case 0x55:
        case 0x82:
        case 0x85:
        case 0x89:  return ITE_EC;
        default:    return NOTHING;
    }
}


/*
 * Nonzero if there is a chip. Sets family, key and chip_id.
 * 有晶片時傳回非零，並設定 family、key 與 chip_id。
 */
static int try_key( int with ) {

    int i;

    family = NOTHING;
    key = with;
    open_chip( with );
    chip_id = read_id();

    switch( with ) {

        case OPEN_ALREADY:
            // These always answer. Other chips may have been left open by the firmware.
            // 這些晶片一律會回應。其他晶片則可能是韌體沒有關閉設定模式。
            if( chip_id ) {

                family = is_ite( chip_id );
                family = family ? family : ((chip_id >> 8) >= 0xe0) ? NSC : NUVOTON;
            }
            break;

        // Fintek and ITE chips take this key too, so look at the vendor number and the chip ID
        // Fintek 與 ITE 的晶片也接受這個解鎖碼，所以再檢查廠商編號與晶片識別碼
        case KEY_87:
            if( chip_id ) {

                // Fintek uses the same key, but has the vendor number 1934h
                // Fintek 使用相同的解鎖碼，但有廠商編號 1934h 可供辨識
                family = ((read_reg( REG_VENDOR ) == 0x19) && (read_reg( REG_VENDOR + 1 ) == 0x34)) ? FINTEK
                       : is_ite( chip_id ) ? is_ite( chip_id ) : NUVOTON;
            }
            break;

        case KEY_ITE:
            family = is_ite( chip_id );
            break;

        case KEY_55:
            family = chip_id ? SMSC : NOTHING;
            break;

        case KEY_A5:
            // They have no number. The scratch registers at 20h are zero at first.
            // 它們沒有識別碼。20h 起的 scratch 暫存器初始值為 0。
            for( i = 0x20 ; i < 0x30 ; i++ ) {

                if( read_reg( i ) != 0xff ) {

                    family = ASPEED;
                }
            }
            break;
    }

    close_chip( with );
    return family != NOTHING;
}


/*
 * What the chip on the screen is, as far as it is known.
 * 畫面上晶片的名稱，以目前所知為限。
 */
static const char *chip_name( void ) {

    unsigned int i;

    for( i = 0 ; i < (sizeof( chips ) / sizeof( chips[ 0 ] )) ; i++ ) {

        if( (chips[ i ].family == family) && ((chip_id & chips[ i ].mask) == chips[ i ].id) ) {

            return chips[ i ].name;
        }
    }

    switch( family ) {

        case NUVOTON:   return "Nuvoton or Winbond";
        case ITE:
        case ITE_EC:    return "ITE";
        case FINTEK:    return "Fintek";
        case SMSC:      return "SMSC / Microchip";
        case ASPEED:    return "ASPEED BMC";
        case NSC:       return "NSC / Nuvoton";
        default:        return "Unknown";
    }
}


/*
 * Tries the keys one after the other, first without any, as that changes
 * nothing. Shows the chip if one answers.
 *
 * 逐一嘗試各種解鎖碼，先從不需要解鎖的開始，因為那不會改變任何狀態。有晶片回
 * 應時就顯示它。
 */
static void find_superio( uint16_t at ) {

    static const uint8_t order[] = { OPEN_ALREADY, KEY_87, KEY_ITE, KEY_55, KEY_A5 };
    unsigned int i;

    port = at;
    hal_notice();
    for( i = 0 ; i < sizeof( order ) ; i++ ) {

        if( try_key( order[ i ] ) ) {

            break;
        }
    }

    if( family == NOTHING ) {

        // Not if the system did not let us look
        // 若是系統不允許存取，就不能說沒有晶片
        const char *why = hal_notice();

        dfdk_message( why ? why : "No Super I/O chip answers there" );
        return;
    }

    if( (family == ITE) || (family == ITE_EC) ) {

        print_to( title, sizeof( title ), "ITE IT%04xE/F at %04xh", chip_id, port );
    }
    else if( family == ASPEED ) {

        print_to( title, sizeof( title ), "%s at %04xh", chip_name(), port );
    }
    else {

        print_to( title, sizeof( title ), "%s at %04xh, ID %04x", chip_name(), port, chip_id );
    }

    ldn = 0;
    stale = 1;
    showing = SUPERIO;
    hex_edit.row = hex_edit.col = hex_edit.input = 0;
}


/*
 * All 256 registers, for one logical device of a Super I/O chip or without one
 * (device < 0). The chip is only open during this, and its state is put back.
 *
 * 讀取全部 256 個暫存器：Super I/O 晶片的某個 logical device，或不含 device（
 * device < 0）。只有在此期間晶片才處於開啟狀態，事後會還原原本的狀態。
 */
int index_read_page( uint16_t at, int device, uint8_t *buf ) {

    uint8_t before = 0;
    int i;

    port = at;
    if( device >= 0 ) {

        open_chip( key );
        // The chosen logical device is shared with the firmware and drivers: put it back
        // afterwards
        // 選取的 logical device 由韌體與驅動程式共用，因此事後必須還原
        before = read_reg( REG_LDN );
        write_reg( REG_LDN, device );
    }
    else {

        hal_io_read8( port, &before );
    }

    for( i = 0 ; i < HAL_PAGE_SIZE ; i++ ) {

        buf[ i ] = (((device >= 0) && (i == CLOSING)) || ((port == CMOS_INDEX) && (i >= 0x80))) ? 0xff : read_reg( i );
    }

    if( device >= 0 ) {

        write_reg( REG_LDN, before );
        close_chip( key );
    }
    else {

        hal_io_write( port, (port == CMOS_INDEX) ? CMOS_IDLE : before, 1 );
    }
    return 0;
}


/*
 * Writes one register that was changed on the screen, and leaves the chip as
 * it was.
 *
 * 寫入畫面上修改的一個暫存器，並讓晶片維持原本的狀態。
 */
static void write_one( int reg, uint8_t value ) {

    uint8_t before;

    if( showing == PAIR ) {

        if( (port == CMOS_INDEX) && (reg >= 0x80) ) {

            dfdk_message( "Not written: 80h and above would switch NMIs off" );
            return;
        }
        write_reg( reg, value );
        return;
    }

    if( reg == CLOSING ) {

        dfdk_message( "Not written: this number closes the chip" );
        return;
    }
    if( reg == REG_LDN ) {

        // It would be put back at once
        // 會立刻被還原，所以改為切換顯示的 device
        ldn = value;
        return;
    }

    open_chip( key );
    before = read_reg( REG_LDN );
    write_reg( REG_LDN, ldn );
    write_reg( reg, value );
    write_reg( REG_LDN, before );
    close_chip( key );
}


/*
 * Names such as 2E_LD0B.SIO, or 0295.IDX for a plain pair of ports.
 * 檔名例如 2E_LD0B.SIO；一般的 index/data port 則為 0295.IDX。
 */
void index_file_name( const SnapRegion *r, char *name ) {

    if( r->dev < 0 ) {

        print_to( name, 13, "%04X.IDX", (unsigned int)r->start );
        return;
    }
    print_to( name, 13, "%02X_LD%02X.SIO", (unsigned int)r->start, r->dev );
}


/*
 * Screens
 * 畫面
 */

/*
 * Called when the screen is chosen with K.
 * 按 K 選擇此畫面時呼叫。
 */
void chip_enter( void ) {

    showing = LIST;
    port_input = 0;
}


/*
 * Called before another screen is chosen: drops a port that was not
 * confirmed.
 *
 * 切換到其他畫面之前呼叫：捨棄尚未確認的埠位址。
 */
void chip_leave( void ) {

    if( port_input ) {

        hex_address( HKEY_ESC, &any_port, &port_input );
    }
}


/*
 * The 256 registers of a chip, with the hex editor.
 * 以十六進位編輯器顯示晶片的 256 個暫存器。
 */
static void registers_screen( int in ) {

    static uint8_t now[ HAL_PAGE_SIZE ];
    static int last_sec;
    const uint8_t *old;
    int hour, min, sec, col, i, device = (showing == SUPERIO) ? ldn : -1;
    const char *name = "";
    unsigned int k;

    hex_width( 1 );

    if( (showing == SUPERIO) && ((in == '[') || (in == ']')) ) {

        ldn = (ldn + ((in == ']') ? 1 : 0xff)) & 0xff;
        device = ldn;
        hex_edit.input = 0;
        stale = 1;
    }
    else if( hex_key( in ) ) {

        write_one( hex_cursor(), hex_edit.value );
        device = (showing == SUPERIO) ? ldn : -1;
        stale = 1;
    }

    // Not more often, as other programs may use the same ports
    // 不要更頻繁，因為其他程式可能使用相同的埠
    sys_time( &hour, &min, &sec );
    if( stale || (sec != last_sec) ) {

        index_read_page( port, device, now );
        last_sec = sec;
        stale = 0;
    }

    snap_view( SNAP_INDEX, 0, device, 0, port, HAL_PAGE_SIZE );
    old = snap_old( SNAP_INDEX, 0, device, 0, port, now );

    tui_text( 1, 1, CYAN_BLUE, title );
    hex_offsets( 0, 0 );
    hex_bytes( now, old );

    if( showing == PAIR ) {

        hex_ascii( now );
        tui_text( 22, 0, WHITE_BLUE, "Type: Index and data port    Esc: list" );
        snap_draw( old, now );
        return;
    }

    for( k = 0 ; k < (sizeof( devices ) / sizeof( devices[ 0 ] )) ; k++ ) {

        if( (devices[ k ].family == family) && (devices[ k ].ldn == ldn) ) {

            name = devices[ k ].name;
        }
    }

    // The registers that are the same in all of them
    // 所有晶片都相同的標準暫存器
    col = tui_text( 6, 56, CYAN_BLUE, "Device (LDN): " );
    tui_hex( 6, col, CYAN_BLUE, ldn, 2 );
    tui_text( 7, 56, CYAN_BLUE, name );
    tui_text( 9, 56, CYAN_BLUE, (now[ REG_ACTIVE ] & 0x01) ? "Active      : yes" : "Active      : no" );
    for( i = 0 ; i < 2 ; i++ ) {

        col = tui_text( 10 + i, 56, CYAN_BLUE, i ? "I/O base 2  : " : "I/O base 1  : " );
        tui_hex( 10 + i, col, CYAN_BLUE, (now[ REG_BASE + i * 2 ] << 8) | now[ REG_BASE + 1 + i * 2 ], 4 );
    }
    col = tui_text( 12, 56, CYAN_BLUE, "IRQ         : " );
    tui_dec( 12, col, CYAN_BLUE, now[ REG_IRQ ] & 0x0f );
    tui_text( 14, 56, CYAN_BLUE, "00-2F belong to the chip," );
    tui_text( 15, 56, CYAN_BLUE, "30-FF to the device" );

    tui_text( 22, 0, WHITE_BLUE, "Type: Super I/O    [ ] Device    Esc: list" );
    snap_draw( old, now );
}


/*
 * The first screen under K, where the chip is chosen. Nothing is accessed
 * before Enter.
 *
 * K 之下的第一個畫面，用來選擇晶片。按 Enter 之前不會存取任何硬體。
 */
static void list_screen( int in ) {

    int i, col, attr;

    if( port_input ) {

        hex_address( in, &any_port, &port_input );
        any_port &= 0xffff;
        in = (!port_input && (in == HKEY_ENTER)) ? HKEY_ENTER : HKEY_NONE;
    }
    else if( hex_digit( in ) >= 0 ) {

        bar = ANY_PAIR;
        port_input = 1;
        hex_address( in, &any_port, &port_input );
        in = HKEY_NONE;
    }
    else if( in == HKEY_UP ) {

        bar = bar ? bar - 1 : 0;
    }
    else if( in == HKEY_DOWN ) {

        bar = (bar < (ENTRIES - 1)) ? bar + 1 : bar;
    }

    if( in == HKEY_ENTER ) {

        switch( bar ) {

            case PORT_2E:   find_superio( 0x2e );   break;
            case PORT_4E:   find_superio( 0x4e );   break;

            case ANY_PAIR:
                port = any_port;
                family = NOTHING;
                stale = 1;
                showing = PAIR;
                hex_edit.row = hex_edit.col = hex_edit.input = 0;
                print_to( title, sizeof( title ), "Index port %04xh, data port %04xh", port, (port + 1) & 0xffff );
                break;

            case TCO:
                showing = WATCHDOG;
                text_enter();
                break;
        }
    }

    tui_text( 1, 0, BLACK_GREEN, " Chips                                                                          " );
    for( i = 0 ; i < ENTRIES ; i++ ) {

        attr = (i == bar) ? BLACK_YELLOW : WHITE_BLUE;
        switch( i ) {

            case PORT_2E:   tui_text( 3, 2, attr, "Super I/O chip at 2Eh" );                break;
            case PORT_4E:   tui_text( 4, 2, attr, "Super I/O chip at 4Eh" );                break;
            case TCO:       tui_text( 6, 2, attr, "Watchdog of the Intel chipset (TCO)" );  break;
            case ANY_PAIR:
                col = tui_text( 5, 2, attr, "Index and data port at " );
                col = tui_hex( 5, col, port_input ? hex_blink() : attr, any_port, 4 );
                tui_text( 5, col, attr, "h, the data port follows it" );
                break;
        }
    }

    tui_text( 9, 2, CYAN_BLUE, "Nothing is accessed before Enter. Looking for a Super I/O chip writes the" );
    tui_text( 10, 2, CYAN_BLUE, "usual keys to the port. The chip gets closed again after each access." );
    tui_text( 22, 0, WHITE_BLUE, "Type: Chips    Enter opens, hex digits change the port" );
}


/*
 * Draws one frame of whatever is open. Esc goes back to the list.
 * 繪製目前開啟的內容。按 Esc 回到清單。
 */
void chip_screen( int in ) {

    if( (showing != LIST) && (in == HKEY_ESC) && !hex_edit.input ) {

        showing = LIST;
        in = HKEY_NONE;
    }

    switch( showing ) {

        case LIST:      list_screen( in );      break;
        case WATCHDOG:  tco_screen( in );       break;
        default:        registers_screen( in );
    }
}
