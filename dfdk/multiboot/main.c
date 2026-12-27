/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/main.c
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
 * Started by a Multiboot loader on a PC with a BIOS. No OS, no BIOS calls:
 * text mode memory, keyboard controller, serial port and real time clock are
 * used directly.
 *
 * 在 BIOS 電腦上由 Multiboot 載入程式啟動。沒有作業系統，也不使用 BIOS 呼叫：
 * 直接使用文字模式記憶體、鍵盤控制器、序列埠與即時時鐘。
 */
#include <cpuid.h>

#include "../hal.h"
#include "../dfdk.h"
#include "../x86/x86.h"
#include "serial.h"


#define MB1_LOADED      0x2badb002      /* in EAX / 位於 EAX */
#define MB2_LOADED      0x36d76289

#define TEXT_VRAM       0xb8000
#define CRTC_INDEX      0x3d4
#define CRTC_DATA       0x3d5
#define CRTC_CURSOR     0x0a
#define CURSOR_OFF      0x20

#define KBD_DATA        0x60
#define KBD_STATUS      0x64
#define KBD_CMD_RESET   0xfe
#define KBD_FULL        0x01
#define KBD_AUX         0x20            /* the byte is from the mouse / 此位元組來自滑鼠 */

#define PORT_B          0x61
#define PORT_B_REFRESH  0x10            /* toggles every 15us / 每 15us 切換一次 */

#define RTC_ADDR_PORT   0x70
#define RTC_DATA_PORT   0x71

#define RESET_PORT      0xcf9

/*
 * Page table entries
 * 分頁表項目
 */
#define PTE_PRESENT     0x01
#define PTE_WRITE       0x02
#define PTE_UNCACHED    0x18
#define PTE_LARGE       0x80
#define LARGE_PAGE      0x200000
#define CPUID_PAE       0x40            /* leaf 1, EDX */

/*
 * The last large page below 4GB is the window to physical memory
 * 4GB 以下的最後一個大分頁，作為存取實體記憶體的視窗
 */
#define WINDOW          0xffe00000u


void multiboot_main( uint32_t magic, uint32_t info );


/*
 * gcc may emit calls to these
 * gcc 可能自行產生對這些函式的呼叫
 */
void *memset( void *to, int value, size_t len ) {

    unsigned char *p = to;

    while( len-- ) {

        *p++ = value;
    }
    return to;
}


/*
 * Like the libc function.
 * 功能同 libc 的同名函式。
 */
void *memcpy( void *to, const void *from, size_t len ) {

    unsigned char *p = to;
    const unsigned char *q = from;

    while( len-- ) {

        *p++ = *q++;
    }
    return to;
}


/*
 * Physical memory. With PAE, 4GB are mapped one to one, except for the window,
 * which is moved to wherever an access goes. It is uncached, as MMIO has to be.
 * CPUs without PAE run without paging and have no memory above 4GB.
 *
 * 實體記憶體。有 PAE 時，4GB 採一對一對應，唯獨視窗會移動到要存取的位置。視窗
 * 不經快取，MMIO 必須如此。
 * 沒有 PAE 的 CPU 不啟用分頁，也沒有 4GB 以上的記憶體。
 */
static uint64_t page_dir[ 4 ][ 512 ] __attribute__(( aligned( 4096 ) ));
static uint64_t page_dir_ptr[ 4 ] __attribute__(( aligned( 32 ) ));
static uint64_t phys_limit = 0x100000000ull;    /* first unreachable address / 無法存取的第一個位址 */
static int paging;


/*
 * Builds the page tables and switches paging on, if the CPU has PAE.
 * CPU 支援 PAE 時，建立分頁表並啟用分頁。
 */
static void paging_open( void ) {

    unsigned int eax, ebx, ecx, edx;
    unsigned int bits = 36;
    uint32_t reg;
    int i;

    if( !__get_cpuid( 1, &eax, &ebx, &ecx, &edx ) || !(edx & CPUID_PAE) ) {

        return;
    }

    if( __get_cpuid( 0x80000008, &eax, &ebx, &ecx, &edx ) && (eax & 0xff) ) {

        bits = eax & 0xff;
    }
    phys_limit = 1ull << bits;

    // Four page directories with 512 pages of 2MB each, all mapped one to one
    // 四個分頁目錄，每個有 512 個 2MB 分頁，全部採一對一對應
    for( i = 0 ; i < (4 * 512) ; i++ ) {

        page_dir[ i / 512 ][ i % 512 ] = ((uint64_t)i * LARGE_PAGE) | PTE_LARGE | PTE_WRITE | PTE_PRESENT;
    }
    for( i = 0 ; i < 4 ; i++ ) {

        page_dir_ptr[ i ] = (uint32_t)page_dir[ i ] | PTE_PRESENT;
    }

    // CR4.PAE first, then the tables in CR3, then CR0.PG switches paging on. The jump empties
    // the prefetch queue.
    // 先設定 CR4.PAE，再將分頁表放入 CR3，最後以 CR0.PG 啟用分頁。跳躍指令用來清空預先擷取的指
    // 令。
    __asm__ __volatile__( "movl %%cr4, %0\n\torl $0x20, %0\n\tmovl %0, %%cr4" : "=r"( reg ) );
    __asm__ __volatile__( "movl %0, %%cr3" : : "r"( page_dir_ptr ) : "memory" );
    __asm__ __volatile__( "movl %%cr0, %0\n\torl $0x80000000, %0\n\tmovl %0, %%cr0\n\tjmp 1f\n1:"
                        : "=r"( reg ) : : "memory" );
    paging = 1;
}


