/*
 * DFDK - Denir Firmware Debug Kit
 * File: posix/posix.h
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
/* What a POSIX platform gives to curses.c, on top of hal.h */
#ifndef DFDK_POSIX_H
#define DFDK_POSIX_H

extern const char *platform_error;          /* returned by hal_error()     */
extern const char *platform_device;         /* -d option, NULL if unused   */
extern const char *const platform_pciids[]; /* tried in order, ends in NULL */

/* Nonzero if the hardware cannot be accessed, after saying why on stderr */
int platform_open( const char *device );
void platform_close( void );

/* Sets platform_error from errno, returns 1 */
int posix_fail( void );

/* Makes sure that ncurses knows the terminal, terms.c */
void posix_find_terminal( void );

/* For hal_notice(). The first one of a screen update is shown. */
void posix_notice( const char *text );
#define POSIX_DENIED    "denied by the kernel (lockdown / Secure Boot?)"

#endif
