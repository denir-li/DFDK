/*
 * DFDK - Denir Firmware Debug Kit
 * File: screen_smbus.c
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
 * SMBus of Intel chipsets, and the SPD of the memory modules on it. The
 * register set has been the same since the 82801.
 *
 * Intel 晶片組的 SMBus，以及其上記憶體模組的 SPD。這組暫存器自 82801 以來一直
 * 相同。
 */
#include "hal.h"
#include "dfdk.h"


/*
 * Registers, from the I/O base
 * 暫存器，相對於 I/O 基底位址
 */
#define HST_STS         0x00
#define HST_CNT         0x02
#define HST_CMD         0x03
#define HST_ADD         0x04
#define HST_D0          0x05
#define AUX_CTL         0x0d

#define STS_BUSY        0x01
#define STS_DONE        0x02
#define STS_ERRORS      0x1c
#define STS_CLEAR       0x9e
/*
 * 0 when read: now it is ours. Writing 1 gives it back.
 * 讀到 0 表示已取得使用權，寫入 1 則交還。
 */
#define STS_INUSE       0x40
#define CNT_KILL        0x02
#define CNT_BYTE        0x04
#define CNT_BYTE_DATA   0x08
#define CNT_START       0x40

#define FIRST_SPD       0x50
#define MODULES         8

/*
 * DDR4 has two pages of 256 bytes. An access to one of these selects it.
 * DDR4 有兩個 256 位元組的分頁，存取以下位址之一即可選取。
 */
#define DDR4_PAGE_0     0x36

/*
 * DDR5 has 8 pages of 128 bytes, selected with a register
 * DDR5 有 8 個 128 位元組的分頁，以暫存器選取
 */
#define DDR5_PAGE_REG   0x0b
#define DDR5_MEMORY     0x80

enum { DDR2 = 0x08, DDR3 = 0x0b, DDR4 = 0x0c, DDR5 = 0x12 };


typedef struct {

    int         present;
    uint8_t     type;
    uint32_t    len;            /* bytes that could be read / 能夠讀取的位元組數 */
    uint32_t    megabytes;      /* 0: unknown / 0：未知 */
    char        part[ 32 ];

} Module;

static Module modules[ MODULES ];
static const char *problem;
static uint16_t base;
static int left_reserved;
static int bar, showing;
static uint64_t address;
static int addr_input;          /* see hex_address() / 請見 hex_address() */
static char title[ 80 ], file[ 24 ];


/*
 * Controller
 * 控制器
 */

/*
 * Reads a register of the controller.
 * 讀取控制器的暫存器。
 */
static int in( int reg ) {

    uint8_t value = 0xff;

    hal_io_read8( base + reg, &value );
    return value;
}


/*
 * Writes a register of the controller.
 * 寫入控制器的暫存器。
 */
static void out( int reg, uint8_t value ) {

    hal_io_write( base + reg, value, 1 );
}


/*
 * Returns nonzero if nobody answers or the bus is not free
 * 沒有裝置回應或匯流排忙碌時傳回非零
 */