/*
 * Where an address is reachable now. Moves the window if it has to. NULL if
 * the CPU has no such address.
 *
 * 傳回可存取該位址的位置，必要時移動視窗。CPU 不支援該位址時為 NULL。
 */
static volatile uint8_t *map( uint64_t addr ) {

    static uint64_t current = ~0ull;
    uint64_t base = addr & ~(uint64_t)(LARGE_PAGE - 1);

    if( addr >= phys_limit ) {

        return NULL;
    }

    if( !paging ) {

        return (volatile uint8_t *)(uint32_t)addr;
    }

    if( base != current ) {

        page_dir[ 3 ][ 511 ] = base | PTE_LARGE | PTE_UNCACHED | PTE_WRITE | PTE_PRESENT;
        __asm__ __volatile__( "invlpg (%0)" : : "r"( WINDOW ) : "memory" );
        current = base;
    }

    return (volatile uint8_t *)(WINDOW + (uint32_t)(addr - base));
}


/*
 * Reads one value of physical memory, see x86.h.
 * 讀取實體記憶體的一個值，請見 x86.h。
 */
uint32_t phys_read( uint64_t addr, int size ) {

    volatile uint8_t *p = map( addr );

    return p ? x86_peek( p, size ) : 0xffffffff;
}


/*
 * Writes one value to physical memory, see x86.h.
 * 將一個值寫入實體記憶體，請見 x86.h。
 */
void phys_write( uint64_t addr, uint32_t value, int size ) {

    volatile uint8_t *p = map( addr );

    if( p ) {

        x86_poke( p, value, size );
    }
}


/*
 * Which of the optional abilities this platform has.
 * 此平台具備哪些選用能力。
 */
unsigned int hal_caps( void ) {

    return HAL_CAP_MSR | (paging ? HAL_CAP_MEM64 : 0) | (x86_has_ecam() ? HAL_CAP_PCIEXT : 0);
}


/*
 * Screen: 80x25 text mode, as set up by the loader
 * 螢幕：由載入程式設定好的 80x25 文字模式
 */
static void con_open( void ) {

    x86_outb( CRTC_CURSOR, CRTC_INDEX );
    x86_outb( CURSOR_OFF, CRTC_DATA );
}


/*
 * Shows a piece of text with one attribute.
 * 以單一屬性顯示一段文字。
 */
void con_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    volatile uint16_t *cell = (volatile uint16_t *)TEXT_VRAM + row * TUI_COLS + col;

    serial_draw( row, col, attr, text, len );
    while( len-- > 0 ) {

        *cell++ = (attr << 8) | (unsigned char)*text++;
    }
}


/*
 * All changes of this frame have been drawn.
 * 本次畫面的變動已全部繪製完成。
 */
void con_present( void ) {

    serial_send();
}


/*
 * Keyboard: scan code set 1, which the controller translates to. A USB
 * keyboard needs the legacy support of the BIOS.
 *
 * 鍵盤：scan code set 1，由控制器轉換而來。USB 鍵盤需要 BIOS 的 legacy 支援。
 */
static int kbd_getkey( void ) {

    static const char plain[] = "\0\033""1234567890\0\0\b\0qwertyuiop[]\n\0asdfghjkl;'\0\0\\zxcvbnm,./\0\0\0 ";
    static int extended;
    uint8_t status = x86_inb( KBD_STATUS );
    uint8_t code;
    int was_extended;

    // All ones: there is no controller
    // 全為 1：沒有控制器
    if( (status == 0xff) || !(status & KBD_FULL) ) {

        return HKEY_NONE;
    }

    code = x86_inb( KBD_DATA );
    if( status & KBD_AUX ) {

        return HKEY_NONE;
    }

    if( code == 0xe0 ) {

        extended = 1;
        return HKEY_NONE;
    }
    was_extended = extended;
    extended = 0;

    // The cursor keys of the numeric keypad work too. Releases have bit 7 set.
    // 數字鍵盤上的方向鍵也能使用。放開按鍵時第 7 位元為 1。
    switch( code ) {

        case 0x48:  return HKEY_UP;
        case 0x50:  return HKEY_DOWN;
        case 0x4b:  return HKEY_LEFT;
        case 0x4d:  return HKEY_RIGHT;
        case 0x49:  return HKEY_PGUP;
        case 0x51:  return HKEY_PGDN;
        case 0x1c:  return HKEY_ENTER;
        case 0x41:  return HKEY_F7;
    }

    return (!was_extended && (code < (sizeof( plain ) - 1))) ? plain[ code ] : HKEY_NONE;
}


