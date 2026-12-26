/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/main.c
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
/*
 * Started by a Multiboot loader on a PC with a BIOS. No OS, no BIOS calls:
 * text mode memory, keyboard controller, serial port and real time clock are
 * used directly.
 */
#include <cpuid.h>

#include "../hal.h"
#include "../dfdk.h"
#include "../x86/x86.h"
#include "serial.h"


#define MB1_LOADED      0x2badb002      /* in EAX */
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
#define KBD_AUX         0x20            /* the byte is from the mouse */

#define PORT_B          0x61
#define PORT_B_REFRESH  0x10            /* toggles every 15us */

#define RTC_ADDR_PORT   0x70
#define RTC_DATA_PORT   0x71

#define RESET_PORT      0xcf9

/* Page table entries */
#define PTE_PRESENT     0x01
#define PTE_WRITE       0x02
#define PTE_UNCACHED    0x18
#define PTE_LARGE       0x80
#define LARGE_PAGE      0x200000
#define CPUID_PAE       0x40            /* leaf 1, EDX */

/* The last large page below 4GB is the window to physical memory */
#define WINDOW          0xffe00000u


void multiboot_main( uint32_t magic, uint32_t info );


/* gcc may emit calls to these */
void *memset( void *to, int value, size_t len ) {

    unsigned char *p = to;

    while( len-- ) {

        *p++ = value;
    }
    return to;
}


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
 */
static uint64_t page_dir[ 4 ][ 512 ] __attribute__(( aligned( 4096 ) ));
static uint64_t page_dir_ptr[ 4 ] __attribute__(( aligned( 32 ) ));
static uint64_t phys_limit = 0x100000000ull;    /* first unreachable address */
static int paging;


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

    for( i = 0 ; i < (4 * 512) ; i++ ) {

        page_dir[ i / 512 ][ i % 512 ] = ((uint64_t)i * LARGE_PAGE) | PTE_LARGE | PTE_WRITE | PTE_PRESENT;
    }
    for( i = 0 ; i < 4 ; i++ ) {

        page_dir_ptr[ i ] = (uint32_t)page_dir[ i ] | PTE_PRESENT;
    }

    __asm__ __volatile__( "movl %%cr4, %0\n\torl $0x20, %0\n\tmovl %0, %%cr4" : "=r"( reg ) );
    __asm__ __volatile__( "movl %0, %%cr3" : : "r"( page_dir_ptr ) : "memory" );
    __asm__ __volatile__( "movl %%cr0, %0\n\torl $0x80000000, %0\n\tmovl %0, %%cr0\n\tjmp 1f\n1:"
                        : "=r"( reg ) : : "memory" );
    paging = 1;
}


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


uint32_t phys_read( uint64_t addr, int size ) {

    volatile uint8_t *p = map( addr );

    return p ? x86_peek( p, size ) : 0xffffffff;
}


void phys_write( uint64_t addr, uint32_t value, int size ) {

    volatile uint8_t *p = map( addr );

    if( p ) {

        x86_poke( p, value, size );
    }
}


unsigned int hal_caps( void ) {

    return HAL_CAP_MSR | (paging ? HAL_CAP_MEM64 : 0) | (x86_has_ecam() ? HAL_CAP_PCIEXT : 0);
}


/*
 * Screen: 80x25 text mode, as set up by the loader
 */
static void con_open( void ) {

    x86_outb( CRTC_CURSOR, CRTC_INDEX );
    x86_outb( CURSOR_OFF, CRTC_DATA );
}


void con_draw( int row, int col, unsigned char attr, const char *text, int len ) {

    volatile uint16_t *cell = (volatile uint16_t *)TEXT_VRAM + row * TUI_COLS + col;

    serial_draw( row, col, attr, text, len );
    while( len-- > 0 ) {

        *cell++ = (attr << 8) | (unsigned char)*text++;
    }
}


void con_present( void ) {

    serial_send();
}


/*
 * Keyboard: scan code set 1, which the controller translates to. A USB
 * keyboard needs the legacy support of the BIOS.
 */