static int transfer( int addr, int read, uint8_t cmd, int protocol, uint8_t *data ) {

    int status, tries, failed;

    // Shared with the firmware and drivers, which need a few milliseconds.
    // Some firmware never gives it back, so do not wait for that forever.
    // 與韌體及驅動程式共用，它們需要數毫秒。
    // 有些韌體永遠不會交還使用權，因此不無限期等待。
    for( tries = 0 ; ((status = in( HST_STS )) & STS_INUSE) && !left_reserved ; tries++ ) {

        left_reserved = (tries > 200);
        sys_idle();
    }

    for( tries = 0 ; (status & STS_BUSY) && (tries < 200) ; tries++ ) {

        sys_idle();
        status = in( HST_STS );
    }
    if( status & STS_BUSY ) {

        out( HST_STS, STS_INUSE );
        return 1;
    }

    // Clear the old status, and switch the CRC and the 32 byte buffer off. Then address,
    // command and data, and start.
    // 清除舊狀態，並停用 CRC 與 32 位元組緩衝區。接著設定位址、命令與資料，然後啟動。
    out( HST_STS, STS_CLEAR );
    out( AUX_CTL, in( AUX_CTL ) & ~0x03 );
    out( HST_ADD, (addr << 1) | (read ? 1 : 0) );
    out( HST_CMD, cmd );
    if( !read ) {

        out( HST_D0, *data );
    }
    out( HST_CNT, protocol | CNT_START );

    // One byte takes a fraction of a millisecond
    // 傳送一個位元組不到 1 毫秒
    for( tries = 0 ; ; tries++ ) {

        status = in( HST_STS );
        if( !(status & STS_BUSY) && (status & (STS_DONE | STS_ERRORS)) ) {

            break;
        }
        if( tries > 2200 ) {

            // Give up, and stop the controller too
            // 放棄等待，同時讓控制器停止
            out( HST_CNT, CNT_KILL );
            sys_idle();
            out( HST_CNT, 0 );
            status = STS_ERRORS;
            break;
        }
        // Reading the register takes about 1us, so this waits without a timer at first
        // 讀取一次暫存器約需 1us，因此一開始不需要計時器就能等待
        if( tries > 2000 ) {

            sys_idle();
        }
    }

    failed = status & STS_ERRORS;
    if( read && !failed ) {

        *data = in( HST_D0 );
    }
    // Writing ones clears the status, and gives the controller back to the others
    // 寫入 1 可清除狀態，並將控制器交還給其他使用者
    out( HST_STS, STS_CLEAR | STS_INUSE );
    return failed;
}


/*
 * Reads one byte of a device. Nonzero if it does not answer.
 * 讀取裝置的一個位元組。沒有回應時傳回非零。
 */
static int read_byte( int addr, uint8_t off, uint8_t *data ) {

    return transfer( addr, 1, off, CNT_BYTE_DATA, data );
}


/*
 * Class 0C05 with an I/O address. NULL if it was found, else what is missing.
 * 類別 0C05 且具有 I/O 位址的裝置。找到時傳回 NULL，否則傳回缺少的條件。
 */
static const char *find_controller( void ) {

    SnapRegion r;
    uint16_t value;
    uint8_t cfg[ HAL_PAGE_SIZE ];
    int i, other = 0;

    for( i = 0 ; pci_region( i, &r ) ; i++ ) {

        if( hal_pci_read16( r.bus, r.dev, r.fun, 0x0a, &value ) || (value != 0x0c05) ) {

            continue;
        }
        if( hal_pci_read_page( r.bus, r.dev, r.fun, 0, cfg ) ) {

            continue;
        }
        if( hal_get( cfg, 2 ) != 0x8086 ) {

            other = 1;
            continue;
        }

        // I/O enabled in the command register, and the host controller itself
        // Command 暫存器已啟用 I/O，且 host controller 本身也已啟用
        base = hal_get( cfg + 0x20, 2 ) & 0xffe0;
        if( (cfg[ 0x20 ] & 0x01) && base && (cfg[ 0x04 ] & 0x01) && (cfg[ 0x40 ] & 0x01) ) {

            hal_notice();
            i = in( HST_STS );
            if( i == 0xff ) {

                return "The SMBus registers cannot be read";
            }

            // Reading has reserved it, if it was free
            // 若原本是空閒的，讀取動作已經取得使用權
            if( !(i & STS_INUSE) ) {

                out( HST_STS, STS_INUSE );
            }
            left_reserved = 0;
            return NULL;
        }
        other = 2;
    }

    return (other == 2) ? "The SMBus controller is switched off"
         : other ? "Only the SMBus of Intel chipsets is supported" : "No SMBus controller found";
}


/* SPD */

/*
 * A shift to the left, of a value that is always 32 bits wide.
 * 將固定為 32 位元的數值向左位移。
 */
static uint32_t shifted( uint32_t value, int by ) {

    return value << by;
}


/*
 * Size of one module from the numbers of its chips
 * 由晶片的規格數值計算單一模組的容量
 */
