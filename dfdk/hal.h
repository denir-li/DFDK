/*
 * DFDK - Denir Firmware Debug Kit
 * File: hal.h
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
 * Everything the shared code needs from a platform. The shared code is
 * freestanding: it uses no libc function that is not declared here or in
 * dfdk.h, so that it also builds as a UEFI application.
 *
 * Functions returning int return 0 on success. A failing hardware access
 * ends the program with hal_error() as the message.
 *
 * 共用程式碼需要平台提供的所有功能。共用程式碼為 freestanding：除了此處與
 * dfdk.h 宣告的函式外，不使用任何 libc 函式，因此也能編譯成 UEFI 應用程式。
 *
 * 傳回 int 的函式以 0 表示成功。硬體存取失敗會結束程式，並以 hal_error() 作為
 * 訊息。
 */
#ifndef DFDK_HAL_H
#define DFDK_HAL_H

#include <stddef.h>
#include <stdint.h>

#define HAL_PAGE_SIZE   256


/*
 * Optional abilities, valid after the platform has been opened
 * 選用能力，平台開啟後才有效
 */
#define HAL_CAP_PCIEXT  0x01    /* PCIe 4KB configuration space / PCIe 4KB 組態空間 */
#define HAL_CAP_MEM64   0x02    /* physical addresses above 4GB / 4GB 以上的實體位址 */
#define HAL_CAP_MSR     0x04    /* model specific registers / MSR（model specific register） */
#define HAL_CAP_VARS    0x08    /* UEFI variables / UEFI 變數 */
unsigned int hal_caps( void );
const char *hal_error( void );

/*
 * An access that the system refuses does not end the program: reads give
 * 0xFF, writes do nothing, and this returns the reason once (else NULL).
 *
 * 被系統拒絕的存取不會結束程式：讀取得到 0xFF，寫入沒有作用，而此函式會傳回原
 * 因一次（之後為 NULL）。
 */
const char *hal_notice( void );


/*
 * size is the width of one access in bytes: 1, 2 or 4. Addresses are aligned
 * to it, also those of pages, and exactly that width has to be used. Many
 * MMIO registers do not work with any other.
 *
 * A page is HAL_PAGE_SIZE bytes. Unreadable bytes read as 0xFF.
 *
 * size 是單次存取的寬度（位元組）：1、2 或 4。位址（包含頁的位址）會依此對齊，
 * 且必須剛好使用該寬度，因為許多 MMIO 暫存器不接受其他寬度。
 *
 * 一頁為 HAL_PAGE_SIZE 位元組。無法讀取的位元組為 0xFF。
 */

/*
 * PCI configuration space, reg is 0 - 4095. Pages are read 32 bits at a time.
 * PCI 組態空間，reg 為 0 - 4095。整頁讀取時每次 32 位元。
 */
int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value );
int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size );
int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf );


/*
 * Physical memory, I/O ports, CMOS
 * 實體記憶體、I/O port、CMOS
 */
int hal_mem_write( uint64_t addr, uint32_t value, int size );
int hal_mem_read_page( uint64_t addr, uint8_t *buf, int size );
int hal_io_write( uint16_t port, uint32_t value, int size );
int hal_io_read_page( uint16_t port, uint8_t *buf, int size );
int hal_io_read( uint16_t port, uint32_t *value, int size );
int hal_cmos_write8( uint8_t idx, uint8_t value );
int hal_cmos_read_page( uint8_t *buf );


/*
 * MSRs of one CPU, counted from 0. Returns nonzero if the CPU or the system
 * refuses it, which does not end the program. Most numbers do not exist.
 *
 * 某個 CPU 的 MSR，CPU 從 0 起算。CPU 或系統拒絕時傳回非零，但不會結束程式。大
 * 多數編號的 MSR 並不存在。
 */
int hal_cpu_count( void );
int hal_msr_read( int cpu, uint32_t idx, uint64_t *value );
int hal_msr_write( int cpu, uint32_t idx, uint64_t value );