/*
 * Keys of both consoles are kept until asked for, because showing the I/O
 * ports of a console would take its input away.
 *
 * 兩個主控台的按鍵都會先保留，因為在 I/O 畫面顯示主控台的埠時，會把它的輸入讀
 * 走。
 */
static int keys[ 16 ];
static unsigned int key_in, key_out;


/*
 * Fetches what the keyboard has.
 * 取出鍵盤已有的輸入。
 */
static void poll_keys( void ) {

    int key;

    if( ((key = kbd_getkey()) || (key = serial_getkey())) && ((key_in - key_out) < 16) ) {

        keys[ key_in++ % 16 ] = key;
    }
}


/*
 * The next key, or HKEY_NONE. Never waits.
 * 下一個按鍵，沒有則為 HKEY_NONE。絕不等待。
 */
int con_getkey( void ) {

    poll_keys();
    return (key_in != key_out) ? keys[ key_out++ % 16 ] : HKEY_NONE;
}


/* I/O ports */

/*
 * Writes one I/O port.
 * 寫入一個 I/O port。
 */
int hal_io_write( uint16_t port, uint32_t value, int size ) {

    x86_out( value, port, size );
    return 0;
}


/*
 * Reads one I/O port.
 * 讀取一個 I/O port。
 */
int hal_io_read( uint16_t port, uint32_t *value, int size ) {

    *value = x86_in( port, size );
    return 0;
}


/*
 * Reads 256 bytes of I/O ports, size bytes at a time.
 * 讀取 256 位元組的 I/O port，每次存取 size 位元組。
 */
int hal_io_read_page( uint16_t port, uint8_t *buf, int size ) {

    uint16_t addr, console = serial_port();
    int i;

    for( i = 0 ; i < HAL_PAGE_SIZE ; i += size ) {

        addr = port + i;
        if( ((addr & -size) == (KBD_DATA & -size)) || (console && ((addr & -size) == (console & -size))) ) {

            poll_keys();
        }
        hal_put( buf + i, x86_in( addr, size ), size );
    }

    return 0;
}


/*
 * System
 * 系統
 */

/*
 * One register of the real time clock, which is in the CMOS.
 * 讀取即時時鐘的一個暫存器，它位於 CMOS 中。
 */
static uint8_t rtc_read( uint8_t idx ) {

    x86_outb( idx, RTC_ADDR_PORT );
    return x86_inb( RTC_DATA_PORT );
}


/*
 * Converts a value of the clock from BCD, unless it is binary.
 * 將時鐘數值由 BCD 轉換，除非原本就是二進位。
 */
static int rtc_value( uint8_t value, int binary ) {

    return binary ? value : (value >> 4) * 10 + (value & 0x0f);
}


/*
 * Reads the real time clock.
 * 讀取即時時鐘。
 */
void sys_time( int *hour, int *min, int *sec ) {

    static int h, m, s;
    uint8_t mode, raw;

    // Keep the last time while the clock is being updated
    // 時鐘更新期間沿用上一次的時間
    if( !(rtc_read( 0x0a ) & 0x80) ) {

        mode = rtc_read( 0x0b );
        s = rtc_value( rtc_read( 0x00 ), mode & 0x04 );
        m = rtc_value( rtc_read( 0x02 ), mode & 0x04 );
        raw = rtc_read( 0x04 );
        h = rtc_value( raw & 0x7f, mode & 0x04 );
        if( !(mode & 0x02) ) {

            // 12-hour clock, bit 7 is PM
            // 12 小時制，第 7 位元代表下午
            h = (h % 12) + ((raw & 0x80) ? 12 : 0);
        }
    }

    *hour = h;
    *min = m;
    *sec = s;
}


/*
 * About 1ms. Bounded, in case the refresh bit is not implemented.
 * 約 1ms。限制次數，以防 refresh 位元沒有實作。
 */
