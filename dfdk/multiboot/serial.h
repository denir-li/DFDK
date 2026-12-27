/*
 * DFDK - Denir Firmware Debug Kit
 * File: multiboot/serial.h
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
 * Screen and keyboard on a serial port with an ANSI terminal at the other end
 * 透過序列埠使用螢幕與鍵盤，另一端為 ANSI 終端機
 */
#ifndef DFDK_MULTIBOOT_SERIAL_H
#define DFDK_MULTIBOOT_SERIAL_H

#include <stdint.h>

/*
 * Looks for console=<port>[,<baud>] in the command line. port is ttyS0 to
 * ttyS3 or an I/O address like 0x3f8. Without it, everything here does nothing.
 *
 * 在命令列中尋找 console=<port>[,<baud>]。port 為 ttyS0 至 ttyS3，或 0x3f8 之
 * 類的 I/O 位址。沒有指定時，此處所有函式都不做任何事。
 */
void serial_open( const char *cmdline );

/*
 * Leaves the terminal usable
 * 讓終端機維持可用狀態
 */
void serial_close( void );

/*
 * I/O address in use, or 0
 * 使用中的 I/O 位址，或 0
 */
uint16_t serial_port( void );

void serial_draw( int row, int col, unsigned char attr, const char *text, int len );

/*
 * Sends what the port takes without waiting. To be called often.
 * 在不等待的情況下送出序列埠可接受的量。應經常呼叫。
 */
void serial_send( void );

/*
 * Next key as in con_getkey(), HKEY_NONE if there is none
 * 下一個按鍵，同 con_getkey()，沒有則為 HKEY_NONE
 */
int serial_getkey( void );

#endif