/*
 * Physical addresses of the ACPI RSDP and the SMBIOS entry point, left alone
 * if the system does not tell. Then the BIOS area is searched.
 *
 * ACPI RSDP 與 SMBIOS 進入點的實體位址。系統沒有提供時維持原值，之後會改為搜尋
 * BIOS 區域。
 */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios );


/*
 * UEFI variables. There is deliberately no function to write them.
 *
 * hal_var_next() gives one after the other, starting again if first is set.
 * Returns nonzero after the last. hal_var_read() returns the number of bytes,
 * at most max, negative if it failed.
 *
 * UEFI 變數。刻意不提供寫入的函式。
 *
 * hal_var_next() 逐一傳回變數，first 不為 0 時從頭開始，超過最後一個時傳回非
 * 零。hal_var_read() 傳回位元組數，最多 max，失敗時為負值。
 */
#define HAL_VAR_NAME    128

typedef struct {

    uint16_t    name[ HAL_VAR_NAME ];       /* ends with 0 / 以 0 結尾 */
    uint8_t     guid[ 16 ];

} HalVar;

int hal_var_next( HalVar *v, int first );
long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max );


/*
 * Little endian values in a page
 * 頁內的 little endian 數值
 */
static inline uint32_t hal_get( const uint8_t *buf, int size ) {

    uint32_t value = 0;

    while( size-- ) {

        value = (value << 8) | buf[ size ];
    }
    return value;
}

/*
 * The opposite: stores the low size bytes of a value.
 * 反向操作：存入數值的低 size 個位元組。
 */
static inline void hal_put( uint8_t *buf, uint32_t value, int size ) {

    while( size-- ) {

        *buf++ = value;
        value >>= 8;
    }
}


/*
 * One port with a byte access. FF if it cannot be read.
 * 以 byte 存取讀取一個埠。無法讀取時為 FF。
 */
static inline int hal_io_read8( uint16_t port, uint8_t *value ) {

    uint32_t wide = 0xff;
    int failed = hal_io_read( port, &wide, 1 );

    *value = wide;
    return failed;
}


/*
 * Screen: 80x25 characters. attr is a PC text attribute byte. The shared
 * code only sends what changed, then calls con_present().
 *
 * 螢幕：80x25 字元。attr 為 PC 文字模式的屬性位元組。共用程式碼只送出有變動的
 * 部分，最後呼叫 con_present()。
 */
void con_draw( int row, int col, unsigned char attr, const char *text, int len );
void con_present( void );

/*
 * Next key without waiting: a character, one of the below, or HKEY_NONE
 * 取得下一個按鍵但不等待：一般字元、下列其中之一，或 HKEY_NONE
 */
enum {

    HKEY_NONE = 0,
    HKEY_BACKSPACE = 0x08,
    HKEY_ENTER = 0x0a,
    HKEY_ESC = 0x1b,
    HKEY_UP = 0x100,
    HKEY_DOWN,
    HKEY_LEFT,
    HKEY_RIGHT,
    HKEY_PGUP,
    HKEY_PGDN,
    HKEY_F7
};
int con_getkey( void );


/*
 * Local time of day, and a short sleep between two screen updates
 * 目前的本地時間，以及兩次畫面更新之間的短暫休眠
 */
void sys_time( int *hour, int *min, int *sec );
void sys_idle( void );

/*
 * Whole file in memory, or NULL. Kept until the program ends.
 * 將整個檔案讀入記憶體，失敗為 NULL。資料保留到程式結束。
 */
char *sys_load_file( const char *path, size_t *len );

/*
 * Parts of a file. Writing at 0 starts a new one, writing goes on where the
 * last part ended. Returns nonzero if it failed. Reading returns the number of
 * bytes, which is less at the end of the file, or a negative one without a file.
 *
 * 檔案的一部分。從 0 寫入會建立新檔，之後的寫入接續上一次的結尾，失敗時傳回非
 * 零。讀取會傳回位元組數，到檔案結尾時會較少；沒有檔案時為負值。
 */
int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len );
long sys_read_file( const char *path, uint32_t off, void *buf, size_t len );

#endif
