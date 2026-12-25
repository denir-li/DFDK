/*
 * LFDK - Linux Firmware Debug Kit
 * File: hal.h
 *
 * Copyright (C) 2006 - 2010 Merck Hung <merckhung@gmail.com>
 * Copyright (C) 2015 - 2026 Denir Li <denir.li@gmail.com>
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
 * lfdk.h, so that it also builds as a UEFI application.
 *
 * Functions returning int return 0 on success. A failing hardware access
 * ends the program with hal_error() as the message.
 */
#ifndef LFDK_HAL_H
#define LFDK_HAL_H

#include <stddef.h>
#include <stdint.h>

#define HAL_PAGE_SIZE   256


/* Optional abilities, valid after the platform has been opened */
#define HAL_CAP_PCIEXT  0x01    /* PCIe 4KB configuration space */
#define HAL_CAP_MEM64   0x02    /* physical addresses above 4GB */
unsigned int hal_caps( void );
const char *hal_error( void );

/*
 * An access that the system refuses does not end the program: reads give
 * 0xFF, writes do nothing, and this returns the reason once (else NULL).
 */
const char *hal_notice( void );


/* PCI configuration space, reg is 0 - 4095. page selects 256 bytes. */
int hal_pci_read16( int bus, int dev, int fun, int reg, uint16_t *value );
int hal_pci_write8( int bus, int dev, int fun, int reg, uint8_t value );
int hal_pci_read_page( int bus, int dev, int fun, int page, uint8_t *buf );


/* Physical memory, I/O ports, CMOS. Unreadable bytes read as 0xFF. */
int hal_mem_write8( uint64_t addr, uint8_t value );
int hal_mem_read_page( uint64_t addr, uint8_t *buf );
int hal_io_write8( uint16_t port, uint8_t value );
int hal_io_read_page( uint16_t port, uint8_t *buf );
int hal_cmos_write8( uint8_t idx, uint8_t value );
int hal_cmos_read_page( uint8_t *buf );


/*
 * Screen: 80x25 characters. attr is a PC text attribute byte. The shared
 * code only sends what changed, then calls con_present().
 */
void con_draw( int row, int col, unsigned char attr, const char *text, int len );
void con_present( void );

/* Next key without waiting: a character, one of the below, or KEY_NONE */
enum {

    HKEY_NONE = 0,
    HKEY_ENTER = 0x0a,
    HKEY_UP = 0x100,
    HKEY_DOWN,
    HKEY_LEFT,
    HKEY_RIGHT,
    HKEY_PGUP,
    HKEY_PGDN
};
int con_getkey( void );


/* Local time of day, and a short sleep between two screen updates */
void sys_time( int *hour, int *min, int *sec );
void sys_idle( void );

/* Whole file in memory, or NULL. Kept until the program ends. */
char *sys_load_file( const char *path, size_t *len );

#endif
