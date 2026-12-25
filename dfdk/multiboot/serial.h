/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/serial.h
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
/* Screen and keyboard on a serial port with an ANSI terminal at the other end */
#ifndef DFDK_MULTIBOOT_SERIAL_H
#define DFDK_MULTIBOOT_SERIAL_H

#include <stdint.h>

/*
 * Looks for console=<port>[,<baud>] in the command line. port is ttyS0 to
 * ttyS3 or an I/O address like 0x3f8. Without it, everything here does nothing.
 */
void serial_open( const char *cmdline );

/* Leaves the terminal usable */
void serial_close( void );

/* I/O address in use, or 0 */
uint16_t serial_port( void );

void serial_draw( int row, int col, unsigned char attr, const char *text, int len );

/* Sends what the port takes without waiting. To be called often. */
void serial_send( void );

/* Next key as in con_getkey(), HKEY_NONE if there is none */
int serial_getkey( void );

#endif