static int kbd_getkey( void ) {

    static const char plain[] = "\0\033""1234567890\0\0\b\0qwertyuiop[]\n\0asdfghjkl;'\0\0\\zxcvbnm,./\0\0\0 ";
    static int extended;
    uint8_t status = x86_inb( KBD_STATUS );
    uint8_t code;
    int was_extended;

    // All ones: there is no controller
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
 */
static int keys[ 16 ];
static unsigned int key_in, key_out;


static void poll_keys( void ) {

    int key;

    if( ((key = kbd_getkey()) || (key = serial_getkey())) && ((key_in - key_out) < 16) ) {

        keys[ key_in++ % 16 ] = key;
    }
}


int con_getkey( void ) {

    poll_keys();
    return (key_in != key_out) ? keys[ key_out++ % 16 ] : HKEY_NONE;
}


/*
 * I/O ports
 */
int hal_io_write( uint16_t port, uint32_t value, int size ) {

    x86_out( value, port, size );
    return 0;
}


int hal_io_read( uint16_t port, uint32_t *value, int size ) {

    *value = x86_in( port, size );
    return 0;
}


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
 */
static uint8_t rtc_read( uint8_t idx ) {

    x86_outb( idx, RTC_ADDR_PORT );
    return x86_inb( RTC_DATA_PORT );
}


static int rtc_value( uint8_t value, int binary ) {

    return binary ? value : (value >> 4) * 10 + (value & 0x0f);
}


void sys_time( int *hour, int *min, int *sec ) {

    static int h, m, s;
    uint8_t mode, raw;

    // Keep the last time while the clock is being updated
    if( !(rtc_read( 0x0a ) & 0x80) ) {

        mode = rtc_read( 0x0b );
        s = rtc_value( rtc_read( 0x00 ), mode & 0x04 );
        m = rtc_value( rtc_read( 0x02 ), mode & 0x04 );
        raw = rtc_read( 0x04 );
        h = rtc_value( raw & 0x7f, mode & 0x04 );
        if( !(mode & 0x02) ) {

            // 12-hour clock, bit 7 is PM
            h = (h % 12) + ((raw & 0x80) ? 12 : 0);
        }
    }

    *hour = h;
    *min = m;
    *sec = s;
}


/* About 1ms. Bounded, in case the refresh bit is not implemented. */
void sys_idle( void ) {

    uint8_t now, last = x86_inb( PORT_B ) & PORT_B_REFRESH;
    int toggles = 0, tries;

    for( tries = 0 ; (toggles < 66) && (tries < 10000) ; tries++ ) {

        now = x86_inb( PORT_B ) & PORT_B_REFRESH;
        toggles += (now != last);
        last = now;
        serial_send();
    }
}


/* The first module that the loader was told to load */
static char *module;
static size_t module_len;
static const char *cmdline = "";


char *sys_load_file( const char *path, size_t *len ) {

    (void)path;
    *len = module_len;
    return module;
}


int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len ) {

    (void)path;
    (void)off;
    (void)buf;
    (void)len;
    return 1;
}


long sys_read_file( const char *path, uint32_t off, void *buf, size_t len ) {

    (void)path;
    (void)off;
    (void)buf;
    (void)len;
    return -1;
}


void hal_firmware( uint64_t *rsdp, uint64_t *smbios ) {

    (void)rsdp;
    (void)smbios;
}


static void read_info( uint32_t magic, uint32_t info ) {

    const uint32_t *p = (const uint32_t *)info;
    const uint32_t *end, *mod = NULL;

    if( magic == MB1_LOADED ) {

        // Flags bit 2: command line, bit 3: modules
        if( p[ 0 ] & 0x04 ) {

            cmdline = (const char *)p[ 4 ];
        }
        if( (p[ 0 ] & 0x08) && p[ 5 ] ) {

            mod = (const uint32_t *)p[ 6 ];
        }
    }
    else if( magic == MB2_LOADED ) {

        // Tags of type and size, padded to 8 bytes. Type 0 is the last.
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


/* There is nothing to return to */
static void __attribute__(( noreturn )) reboot( void ) {

    static const struct { uint16_t limit; uint32_t base; } __attribute__(( packed )) no_idt = { 0, 0 };
    int i;

    x86_outb( 0x02, RESET_PORT );
    x86_outb( 0x06, RESET_PORT );
    for( i = 0 ; i < 50 ; i++ ) {

        sys_idle();
    }

    x86_outb( KBD_CMD_RESET, KBD_STATUS );
    for( i = 0 ; i < 50 ; i++ ) {

        sys_idle();
    }

    // Triple fault
    __asm__ __volatile__( "lidt %0\n\tint3" : : "m"( no_idt ) );
    for( ; ; ) {

    }
}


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
