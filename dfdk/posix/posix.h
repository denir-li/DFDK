/*
 * DFDK - Denir Firmware Debug Kit
 * File: posix/posix.h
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
 * What a POSIX platform gives to curses.c, on top of hal.h
 * POSIX 平台在 hal.h 之外，另外提供給 curses.c 的介面
 */
#ifndef DFDK_POSIX_H
#define DFDK_POSIX_H

extern const char *platform_error;          /* returned by hal_error() / 由 hal_error() 傳回 */
extern const char *platform_device;         /* -d option, NULL if unused / -d 選項，未使用則為 NULL */
extern const char *const platform_pciids[]; /* tried in order, ends in NULL / 依序嘗試，以 NULL 結尾 */

/*
 * Nonzero if the hardware cannot be accessed, after saying why on stderr
 * 無法存取硬體時，先在 stderr 說明原因，再傳回非零
 */
int platform_open( const char *device );
void platform_close( void );

/*
 * Sets platform_error from errno, returns 1
 * 依 errno 設定 platform_error，傳回 1
 */
int posix_fail( void );

/*
 * Makes sure that ncurses knows the terminal, terms.c
 * 確保 ncurses 認得終端機，請見 terms.c
 */
void posix_find_terminal( void );

/*
 * For hal_notice(). The first one of a screen update is shown.
 * 供 hal_notice() 使用。每次畫面更新只顯示第一則。
 */
void posix_notice( const char *text );
#define POSIX_DENIED    "denied by the kernel (lockdown / Secure Boot?)"

#endif