void sys_idle( void ) {

    uint8_t now, last = x86_inb( PORT_B ) & PORT_B_REFRESH;
    int toggles = 0, tries;

    // 66 toggles of 15us each. The serial port goes on sending meanwhile.
    // 66 次切換，每次 15us。這段期間序列埠持續傳送。
    for( tries = 0 ; (toggles < 66) && (tries < 10000) ; tries++ ) {

        now = x86_inb( PORT_B ) & PORT_B_REFRESH;
        toggles += (now != last);
        last = now;
        serial_send();
    }
}


/*
 * The first module that the loader was told to load
 * 載入程式依指示載入的第一個模組
 */
static char *module;
static size_t module_len;
static const char *cmdline = "";


/*
 * Loads a whole file into memory, NULL if that fails.
 * 將整個檔案讀入記憶體，失敗時為 NULL。
 */
char *sys_load_file( const char *path, size_t *len ) {

    (void)path;
    *len = module_len;
    return module;
}


/*
 * There is no file system.
 * 沒有檔案系統。
 */
int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len ) {

    (void)path;
    (void)off;
    (void)buf;
    (void)len;
    return 1;
}


/*
 * There is no file system.
 * 沒有檔案系統。
 */
long sys_read_file( const char *path, uint32_t off, void *buf, size_t len ) {

    (void)path;
    (void)off;
    (void)buf;
    (void)len;
    return -1;
}


/*
 * Where the ACPI and SMBIOS tables begin, as far as the system tells.
 * 系統所提供的 ACPI 與 SMBIOS 表格起始位址。
 */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    (void)rsdp;
    (void)smbios;
}


/*
 * Finds the command line and the module in what the loader left, for both
 * versions of Multiboot.
 *
 * 從載入程式留下的資訊中找出命令列與模組，支援兩種 Multiboot 版本。
 */
static void read_info( uint32_t magic, uint32_t info ) {

    const uint32_t *p = (const uint32_t *)info;
    const uint32_t *end, *mod = NULL;

    if( magic == MB1_LOADED ) {

        // Flags bit 2: command line, bit 3: modules
        // 旗標位元 2：命令列，位元 3：模組
        if( p[ 0 ] & 0x04 ) {

            cmdline = (const char *)p[ 4 ];
        }
        if( (p[ 0 ] & 0x08) && p[ 5 ] ) {

            mod = (const uint32_t *)p[ 6 ];
        }
    }
    else if( magic == MB2_LOADED ) {

        // Tags of type and size, padded to 8 bytes. Type 0 is the last.
        // 由類型與大小組成的標籤，補齊至 8 位元組。類型 0 為最後一個。
        end = p + p[ 0 ] / 4;
        for( p += 2 ; (p < end) && p[ 0 ] ; p += ((p[ 1 ] + 7) & ~7u) / 4 ) {

            if( p[ 0 ] == 1 ) {

                cmdline = (const char *)&p[ 2 ];
            }
            else if( (p[ 0 ] == 3) && !mod ) {

                mod = &p[ 2 ];
            }
        }
    }

    if( mod ) {

        module = (char *)mod[ 0 ];
        module_len = mod[ 1 ] - mod[ 0 ];
    }
}


/*
 * There is nothing to return to
 * 沒有可以返回的地方
 */

/*
 * Restarts the computer.
 * 重新啟動電腦。
 */
static void __attribute__(( noreturn )) reboot( void ) {

    static const struct { uint16_t limit; uint32_t base; } __attribute__(( packed )) no_idt = { 0, 0 };
    int i;

    // Three ways, from the cleanest to the crudest: the reset register of the chipset,
    // 依序嘗試三種方式，由最正規到最粗暴：先是晶片組的重置暫存器，
    x86_outb( 0x02, RESET_PORT );
    x86_outb( 0x06, RESET_PORT );
    for( i = 0 ; i < 50 ; i++ ) {

        sys_idle();
    }

    // then the reset line of the keyboard controller,
    // 接著是鍵盤控制器的重置線路，
    x86_outb( KBD_CMD_RESET, KBD_STATUS );
    for( i = 0 ; i < 50 ; i++ ) {

        sys_idle();
    }

    // and at last an exception without any handler:
    // 最後是引發一個沒有任何處理程式的例外：
    // Triple fault
    // triple fault，強制 CPU 重置
    __asm__ __volatile__( "lidt %0\n\tint3" : : "m"( no_idt ) );
    for( ; ; ) {

    }
}


/*
 * Called by start.S with what the loader passed in EAX and EBX.
 * 由 start.S 呼叫，傳入載入程式放在 EAX 與 EBX 的值。
 */
void multiboot_main( uint32_t magic, uint32_t info ) {

    read_info( magic, info );
    paging_open();
    x86_find_ecam( 0 );

    con_open();
    serial_open( cmdline );
    dfdk_run( "", DFDK_MAX_PCIBUS - 1 );
    serial_close();
    reboot();
}
