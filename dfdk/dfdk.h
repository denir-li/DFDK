/*
 * DFDK - Denir Firmware Debug Kit
 * File: dfdk.h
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
 * Everything that the shared files offer each other. hal.h has what they need
 * from the platform.
 *
 * 共用程式檔案之間彼此提供的介面。需要由平台提供的部分則在 hal.h。
 */
#ifndef DFDK_H
#define DFDK_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#define DFDK_VERSION            "0.9.0"
#define DFDK_PROGNAME           "dfdk"
#define DFDK_VERTEXT            DFDK_PROGNAME" version "DFDK_VERSION", Denir Firmware Debug Kit"
#define DFDK_COPYRIGHT          "Copyright (C) 2006 - 2010, Merck Hung <merckhung@gmail.com>\n" \
                                "Copyright (C) 2015 - 2026, Denir Li <denir-li@users.noreply.github.com>\n"
#define DFDK_MAX_PCIDEV         1024
#define DFDK_MAX_PCIBUS         256
#define DFDK_MAX_PCINAME        75
#define DFDK_BYTE_PER_LINE      16


/*
 * PC text attributes: background << 4 | foreground
 * PC 文字模式屬性：背景 << 4 | 前景
 */
enum {

    WHITE_RED       = 0x4f,
    WHITE_BLUE      = 0x1f,
    BLACK_WHITE     = 0x70,
    CYAN_BLUE       = 0x1b,
    RED_BLUE        = 0x1c,
    YELLOW_BLUE     = 0x1e,
    BLACK_GREEN     = 0x20,
    BLACK_YELLOW    = 0x60,
    YELLOW_RED      = 0x4e,
    YELLOW_BLACK    = 0x0e,
    CHANGED         = 0x5f      /* differs from a saved file / 與存檔內容不同 */
};


typedef struct {

    uint16_t    venid;
    uint16_t    devid;
    uint8_t     bus;
    uint8_t     dev;
    uint8_t     fun;
    uint8_t     pcie;
    uint8_t     changed;
    char        ventxt[ DFDK_MAX_PCINAME + 1 ];
    char        devtxt[ DFDK_MAX_PCINAME + 1 ];

} PCIData;


/*
 * tui.c: 80x25 cell buffer. Text is clipped at the right border.
 * tui.c：80x25 的字元緩衝區。文字超出右邊界會被截掉。
 */
#define TUI_ROWS    25
#define TUI_COLS    80
void tui_clear( int row, int col, int height, int width, unsigned char attr );
int  tui_text( int row, int col, unsigned char attr, const char *text );
int  tui_textn( int row, int col, unsigned char attr, const char *text, int max );
int  tui_hex( int row, int col, unsigned char attr, uint64_t value, int digits );
int  tui_dec2( int row, int col, unsigned char attr, int value );
int  tui_dec( int row, int col, unsigned char attr, int value );
void tui_flush( void );

char *text_add( char *to, const char *text );
char *text_dec( char *to, int value );
char *text_hex( char *to, uint64_t value, int digits );
int  text_length( const char *text );
int  same_bytes( const void *a, const void *b, int len );

void list_move( int key, int count, int rows, int *top, int *bar );
void list_goto( int at, int count, int rows, int *top, int *bar );


/*
 * hexview.c: 16x16 byte editor shared by all spaces
 * hexview.c：各個空間共用的 16x16 位元組編輯器
 */
typedef struct {

    int             row;        /* cursor / 游標位置 */
    int             col;
    int             width;      /* bytes per value: 1, 2, 4 / 每個值的位元組數：1、2、4 */
    int             input;      /* digits typed of a new value / 新值已輸入的位數 */
    uint32_t        value;      /* that value / 輸入中的值 */

} HexEdit;

extern HexEdit hex_edit;

int  hex_digit( int key );                  /* 0 - 15, or -1 / 0 - 15，不是十六進位數字則為 -1 */
int  hex_blink( void );                     /* attribute for input / 輸入中的顯示屬性 */
int  hex_cursor( void );                    /* offset in the page / 在頁內的偏移 */
void hex_next_width( void );
void hex_width( int bytes_only );           /* call before the others / 須先於其他函式呼叫 */
int  hex_key( int key );                    /* 1: write hex_edit.value / 傳回 1：寫入 hex_edit.value */
int  hex_address( int key, uint64_t *addr, int *input );
void hex_offsets( int base, int first );
void hex_bytes( const uint8_t *buf, const uint8_t *old );   /* old may be NULL / old 可為 NULL */
void hex_ascii( const uint8_t *buf );


/*
 * embed.c
 * embed.c：內建的 pci.ids
 */
extern const char embed_pciids[], embed_pciids_end[];


/*
 * pciids.c
 * pciids.c：PCI ID 名稱資料庫
 */
void pciids_lookup( const char *text, size_t len, PCIData *list, int count );
int  pciids_name( char *to, int size, const char *key1, const char *key2, const char *key3 );


/*
 * format.c: %c %s %d %u %x %g with width, 0, # and the sizes h, l, ll
 * format.c：支援 %c %s %d %u %x %g，可搭配寬度、0、#，以及 h、l、ll 長度
 */
#if defined( __clang__ )
#define CHECKED( f, a )     __attribute__(( format( printf, f, a ) ))
#else
#define CHECKED( f, a )     __attribute__(( format( gnu_printf, f, a ) ))
#endif
uint32_t text_format( char *to, uint32_t len, uint32_t max, const char *f, va_list args );
CHECKED( 3, 4 ) int print_to( char *to, uint32_t max, const char *f, ... );


/*
 * pcitext.c: as lspci -vvv shows a device. Lines end with \n.
 *
 * pcitext.c：以 lspci -vvv 的格式描述裝置。每行以
 *  結尾。
 */
