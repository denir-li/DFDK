/*
 * DFDK - Denir Firmware Debug Kit
 * File: dfdk.h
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
#ifndef DFDK_H
#define DFDK_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#define DFDK_VERSION            "0.9.0"
#define DFDK_PROGNAME           "dfdk"
#define DFDK_VERTEXT            DFDK_PROGNAME" version "DFDK_VERSION", Denir Firmware Debug Kit"
#define DFDK_COPYRIGHT          "Copyright (C) 2006 - 2010, Merck Hung <merckhung@gmail.com>\n" \
                                "Copyright (C) 2015 - 2026, Denir Li <denir.li@gmail.com>\n"
#define DFDK_MAX_PCIDEV         1024
#define DFDK_MAX_PCIBUS         256
#define DFDK_MAX_PCINAME        75
#define DFDK_BYTE_PER_LINE      16


/* PC text attributes: background << 4 | foreground */
enum {

    WHITE_RED       = 0x4f,
    WHITE_BLUE      = 0x1f,
    BLACK_WHITE     = 0x78,
    CYAN_BLUE       = 0x1b,
    RED_BLUE        = 0x1c,
    YELLOW_BLUE     = 0x1e,
    BLACK_GREEN     = 0x28,
    BLACK_YELLOW    = 0x68,
    YELLOW_RED      = 0x4e,
    YELLOW_BLACK    = 0x0e,
    CHANGED         = 0x5f      /* differs from a saved file */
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


/* tui.c: 80x25 cell buffer. Text is clipped at the right border. */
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


/* hexview.c: 16x16 byte editor shared by all four spaces */
typedef struct {

    int             row;        /* cursor                       */
    int             col;
    int             width;      /* bytes per value: 1, 2, 4     */
    int             input;      /* digits typed of a new value  */
    uint32_t        value;      /* that value                   */

} HexEdit;

extern HexEdit hex_edit;

int  hex_digit( int key );                  /* 0 - 15, or -1            */
int  hex_blink( void );                     /* attribute for input      */
int  hex_cursor( void );                    /* offset in the page       */
void hex_next_width( void );
void hex_width( int bytes_only );           /* call before the others   */
int  hex_key( int key );                    /* 1: write hex_edit.value  */
int  hex_address( int key, uint64_t *addr, int *input );
void hex_offsets( int base, int first );
void hex_bytes( const uint8_t *buf, const uint8_t *old );   /* old may be NULL */
void hex_ascii( const uint8_t *buf );


/* embed.c */
extern const char embed_pciids[], embed_pciids_end[];


/* pciids.c */
void pciids_lookup( const char *text, size_t len, PCIData *list, int count );
int  pciids_name( char *to, int size, const char *key1, const char *key2, const char *key3 );


/*
 * format.c: %c %s %d %u %x %g with width, 0, # and the sizes h, l, ll
 */
#if defined( __clang__ )
#define CHECKED( f, a )     __attribute__(( format( printf, f, a ) ))
#else
#define CHECKED( f, a )     __attribute__(( format( gnu_printf, f, a ) ))
#endif
uint32_t text_format( char *to, uint32_t len, uint32_t max, const char *f, va_list args );
CHECKED( 3, 4 ) int print_to( char *to, uint32_t max, const char *f, ... );


/* pcitext.c: as lspci -vvv shows a device. Lines end with \n. */
#define TEXT_SIZE   0x10000
const char *pci_text( int bus, int dev, int fun, const uint8_t *config, int len );


/* A part of one of the spaces, see snapshot.c */
typedef struct {

    int         space;
    int         bus, dev, fun;
    uint64_t    start;
    uint32_t    len;

} SnapRegion;


/* screen_text.c: the same on the screen. Nonzero if the HAL failed. */
void text_enter( void );
int  text_due( void );
void text_set( const char *new_text );
void text_show( int key, const char *hint );
void text_other( int key, const char *hint, const char *file );
int  text_screen( int bus, int dev, int fun, int len, int key );
void text_file_name( const SnapRegion *r, char *name );
void text_read( uint32_t off, uint8_t *to );
int  text_find( void );


/* screen_pci.c, screen_mem.c: draw one frame, nonzero if the HAL failed */
extern int pci_show_device;
int pci_scan( int maxbus );
void pci_names( const char *path );
int pci_screen( int key );
int pci_offset( void );                     /* of the cursor            */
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


/* screen_msr.c */
void msr_enter( void );
void msr_leave( void );
int msr_screen( int key );
void msr_file_name( char *name );
void msr_save( const char *name );
void msr_compare( const char *name );
void msr_next( void );
int msr_find( void );


/* screen_table.c: nonzero from table_screen() means go to the memory screen */
void table_enter( void );
int table_screen( int key );
int table_find( void );
uint64_t table_address( const char *name );  /* of an ACPI table, or 0 */


/* snapshot.c: saving and comparing */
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

int  pci_region( int i, SnapRegion *r );    /* 0 after the last device  */
void snap_view( int space, int bus, int dev, int fun, uint64_t start, uint32_t len );
const uint8_t *snap_old( int space, int bus, int dev, int fun, uint64_t addr, const uint8_t *now );
void snap_draw( const uint8_t *was, const uint8_t *now );
void snap_device( void );
int  snap_asking( void );
void snap_answer( int key );
void snap_key( int key );
int  snap_space( void );
void snap_find( const uint8_t *bytes, int n, int any_case );


/* buffer.c: data that was read as a whole */
#define BUF_SIZE    0x10000
extern uint8_t buf_data[ BUF_SIZE ];
void buf_open( int new_id, uint32_t len, const char *new_title, const char *file_name );
void buf_file_name( char *name );
void buf_region( SnapRegion *r );
void buf_read( uint32_t off, uint8_t *to );
uint32_t buf_offset( void );
void buf_goto( uint32_t off );
int  buf_screen( int key );


/* screen_var.c, screen_smbus.c */
void var_enter( void );
void var_screen( int key );
int  var_region( int i, SnapRegion *r );
void var_mark( int i, int mark );
int  var_find( void );
void smbus_enter( void );
void smbus_screen( int key );


/* screen_chip.c: Super I/O and other chips behind an index and a data port */
void chip_enter( void );
void chip_leave( void );
void chip_screen( int in );
int  index_read_page( uint16_t at, int device, uint8_t *buf );
void index_file_name( const SnapRegion *r, char *name );


/* tco.c */
void tco_screen( int key );


/* find.c. The *_find functions return nonzero if they moved to a match. */
int  find_in( const char *text );
int  find_asking( void );
void find_answer( int key );
void find_key( int key );
void find_draw( void );


/*
 * dfdk.c: the whole program. The platform must be open, and closes itself
 * afterwards. Returns nonzero if a hardware access failed.
 */
int dfdk_run( const char *pciids, int maxbus );

/* Shown until the next key. The text has to stay where it is. */
void dfdk_message( const char *text );

#endif