static uint32_t capacity( const uint8_t *spd ) {

    static const uint8_t ddr5_gigabits[] = { 0, 4, 8, 12, 16, 24, 32, 48, 64 };
    static const uint8_t ddr5_dies[] = { 1, 2, 2, 4, 8, 16, 1, 1 };
    uint32_t mbits, dies = 1;
    int ranks, bus, chip;

    switch( spd[ 2 ] ) {

        case DDR2:
            // One bit for each size of a rank, from 128MB on and then 1GB on
            // 每個位元代表一種 rank 容量，從 128MB 起，接著從 1GB 起
            for( chip = 0 ; chip < 8 ; chip++ ) {

                if( spd[ 31 ] & (1 << chip) ) {

                    return ((chip < 5) ? shifted( 1024, chip ) : shifted( 128, chip - 5 )) * ((spd[ 5 ] & 0x07) + 1);
                }
            }
            return 0;

        case DDR3:
            if( (spd[ 4 ] & 0x0f) > 6 ) {

                return 0;
            }
            mbits = shifted( 256, spd[ 4 ] & 0x0f );
            ranks = ((spd[ 7 ] >> 3) & 0x07) + 1;
            chip = spd[ 7 ] & 0x07;
            bus = spd[ 8 ] & 0x07;
            break;

        case DDR4:
            switch( spd[ 4 ] & 0x0f ) {

                case 8:     mbits = 12288;      break;
                case 9:     mbits = 24576;      break;
                default:
                    if( (spd[ 4 ] & 0x0f) > 7 ) {

                        return 0;
                    }
                    mbits = shifted( 256, spd[ 4 ] & 0x0f );
            }
            ranks = ((spd[ 12 ] >> 3) & 0x07) + 1;
            chip = spd[ 12 ] & 0x07;
            bus = spd[ 13 ] & 0x07;
            if( (spd[ 6 ] & 0x03) == 2 ) {

                // Stacked
                // 堆疊式封裝
                dies = ((spd[ 6 ] >> 4) & 0x07) + 1;
            }
            break;

        case DDR5:
            if( (spd[ 4 ] & 0x1f) > 8 ) {

                return 0;
            }
            mbits = ddr5_gigabits[ spd[ 4 ] & 0x1f ] * 1024u;
            dies = ddr5_dies[ spd[ 4 ] >> 5 ];
            ranks = ((spd[ 234 ] >> 3) & 0x07) + 1;
            chip = (spd[ 6 ] >> 5) & 0x07;
            bus = spd[ 235 ] & 0x07;

            // Two channels on one module
            // 單一模組上有兩個通道
            if( ((spd[ 235 ] >> 5) & 0x03) == 1 ) {

                dies *= 2;
            }
            break;

        default:
            return 0;
    }

    // Chips have 4 << chip data lines, the bus has 8 << bus
    // 晶片有 4 << chip 條資料線，匯流排有 8 << bus 條
    if( (chip > 3) || (bus > 3) || ((bus + 1) < chip) ) {

        return 0;
    }
    return mbits / 8 * shifted( 1, bus + 1 - chip ) * dies * ranks;
}


/*
 * The name of a memory type, from byte 2 of the SPD.
 * 記憶體類型的名稱，依 SPD 的位元組 2 判斷。
 */
static const char *type_name( uint8_t type ) {

    switch( type ) {

        case 0x04:      return "SDR SDRAM";
        case 0x07:      return "DDR SDRAM";
        case DDR2:      return "DDR2 SDRAM";
        case DDR3:      return "DDR3 SDRAM";
        case DDR4:      return "DDR4 SDRAM";
        case DDR5:      return "DDR5 SDRAM";
        case 0x0f:
        case 0x10:      return "LPDDR3/4";
        case 0x11:      return "LPDDR4X";
        case 0x13:
        case 0x15:      return "LPDDR5";
    }

    return "Unknown type";
}


/*
 * The part number, which is at another place in each generation. Not readable
 * characters become spaces.
 *
 * 料號，每一代 DDR 的位置都不同。無法顯示的字元以空白代替。
 */