#define TEXT_SIZE   0x10000
const char *pci_text( int bus, int dev, int fun, const uint8_t *config, int len );


/*
 * A part of one of the spaces, see snapshot.c
 * 某個空間中的一段範圍，請見 snapshot.c
 */
typedef struct {

    int         space;
    int         bus, dev, fun;
    uint64_t    start;
    uint32_t    len;

} SnapRegion;


/*
 * screen_text.c: the same on the screen. Nonzero if the HAL failed.
 * screen_text.c：將上述文字顯示在畫面上。HAL 失敗時傳回非零。
 */
void text_enter( void );
int  text_due( void );
void text_set( const char *new_text );
void text_show( int key, const char *hint );
void text_other( int key, const char *hint, const char *file );
int  text_screen( int bus, int dev, int fun, int len, int key );
void text_file_name( const SnapRegion *r, char *name );
void text_read( uint32_t off, uint8_t *to );
int  text_find( void );


/*
 * screen_pci.c, screen_mem.c: draw one frame, nonzero if the HAL failed
 * screen_pci.c、screen_mem.c：繪製一次畫面，HAL 失敗時傳回非零
 */
extern int pci_show_device;
int pci_scan( int maxbus );
void pci_names( const char *path );
int pci_screen( int key );
int pci_offset( void );                     /* of the cursor / 游標所在的偏移 */
void pci_goto( int page );
void pci_mark( int i, int changed );
int pci_find( void );

void mem_goto( uint64_t addr );
void io_goto( uint16_t port );
void mem_leave( void );
void mem_enter( void );
int mem_screen( int key );
void io_enter( void );
int io_screen( int key );
int cmos_screen( int key );


/*
 * screen_msr.c
 * screen_msr.c：MSR 畫面
 */
void msr_enter( void );
void msr_leave( void );
int msr_screen( int key );
void msr_file_name( char *name );
void msr_save( const char *name );
void msr_compare( const char *name );
void msr_next( void );
int msr_find( void );


/*
 * screen_table.c: nonzero from table_screen() means go to the memory screen
 * screen_table.c：table_screen() 傳回非零表示要切換到記憶體畫面
 */
void table_enter( void );
int table_screen( int key );
int table_find( void );
uint64_t table_address( const char *name );  /* of an ACPI table, or 0 / 某個 ACPI 表格的位址，沒有則為 0 */


/*
 * snapshot.c: saving and comparing
 * snapshot.c：存檔與比較
 */
enum {

    SNAP_NONE,
    SNAP_PCI_LIST,
    SNAP_PCI,
    SNAP_MEM,
    SNAP_IO,
    SNAP_CMOS,
    SNAP_MSR,
    SNAP_BUFFER,
    SNAP_VAR_LIST,
    SNAP_TABLES,
    SNAP_TEXT,
    SNAP_INDEX
};

int  pci_region( int i, SnapRegion *r );    /* 0 after the last device / 超過最後一個裝置時傳回 0 */
void snap_view( int space, int bus, int dev, int fun, uint64_t start, uint32_t len );
const uint8_t *snap_old( int space, int bus, int dev, int fun, uint64_t addr, const uint8_t *now );
void snap_draw( const uint8_t *was, const uint8_t *now );
void snap_device( void );
int  snap_asking( void );
void snap_answer( int key );
void snap_key( int key );
int  snap_space( void );
void snap_find( const uint8_t *bytes, int n, int any_case );


/*
 * buffer.c: data that was read as a whole
 * buffer.c：一次整個讀入的資料
 */
#define BUF_SIZE    0x10000
extern uint8_t buf_data[ BUF_SIZE ];
void buf_open( int new_id, uint32_t len, const char *new_title, const char *file_name );
void buf_file_name( char *name );
void buf_region( SnapRegion *r );
void buf_read( uint32_t off, uint8_t *to );
uint32_t buf_offset( void );
void buf_goto( uint32_t off );
int  buf_screen( int key );


/*
 * screen_var.c, screen_smbus.c
 * screen_var.c、screen_smbus.c：UEFI 變數與 SMBus 畫面
 */
void var_enter( void );
void var_screen( int key );
int  var_region( int i, SnapRegion *r );
void var_mark( int i, int mark );
int  var_find( void );
void smbus_enter( void );
void smbus_screen( int key );


/*
 * screen_chip.c: Super I/O and other chips behind an index and a data port
 * screen_chip.c：Super I/O，以及其他透過 index/data port 存取的晶片
 */
void chip_enter( void );
void chip_leave( void );
void chip_screen( int in );
int  index_read_page( uint16_t at, int device, uint8_t *buf );
void index_file_name( const SnapRegion *r, char *name );


/*
 * tco.c
 * tco.c：Intel TCO 看門狗
 */
void tco_screen( int key );


/*
 * find.c. The *_find functions return nonzero if they moved to a match.
 * find.c：各個 *_find 函式若移動到符合的項目則傳回非零。
 */
int  find_in( const char *text );
int  find_asking( void );
void find_answer( int key );
void find_key( int key );
void find_draw( void );


/*
 * dfdk.c: the whole program. The platform must be open, and closes itself
 * afterwards. Returns nonzero if a hardware access failed.
 *
 * dfdk.c：整個程式。平台必須已經開啟，並在事後自行關閉。硬體存取失敗時傳回非
 * 零。
 */
int dfdk_run( const char *pciids, int maxbus );

/*
 * Shown until the next key. The text has to stay where it is.
 * 顯示到下一次按鍵為止。傳入的字串必須持續有效。
 */
void dfdk_message( const char *text );

#endif
