/*
 * DFDK - Denir Firmware Debug Kit
 * File: hal.h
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
 * Everything the shared code needs from a platform. The shared code is
 * freestanding: it uses no libc function that is not declared here or in
 * dfdk.h, so that it also builds as a UEFI application.
 *
 * Functions returning int return 0 on success. A failing hardware access
 * ends the program with hal_error() as the message.
 */
#ifndef DFDK_HAL_H
#define DFDK_HAL_H

#include <stddef.h>
#include <stdint.h>

#define HAL_PAGE_SIZE   256


/* Optional abilities, valid after the platform has been opened */
#define HAL_CAP_PCIEXT  0x01    /* PCIe 4KB configuration space */
#define HAL_CAP_MEM64   0x02    /* physical addresses above 4GB */
#define HAL_CAP_MSR     0x04    /* model specific registers     */
#define HAL_CAP_VARS    0x08    /* UEFI variables               */
unsigned int hal_caps( void );
const char *hal_error( void );

/*
 * An access that the system refuses does not end the program: reads give
 * 0xFF, writes do nothing, and this returns the reason once (else NULL).
 */
const char *hal_notice( void );


/*
 * size is the width of one access in bytes: 1, 2 or 4. Addresses are aligned
 * to it, also those of pages, and exactly that width has to be used. Many
 * MMIO registers do not work with any other.
 *
 * A page is HAL_PAGE_SIZE bytes. Unreadable bytes read as 0xFF.
 */

/* PCI configuration space, reg is 0 - 4095. Pages are read 32 bits at a time. */
int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value );
int hal_pci_write( int bus, int dev, int fun, int reg, uint32_t value, int size );
int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf );


/* Physical memory, I/O ports, CMOS */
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
 */
int hal_cpu_count( void );
int hal_msr_read( int cpu, uint32_t idx, uint64_t *value );
int hal_msr_write( int cpu, uint32_t idx, uint64_t value );


/*
 * Physical addresses of the ACPI RSDP and the SMBIOS entry point, left alone
 * if the system does not tell. Then the BIOS area is searched.
 */
void hal_firmware( uint64_t *rsdp, uint64_t *smbios );


/*
 * UEFI variables. There is deliberately no function to write them.
 *
 * hal_var_next() gives one after the other, starting again if first is set.
 * Returns nonzero after the last. hal_var_read() returns the number of bytes,
 * at most max, negative if it failed.
 */
#define HAL_VAR_NAME    128

typedef struct {

    uint16_t    name[ HAL_VAR_NAME ];       /* ends with 0 */
    uint8_t     guid[ 16 ];

} HalVar;

int hal_var_next( HalVar *v, int first );
long hal_var_read( const HalVar *v, uint32_t *attr, void *buf, size_t max );


/* Little endian values in a page */
static inline uint32_t hal_get( const uint8_t *buf, int size ) {

    uint32_t value = 0;

    while( size-- ) {

        value = (value << 8) | buf[ size ];
    }
    return value;
}

static inline void hal_put( uint8_t *buf, uint32_t value, int size ) {

    while( size-- ) {

        *buf++ = value;
        value >>= 8;
    }
}


static inline int hal_io_read8( uint16_t port, uint8_t *value ) {

    uint32_t wide = 0xff;
    int failed = hal_io_read( port, &wide, 1 );

    *value = wide;
    return failed;
}


/*
 * Screen: 80x25 characters. attr is a PC text attribute byte. The shared
 * code only sends what changed, then calls con_present().
 */
void con_draw( int row, int col, unsigned char attr, const char *text, int len );
void con_present( void );

/* Next key without waiting: a character, one of the below, or KEY_NONE */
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


/* Local time of day, and a short sleep between two screen updates */
void sys_time( int *hour, int *min, int *sec );
void sys_idle( void );

/* Whole file in memory, or NULL. Kept until the program ends. */
char *sys_load_file( const char *path, size_t *len );

/*
 * Parts of a file. Writing at 0 starts a new one, writing goes on where the
 * last part ended. Returns nonzero if it failed. Reading returns the number of
 * bytes, which is less at the end of the file, or a negative one without a file.
 */
int sys_write_file( const char *path, uint32_t off, const void *buf, size_t len );
long sys_read_file( const char *path, uint32_t off, void *buf, size_t len );

#endif