static void part_number( const uint8_t *spd, uint32_t len, char *to ) {

    uint32_t at = 73;
    int i, n = 18;

    switch( spd[ 2 ] ) {

        case DDR3:  at = 128;               break;
        case DDR4:  at = 329;   n = 20;     break;
        case DDR5:  at = 521;   n = 30;     break;
    }

    for( i = 0 ; (i < n) && ((at + i) < len) ; i++ ) {

        to[ i ] = ((spd[ at + i ] > ' ') && (spd[ at + i ] <= '~')) ? spd[ at + i ] : ' ';
    }
    to[ i ] = 0;
}


/*
 * Reads some bytes in a row. Returns how many answered.
 * 連續讀取數個位元組。傳回有回應的數量。
 */
static uint32_t read_bytes( int addr, uint8_t first, uint8_t *to, int len ) {

    int i;

    for( i = 0 ; i < len ; i++ ) {

        if( read_byte( addr, first + i, to + i ) ) {

            break;
        }
    }
    return i;
}


/*
 * Reads the whole SPD into the buffer. Returns its length.
 * 將整份 SPD 讀入緩衝區，傳回其長度。
 */
static uint32_t read_spd( int addr ) {

    uint8_t type, page, was, data;
    uint32_t len = 0;

    // DDR5 modules have registers at the beginning, 51h 18h at first
    // DDR5 模組開頭是暫存器，最前面為 51h 18h
    if( !read_byte( addr, 0, &type ) && (type == 0x51) && !read_byte( addr, 1, &data ) && (data == 0x18)
        && !read_byte( addr, DDR5_PAGE_REG, &was ) ) {

        for( page = 0 ; page < 8 ; page++ ) {

            data = (was & ~0x07) | page;
            if( transfer( addr, 0, DDR5_PAGE_REG, CNT_BYTE_DATA, &data )
                || read_byte( addr, DDR5_PAGE_REG, &data ) || ((data & 0x07) != page) ) {

                // Chipsets can be set to refuse writing to modules
                // 晶片組可設定為拒絕對模組寫入
                break;
            }
            len += read_bytes( addr, DDR5_MEMORY, buf_data + len, 128 );
        }

        if( !len && !(was & 0x07) ) {

            len = read_bytes( addr, DDR5_MEMORY, buf_data, 128 );
        }
        // The page that was selected before
        // 還原原本選取的分頁
        transfer( addr, 0, DDR5_PAGE_REG, CNT_BYTE_DATA, &was );
        return len;
    }

    // Byte 2 is the memory type in all generations up to DDR4
    // DDR4 以前的各世代，位元組 2 都是記憶體類型
    if( read_byte( addr, 2, &type ) ) {

        return 0;
    }

    // Nobody has to answer when the page is selected
    // 選取分頁時，不一定有裝置會回應
    data = 0;
    if( type == DDR4 ) {

        transfer( DDR4_PAGE_0, 0, 0, CNT_BYTE_DATA, &data );
    }

    len = read_bytes( addr, 0, buf_data, 256 );
    if( (type == DDR4) && (len == 256) ) {

        transfer( DDR4_PAGE_0 + 1, 0, 0, CNT_BYTE_DATA, &data );
        len += read_bytes( addr, 0, buf_data + 256, 256 );
        transfer( DDR4_PAGE_0, 0, 0, CNT_BYTE_DATA, &data );

        // The page did not change, so there are no more bytes
        // 分頁沒有切換，表示沒有更多位元組
        if( (len == 512) && same_bytes( buf_data, buf_data + 256, 256 ) ) {

            len = 256;
        }
    }

    return len;
}


/*
 * Screen
 * 畫面
 */

/*
 * Called when the screen is chosen: looks for the controller and the modules.
 * 選擇此畫面時呼叫：尋找控制器與記憶體模組。
 */
void smbus_enter( void ) {

    Module *m;
    int i;

    bar = showing = addr_input = 0;
    problem = find_controller();
    if( problem ) {

        return;
    }

    for( i = 0 ; i < MODULES ; i++ ) {

        m = &modules[ i ];
        m->len = read_spd( FIRST_SPD + i );
        m->present = m->len > 2;
        if( m->present ) {

            m->type = buf_data[ 2 ];
            m->megabytes = (m->len > 235) || (m->type != DDR5) ? capacity( buf_data ) : 0;
            part_number( buf_data, m->len, m->part );
        }
    }
}


/*
 * Reads all of one device and opens the viewer for it.
 * 讀取某個裝置的全部內容，並開啟檢視畫面。
 */
static void show( int addr ) {

    uint32_t len;
    char *p = title;

    // Other devices have no pages that are known here
    // 其他裝置沒有此處已知的分頁機制
    len = ((addr >= FIRST_SPD) && (addr < (FIRST_SPD + MODULES))) ? read_spd( addr )
                                                                : read_bytes( addr, 0, buf_data, 256 );
    if( !len ) {

        dfdk_message( "No answer from this address" );
        return;
    }

    p = text_add( p, "SMBus device at " );
    p = text_hex( p, addr, 2 );
    p = text_add( p, "h, read just now" );

    p = text_add( file, "SMBUS_" );
    p = text_hex( p, addr, 2 );
    text_add( p, ".BIN" );

    buf_open( 0x1000 + addr, len, title, file );
    showing = 1;
}


/*
 * One frame of the list of modules, or of the contents of one.
 * 繪製一次模組清單，或某個模組的內容。
 */
void smbus_screen( int key ) {

    const Module *m;
    int i, col, attr;

    if( showing ) {

        if( !buf_screen( key ) ) {

            return;
        }
        showing = 0;
        key = HKEY_NONE;
    }

    if( problem ) {

        tui_text( 10, 18, WHITE_BLUE, problem );
        return;
    }

    if( addr_input ) {

        hex_address( key, &address, &addr_input );
        address &= 0x7f;
        if( !addr_input && (key == HKEY_ENTER) ) {

            show( address );
        }
    }
    else if( hex_digit( key ) >= 0 ) {

        addr_input = 1;
        hex_address( key, &address, &addr_input );
    }
    else {

        switch( key ) {

            case HKEY_UP:       bar -= (bar > 0);               break;
            case HKEY_DOWN:     bar += (bar < (MODULES - 1));   break;
            case HKEY_ENTER:    show( FIRST_SPD + bar );        break;
        }
    }

    if( showing ) {

        buf_screen( HKEY_NONE );
        return;
    }

    tui_text( 1, 0, BLACK_GREEN, "Address  Memory type    Size in MB  Part number                      Bytes      " );
    for( i = 0 ; i < MODULES ; i++ ) {

        m = &modules[ i ];
        attr = (i == bar) ? BLACK_YELLOW : WHITE_BLUE;
        tui_hex( 2 + i, 0, attr, FIRST_SPD + i, 2 );
        if( !m->present ) {

            tui_text( 2 + i, 9, attr, "-" );
            continue;
        }

        tui_text( 2 + i, 9, attr, type_name( m->type ) );
        if( m->megabytes ) {

            tui_dec( 2 + i, 24, attr, m->megabytes );
        }
        tui_text( 2 + i, 36, attr, m->part );
        tui_dec( 2 + i, 69, attr, m->len );
    }

    tui_text( 12, 0, CYAN_BLUE, "Enter shows the bytes of a module, hex digits and Enter those of any address." );
    tui_text( 13, 0, CYAN_BLUE, "Reading can confuse a few devices that are not memory modules." );

    col = tui_text( 22, 0, WHITE_BLUE, "Type: SMBus at I/O " );
    col = tui_hex( 22, col, WHITE_BLUE, base, 4 );
    col = tui_text( 22, col, WHITE_BLUE, "h" );
    if( addr_input ) {

        col = tui_text( 22, col, WHITE_BLUE, "    Address: " );
        tui_hex( 22, col, hex_blink(), address, 2 );
    }
}
